// PERF_012 (experimental, opt-in): paraLLEl-GS core for the DMC-Recomp GPU GS prototype. See dmc_pgs_core.h.
// Built only when DMC_ENABLE_PGS=ON (root CMakeLists.txt), in its own static library so the paraLLEl-GS/Granite
// usage requirements never reach the generated sources.
#include "dmc_pgs_core.h"

#include "context.hpp"
#include "device.hpp"
#include "gs_interface.hpp"
#include "gs_renderer.hpp"
#include "thread_id.hpp"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <atomic>
#include <mutex>
#include <thread>

using namespace Vulkan;
using namespace ParallelGS;

namespace dmcpgs
{
namespace
{
struct Signals final : SignalInterface
{
    SignalCallbacks cb;
    bool on_signal(uint64_t p) override { if (cb.onSignal) cb.onSignal(cb.user, p); return false; }
    bool on_finish(uint64_t p) override { if (cb.onFinish) cb.onFinish(cb.user, p); return false; }
    bool on_label(uint64_t p) override { if (cb.onLabel) cb.onLabel(cb.user, p); return false; }
};

struct Core
{
    std::mutex m;
    std::unique_ptr<Context> ctx;
    std::unique_ptr<Device> device;
    std::unique_ptr<GSInterface> iface;
    Signals signals;
    bool timestamps = false;
    bool ok = false;
};
Core &core()
{
    static Core c;
    return c;
}
double nowMs()
{
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}
} // namespace

bool init(int deviceIndex, bool gpuTimestamps, const SignalCallbacks &signals, std::string &gpuName, std::string &error)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    if (c.ok)
        return true;
    Util::register_thread_index(0);
    if (deviceIndex >= 0)
    {
        const std::string v = std::to_string(deviceIndex);
#ifdef _WIN32
        _putenv_s("GRANITE_VULKAN_DEVICE_INDEX", v.c_str());
#else
        setenv("GRANITE_VULKAN_DEVICE_INDEX", v.c_str(), 1);
#endif
    }
    if (!Context::init_loader(nullptr))
    {
        error = "Vulkan loader not available";
        return false;
    }
    c.ctx = std::make_unique<Context>();
    c.ctx->set_num_thread_indices(1);
    if (!c.ctx->init_instance_and_device(nullptr, 0, nullptr, 0,
                                         CONTEXT_CREATION_ENABLE_PUSH_DESCRIPTOR_BIT |
                                             CONTEXT_CREATION_ENABLE_DESCRIPTOR_HEAP_BIT |
                                             CONTEXT_CREATION_ENABLE_DESCRIPTOR_BUFFER_BIT))
    {
        error = "Vulkan instance/device creation failed";
        return false;
    }
    c.device = std::make_unique<Device>();
    c.device->set_context(*c.ctx);
    c.device->init_frame_contexts(4);
    gpuName = c.device->get_gpu_properties().deviceName;
    c.iface = std::make_unique<GSInterface>();
    GSOptions opts = {};
    if (!c.iface->init(c.device.get(), opts))
    {
        error = "paraLLEl-GS GSInterface::init failed (device does not meet the requirements?)";
        c.iface.reset();
        return false;
    }
    c.signals.cb = signals;
    c.iface->set_signal_interface(&c.signals);
    c.timestamps = gpuTimestamps;
    if (gpuTimestamps)
    {
        DebugMode dm = {};
        dm.timestamps = true;
        c.iface->set_debug_mode(dm);
    }
    c.ok = true;
    return true;
}

bool ready()
{
    return core().ok;
}

// The game thread takes the lock once per GIF packet (thousands per second); std::mutex is not fair, so a waiting
// presenter could starve (observed in PERF_012: presentation stopped after 4 frames while the game kept running).
// While a present is pending, gifTransfer yields before taking the lock.
static std::atomic<int> g_presentPending{0};
static std::atomic<int> g_stage{0};
static std::atomic<double> g_stageT{0.0};
static std::atomic<int> g_gifIn{0};
static std::atomic<double> g_gifT{0.0};
static void stage(int s) { g_stageT.store(nowMs()); g_stage.store(s); }

void gifTransfer(uint32_t pathIndex, const void *data, size_t size, double &workMs, double &lockWaitMs)
{
    Core &c = core();
    const double t0 = nowMs();
    while (g_presentPending.load(std::memory_order_acquire))
        std::this_thread::yield();
    std::lock_guard<std::mutex> lk(c.m);
    const double t1 = nowMs();
    g_gifT.store(t1); g_gifIn.store(1);
    Util::register_thread_index(0);
    c.iface->gif_transfer(pathIndex & 3u, data, size);
    g_gifIn.store(0);
    workMs = nowMs() - t1;
    lockWaitMs = t1 - t0;
}

void importState(const uint8_t *vram, const RawGsState &s)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    Util::register_thread_index(0);
    constexpr size_t kVram = 4u * 1024u * 1024u;
    std::memcpy(c.iface->map_vram_write(0, kVram), vram, kVram);
    c.iface->end_vram_write(0, kVram);
    c.iface->write_register(RegisterAddr::TEXFLUSH, uint64_t(0));
    RegisterState &r = c.iface->get_register_state();
    r.prim.bits = s.prim;
    r.prmodecont.bits = s.prmodecont;
    r.texclut.bits = s.texclut;
    r.scanmsk.bits = s.scanmsk;
    r.texa.bits = s.texa;
    r.fogcol.bits = s.fogcol;
    r.dimx.bits = s.dimx;
    r.dthe.bits = s.dthe;
    r.colclamp.bits = s.colclamp;
    r.pabe.bits = s.pabe;
    r.bitbltbuf.bits = s.bitbltbuf;
    r.trxpos.bits = s.trxpos;
    r.trxreg.bits = s.trxreg;
    r.trxdir.bits = s.trxdir;
    r.rgbaq.bits = s.rgbaq;
    r.st.bits = s.st;
    r.uv.bits = s.uv;
    r.fog.bits = s.fog;
    r.internal_q = s.internalQ;
    for (int i = 0; i < 2; ++i)
    {
        auto &x = r.ctx[i];
        const uint64_t *v = s.ctx[i];
        x.xyoffset.bits = v[0]; x.tex0.bits = v[1]; x.tex1.bits = v[2]; x.clamp.bits = v[3];
        x.miptbl_1_3.bits = v[4]; x.miptbl_4_6.bits = v[5]; x.scissor.bits = v[6]; x.alpha.bits = v[7];
        x.test.bits = v[8]; x.fba.bits = v[9]; x.frame.bits = v[10]; x.zbuf.bits = v[11];
    }
    for (uint32_t p = 0; p < 4; ++p)
    {
        GIFPath &gp = c.iface->get_gif_path(p);
        gp = {};
    }
    c.iface->clobber_register_state();
}

bool present(const PrivRegs &priv, uint32_t field, std::vector<uint8_t> &rgba, uint32_t &width, uint32_t &height,
             PresentTimes &t)
{
    Core &c = core();
    const double t0 = nowMs();
    struct PendingGuard
    {
        PendingGuard() { g_presentPending.fetch_add(1, std::memory_order_acq_rel); }
        ~PendingGuard() { g_presentPending.fetch_sub(1, std::memory_order_acq_rel); }
    } pending;
    stage(1);
    std::lock_guard<std::mutex> lk(c.m);
    const double t1 = nowMs();
    stage(2);
    Util::register_thread_index(0);
    PrivRegisterState &p = c.iface->get_priv_register_state();
    for (int i = 0; i < 15; ++i)
        p.qwords_lo[i * 2] = priv.lo[i]; // 16-byte stride, PCSX2 layout
    p.qwords_hi[0] = priv.csr;
    p.qwords_hi[2] = priv.imr;
    p.qwords_hi[8] = priv.busdir;
    p.qwords_hi[16] = priv.siglblid;
    c.iface->flush();
    const double t2 = nowMs();
    stage(3);
    VSyncInfo info = {};
    info.phase = field;
    info.dst_layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
    info.dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    info.dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    info.adapt_to_internal_horizontal_resolution = true;
    info.force_progressive = true; // same scanout options as GSDumpParser (PERF_010/011 images)
    info.anti_blur = true;
    ScanoutResult res = c.iface->vsync(info);
    const double t3 = nowMs();
    stage(4);
    bool okImg = false;
    if (res.image)
    {
        const Image &img = *res.image;
        const uint32_t w = img.get_width(), h = img.get_height();
        BufferCreateInfo bi = {};
        bi.domain = BufferDomain::CachedHost;
        bi.size = VkDeviceSize(w) * h * 4;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        auto buf = c.device->create_buffer(bi);
        auto cmd = c.device->request_command_buffer();
        cmd->image_barrier(img, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT,
                           VK_ACCESS_2_TRANSFER_READ_BIT);
        VkImageSubresourceLayers sub = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        cmd->copy_image_to_buffer(*buf, img, 0, {0, 0, 0}, {w, h, 1}, 0, 0, sub);
        cmd->image_barrier(img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                           VK_PIPELINE_STAGE_2_COPY_BIT, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                           VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                     VK_ACCESS_2_HOST_READ_BIT);
        Fence fence;
        c.device->submit(cmd, &fence);
        stage(5);
        fence->wait();
        stage(6);
        const auto *src = static_cast<const uint8_t *>(c.device->map_host_buffer(*buf, MEMORY_ACCESS_READ_BIT));
        rgba.resize(size_t(w) * h * 4);
        std::memcpy(rgba.data(), src, rgba.size());
        c.device->unmap_host_buffer(*buf, MEMORY_ACCESS_READ_BIT);
        for (size_t i = 3; i < rgba.size(); i += 4)
            rgba[i] = 0xFF;
        width = w;
        height = h;
        okImg = true;
    }
    c.device->next_frame_context();
    stage(0);
    const double t4 = nowMs();
    t.lockWaitMs = t1 - t0;
    t.flushMs = t2 - t1;
    t.vsyncMs = t3 - t2;
    t.readbackMs = t4 - t3;
    return okImg;
}

void readVram(std::vector<uint8_t> &out)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    Util::register_thread_index(0);
    constexpr size_t kVram = 4u * 1024u * 1024u;
    out.resize(kVram);
    std::memcpy(out.data(), c.iface->map_vram_read(0, kVram), kVram);
}

int presentStage(double &sinceMs) { const int s = g_stage.load(); sinceMs = nowMs() - g_stageT.load(); return s; }
int gifInFlight(double &sinceMs) { const int s = g_gifIn.load(); sinceMs = nowMs() - g_gifT.load(); return s; }

double gpuTimestampsMs(std::string *breakdown)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    if (!c.timestamps || !c.iface)
        return 0.0;
    static const char *names[] = {"SyncHostToVRAM", "CopyVRAM", "PaletteUpdate", "TextureUpload", "TriangleSetup",
                                  "Binning", "Shading", "Readback", "VSync"};
    double sum = 0.0;
    for (int k = 0; k < int(TimestampType::Count); ++k)
    {
        const double ms = 1e3 * c.iface->get_accumulated_timestamps(TimestampType(k));
        sum += ms;
        if (breakdown)
        {
            char b[64];
            std::snprintf(b, sizeof(b), "%s%s=%.1f", breakdown->empty() ? "" : ",", names[k], ms);
            *breakdown += b;
        }
    }
    return sum;
}
} // namespace dmcpgs
