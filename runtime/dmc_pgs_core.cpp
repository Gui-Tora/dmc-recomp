// PERF_012/013 (experimental, opt-in): paraLLEl-GS core for the DMC-Recomp GPU GS prototype. See dmc_pgs_core.h for
// the concurrency model. Built only when DMC_ENABLE_PGS=ON (root CMakeLists.txt), in its own static library so the
// paraLLEl-GS/Granite usage requirements never reach the generated sources.
//
// Ownership and ordering invariants (PERF_013, PERF_013R):
//  I1  Every GSInterface / Device recording call (gif_transfer, flush, vsync, request_command_buffer, submit,
//      next_frame_context, create_buffer, handle release, map_vram_*) runs with Core::m held. Granite's own device
//      locks make submit/release thread-safe as well; Core::m serialises the single-threaded GSInterface.
//      Exceptions, called by the worker without Core::m: FenceHolder::wait_timeout (Granite locks the fence itself)
//      and map_host_buffer/unmap_host_buffer of a slot buffer the worker owns (DeviceAllocator::map_memory only
//      invalidates the mapped range; vkInvalidateMappedMemoryRanges needs no external synchronisation).
//  I2  No thread waits for the GPU while holding Core::m, except: next_frame_context() (Granite recycles the frame
//      context four frames back; GPU backpressure, measured as nextFrameNs) and readVram() (checkpoint/backend
//      switch only).
//  I3  A ring slot is Free, Reserved (a producer is recording into it), or InFlight (submitted; owned by the worker
//      until its pixels are copied and its handles released). Only Free slots are reserved, so a staging buffer is
//      never overwritten while the GPU or the worker still uses it. The scanout image handle stays in its slot
//      until the copy completed, so Granite cannot recycle it while the GPU reads it.
//  I4  InFlight slots are consumed in submission order (FIFO); frames are published in that order (seq increases).
//  I5  Lock order: the hot paths never nest Core::m and Ring::m (each is released before the other is taken). The only
//      nestings are init() (Core::m -> Ring::m, before any other thread exists) and counters() (Core::m, bounded
//      try_lock -> Ring::m -> Mail::m, PERF_013R): one global order, so no cycle. (B4's comment said Ring::m is never
//      taken while holding Core::m; init() already did, harmlessly.)
//  I6  The mailbox (Mail::m) is a leaf lock.
//  I7  (PERF_013R) Core::ok is an atomic written only with Core::m held. ctx/device/iface and the slots' GPU handles are
//      dereferenced only (a) with Core::m held after reading ok == true under it, or (b) by the worker, which is joined
//      before destroyNoLock() runs. Core::closing (set first by shutdown()) only makes new scanouts give up early.
//  I8  (PERF_013R) A tick is claimed under Core::m (strictly increasing Core::lastTick): one scanout per tick at most,
//      whoever (game thread or fallback) gets there first; the loser gets Duplicate. A fallback that finds no free slot
//      or whose veto says the game thread already started the tick does not claim it. Every scanout() call is counted
//      in exactly one bucket (see dmc_pgs_core.h).
//  I9  (PERF_013R) Every submitted slot is either consumed by the worker (framesReady / framesLost) or, when the
//      worker has already exited (Ring::workerExited, set under Ring::m), counted as framesAbandoned: never silent.
#include "dmc_pgs_core.h"

#include "context.hpp"
#include "device.hpp"
#include "gs_interface.hpp"
#include "gs_renderer.hpp"
#include "thread_id.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

using namespace Vulkan;
using namespace ParallelGS;

namespace dmcpgs
{
namespace
{
constexpr uint32_t kStride = 640u, kMaxH = 512u;

uint64_t steadyUs()
{
    using namespace std::chrono;
    return uint64_t(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}
uint64_t steadyNs()
{
    using namespace std::chrono;
    return uint64_t(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}

struct Signals final : SignalInterface
{
    SignalCallbacks cb;
    bool on_signal(uint64_t p) override { if (cb.onSignal) cb.onSignal(cb.user, p); return false; }
    bool on_finish(uint64_t p) override { if (cb.onFinish) cb.onFinish(cb.user, p); return false; }
    bool on_label(uint64_t p) override { if (cb.onLabel) cb.onLabel(cb.user, p); return false; }
};

enum class SlotState { Free, Reserved, InFlight };
struct Slot
{
    SlotState st = SlotState::Free;
    BufferHandle buf;
    VkDeviceSize cap = 0;
    Fence fence;
    ImageHandle img;
    uint32_t w = 0, h = 0, field = 0;
    uint64_t seq = 0, tick = 0, tSubmitUs = 0;
};

struct AtomicCounters
{
    std::atomic<uint64_t> requested{0}, requestedFallback{0}, scanouts{0}, fallbackScanouts{0}, scanoutNoImage{0},
        duplicate{0}, fallbackNoSlot{0}, fallbackYielded{0}, rejectedStopped{0}, rejectedLost{0}, ticksMerged{0},
        tickFirst{0}, tickLast{0},
        framesLost{0}, framesAbandoned{0}, backpressureWaits{0}, fenceTimeouts{0}, ringHighWater{0}, gifNs{0},
        gifLockNs{0}, scanoutLockNs{0}, scanoutRecordNs{0}, flushNs{0}, vsyncNs{0}, copyRecNs{0}, submitNs{0},
        nextFrameNs{0}, backpressureNs{0}, fenceWaitNs{0}, copyOutNs{0}, latencyNs{0};
};

struct Core
{
    // GS mutex (I1)
    std::mutex m;
    std::unique_ptr<Context> ctx;
    std::unique_ptr<Device> device;
    std::unique_ptr<GSInterface> iface;
    Signals signals;
    Options opt;
    std::atomic<bool> ok{false};      // I7: written with Core::m held only
    std::atomic<bool> closing{false}; // shutdown() started: no new scanout
    uint64_t lastTick = UINT64_MAX;   // last claimed tick (Core::m, I8)
    uint64_t seq = 0;                 // Core::m
    std::atomic<bool> lost{false};

    // ring (I3, I4, I5, I9)
    struct Ring
    {
        std::mutex m;
        std::condition_variable cvFree, cvWork;
        std::vector<Slot> slots;
        std::deque<int> inflight;
        bool stop = false;
        bool workerExited = false;
    } ring;

    // mailbox (I6)
    struct Mail
    {
        std::mutex m;
        std::condition_variable cv;
        Frame latest;
        uint64_t consumedSeq = 0;
        // accounting, written and read with Mail::m held (exact identity, see dmc_pgs_core.h)
        uint64_t ready = 0, superseded = 0, consumedValid = 0, consumedLate = 0;
    } mail;

    std::thread worker;
    std::atomic<FallbackFn> fallback{nullptr};
    std::atomic<FallbackVeto> fallbackVeto{nullptr};
    std::atomic<uint32_t> fallbackPeriodMs{20};
    AtomicCounters cnt;
    std::atomic<int> producerStage{0}, workerStage{0};
    std::atomic<uint64_t> producerStageUs{0}, workerStageUs{0};

    ~Core() { shutdown(); }
};
Core &core()
{
    static Core c;
    return c;
}
void pstage(int s) { core().producerStageUs.store(steadyUs()); core().producerStage.store(s); }
void wstage(int s) { core().workerStageUs.store(steadyUs()); core().workerStage.store(s); }
void bumpMax(std::atomic<uint64_t> &a, uint64_t v)
{
    uint64_t cur = a.load();
    while (v > cur && !a.compare_exchange_weak(cur, v)) {}
}

void markLost(const char *where)
{
    if (!core().lost.exchange(true))
        std::fprintf(stderr, "[PGS] ERROR: Vulkan device lost or hung (%s): GPU GS stops producing frames; no fallback to "
                             "the software GS (its VRAM is stale). The last image stays on screen.\n", where);
}

// Worker: consume InFlight slots in order (I4), wait outside Core::m (I2), copy out, release, publish.
void workerMain()
{
    Core &c = core();
    Frame work;
    work.pixels.assign(size_t(kStride) * kMaxH * 4u, 0u);
    for (;;)
    {
        int idx = -1;
        {
            std::unique_lock<std::mutex> rk(c.ring.m);
            wstage(0);
            const bool got = c.ring.cvWork.wait_for(rk, std::chrono::milliseconds(c.fallbackPeriodMs.load()),
                                                    [&] { return c.ring.stop || !c.ring.inflight.empty(); });
            if (!got)
            {
                rk.unlock();
                if (FallbackFn fb = c.fallback.load())
                    fb(); // ticks without GIF traffic (may call scanout(fallback=true), which never waits for a slot)
                continue;
            }
            if (c.ring.inflight.empty())
            {
                if (c.ring.stop)
                {
                    c.ring.workerExited = true; // I9: a later submission is counted as abandoned, not queued
                    break;
                }
                continue;
            }
            idx = c.ring.inflight.front();
            c.ring.inflight.pop_front();
        }
        Slot &s = c.ring.slots[size_t(idx)];
        if (c.opt.testFenceDelayMs)
            std::this_thread::sleep_for(std::chrono::milliseconds(c.opt.testFenceDelayMs));
        // Bounded fence wait: 250 ms steps; 10 s without completion = device considered lost (explicit error).
        wstage(3);
        const uint64_t tw = steadyNs();
        bool done = c.lost.load();
        for (int i = 0; !done && i < 40; ++i)
        {
            if (s.fence->wait_timeout(250ull * 1000ull * 1000ull))
            {
                done = true;
                break;
            }
            c.cnt.fenceTimeouts.fetch_add(1);
            if (i == 3)
                std::fprintf(stderr, "[PGS] WARNING: scanout fence of tick %llu not signalled after 1 s\n",
                             (unsigned long long)s.tick);
        }
        c.cnt.fenceWaitNs.fetch_add(steadyNs() - tw);
        const bool signalled = done && !c.lost.load();
        if (!done)
            markLost("scanout fence not signalled for 10 s");
        if (!signalled)
            c.cnt.framesLost.fetch_add(1); // submitted, never published (device lost): counted
        if (signalled)
        {
            wstage(4);
            const uint64_t tc = steadyNs();
            const auto *src = static_cast<const uint8_t *>(c.device->map_host_buffer(*s.buf, MEMORY_ACCESS_READ_BIT));
            const uint32_t cw = s.w < kStride ? s.w : kStride, ch = s.h < kMaxH ? s.h : kMaxH;
            std::fill(work.pixels.begin(), work.pixels.end(), uint8_t(0));
            for (uint32_t y = 0; y < ch; ++y)
            {
                uint8_t *dst = work.pixels.data() + size_t(y) * kStride * 4u;
                std::memcpy(dst, src + size_t(y) * s.w * 4u, size_t(cw) * 4u);
                for (uint32_t x = 0; x < cw; ++x)
                    dst[x * 4u + 3u] = 0xFF;
            }
            c.device->unmap_host_buffer(*s.buf, MEMORY_ACCESS_READ_BIT);
            work.width = cw;
            work.height = ch;
            work.seq = s.seq;
            work.tick = s.tick;
            work.field = s.field;
            work.tSubmitUs = s.tSubmitUs;
            work.tReadyUs = steadyUs();
            c.cnt.copyOutNs.fetch_add(steadyNs() - tc);
            c.cnt.latencyNs.fetch_add((work.tReadyUs - work.tSubmitUs) * 1000ull);
        }
        // Release the GPU handles under the GS mutex (I1); the staging buffer stays with the slot.
        wstage(5);
        {
            std::lock_guard<std::mutex> lk(c.m);
            s.fence.reset();
            s.img.reset();
        }
        if (signalled)
        {
            std::lock_guard<std::mutex> mk(c.mail.m);
            if (c.mail.latest.seq > c.mail.consumedSeq)
                ++c.mail.superseded; // published, never displayed: counted (not silent)
            std::swap(c.mail.latest, work);
            if (work.pixels.size() != size_t(kStride) * kMaxH * 4u)
                work.pixels.assign(size_t(kStride) * kMaxH * 4u, 0u);
            ++c.mail.ready;
        }
        if (signalled)
            c.mail.cv.notify_all();
        {
            std::lock_guard<std::mutex> rk(c.ring.m);
            s.st = SlotState::Free;
        }
        c.ring.cvFree.notify_all();
    }
    wstage(0);
}

void destroyNoLock(Core &c)
{
    // Called with Core::m held, worker stopped (joined). ok goes false first: no lock holder after us uses a resource.
    c.ok.store(false, std::memory_order_release);
    // A lost device cannot be waited for or torn down safely: leak it on purpose so the shutdown never hangs (the
    // process is exiting anyway).
    if (c.lost.load())
    {
        for (auto &s : c.ring.slots)
        {
            (void)s.buf.release();
            (void)s.fence.release();
            (void)s.img.release();
            s.cap = 0;
        }
        (void)c.iface.release();
        (void)c.device.release();
        (void)c.ctx.release();
    }
    else
    {
        // PERF_013 B4: paraLLEl-GS keeps a command buffer open between GIF transfers (GSRenderer::ensure_command_buffer)
        // and Granite's Device::wait_idle() first waits for the open command buffer count to reach 0
        // (DRAIN_FRAME_LOCK). B3 called wait_idle() with the GS interface still alive: if the last GIF packet left a
        // command buffer open, the shutdown deadlocked (run u10a). Submit the pending GS work and destroy the GS
        // interface first (its destructor flush_submit()s and drains the compile tasks), then wait for idle.
        Util::register_thread_index(0); // the game thread is blocked on Core::m, so index 0 is not shared concurrently
        if (c.iface)
            c.iface->flush();
        // Keep the slot vector itself: a producer may still hold a slot index (it re-checks c.ok under Core::m and
        // gives the slot back, I7/I9); only the GPU handles go.
        for (auto &s : c.ring.slots)
        {
            s.fence.reset();
            s.img.reset();
        }
        c.iface.reset();
        if (c.device)
            c.device->wait_idle();
        for (auto &s : c.ring.slots)
        {
            s.buf.reset();
            s.cap = 0;
        }
        c.device.reset();
        c.ctx.reset();
    }
}
} // namespace

uint64_t nowUs() { return steadyUs(); }

bool init(const Options &options, const SignalCallbacks &signals, std::string &gpuName, std::string &error)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    if (c.ok.load())
        return true;
    c.opt = options;
    if (c.opt.ringSlots < 1)
        c.opt.ringSlots = 1;
    if (c.opt.ringSlots > 8)
        c.opt.ringSlots = 8;
    Util::register_thread_index(0);
    if (!Context::init_loader(nullptr))
    {
        error = "Vulkan loader not available";
        return false;
    }
    if (options.deviceIndex >= 0)
    {
        const std::string v = std::to_string(options.deviceIndex);
#ifdef _WIN32
        _putenv_s("GRANITE_VULKAN_DEVICE_INDEX", v.c_str());
#else
        setenv("GRANITE_VULKAN_DEVICE_INDEX", v.c_str(), 1);
#endif
    }
    auto fail = [&](const std::string &e) {
        error = e;
        c.iface.reset();
        c.device.reset();
        c.ctx.reset();
        return false;
    };
    c.ctx = std::make_unique<Context>();
    c.ctx->set_num_thread_indices(1);
    if (!c.ctx->init_instance_and_device(nullptr, 0, nullptr, 0,
                                         CONTEXT_CREATION_ENABLE_PUSH_DESCRIPTOR_BIT |
                                             CONTEXT_CREATION_ENABLE_DESCRIPTOR_HEAP_BIT |
                                             CONTEXT_CREATION_ENABLE_DESCRIPTOR_BUFFER_BIT))
        return fail("Vulkan instance/device creation failed");
    // Granite silently ignores an out-of-range or unusable GRANITE_VULKAN_DEVICE_INDEX and picks another GPU; refuse
    // that instead of reporting a device that is not the one in use.
    if (options.deviceIndex >= 0)
    {
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(c.ctx->get_instance(), &n, nullptr);
        std::vector<VkPhysicalDevice> gpus(n);
        if (n)
            vkEnumeratePhysicalDevices(c.ctx->get_instance(), &n, gpus.data());
        if (uint32_t(options.deviceIndex) >= n)
            return fail("DMC_PGS_DEVICE=" + std::to_string(options.deviceIndex) + " is out of range (" +
                        std::to_string(n) + " Vulkan devices)");
        if (gpus[size_t(options.deviceIndex)] != c.ctx->get_gpu())
            return fail("DMC_PGS_DEVICE=" + std::to_string(options.deviceIndex) +
                        " is not usable by Granite (it selected another GPU)");
    }
    c.device = std::make_unique<Device>();
    c.device->set_context(*c.ctx);
    // Up to 8 pressure batches per field were observed plus 4 fixed ones; with fewer contexts a field waits for its own
    // work. Granite rings allow at most 16.
    c.device->init_frame_contexts(12);
    gpuName = c.device->get_gpu_properties().deviceName;
    c.iface = std::make_unique<GSInterface>();
    GSOptions opts = {};
    if (!c.iface->init(c.device.get(), opts))
        return fail("paraLLEl-GS GSInterface::init failed (device does not meet the requirements?)");
    c.signals.cb = signals;
    c.iface->set_signal_interface(&c.signals);
    if (options.gpuTimestamps)
    {
        DebugMode dm = {};
        dm.timestamps = true;
        c.iface->set_debug_mode(dm);
    }
    {
        std::lock_guard<std::mutex> rk(c.ring.m);
        c.ring.slots.assign(c.opt.ringSlots, Slot{});
        c.ring.inflight.clear();
        c.ring.stop = false;
        c.ring.workerExited = false;
    }
    c.lost.store(false);
    c.closing.store(false);
    c.lastTick = UINT64_MAX;
    c.seq = 0;
    c.ok.store(true, std::memory_order_release); // published to lock-free readers; the worker starts after it
    c.worker = std::thread(workerMain);
    return true;
}

bool ready() { return core().ok.load(std::memory_order_acquire); } // advisory (I7)
bool deviceLost() { return core().lost.load(); }

void setFallback(FallbackFn fn, uint32_t periodMs, FallbackVeto veto)
{
    core().fallbackPeriodMs.store(periodMs ? periodMs : 20u);
    core().fallbackVeto.store(veto);
    core().fallback.store(fn);
}

void shutdown()
{
    Core &c = core();
    c.closing.store(true);
    c.fallback.store(nullptr);
    {
        std::lock_guard<std::mutex> rk(c.ring.m);
        c.ring.stop = true;
    }
    c.ring.cvWork.notify_all();
    c.ring.cvFree.notify_all();
    c.mail.cv.notify_all();
    if (c.worker.joinable())
        c.worker.join();
    std::lock_guard<std::mutex> lk(c.m);
    if (c.ok.load())
        destroyNoLock(c);
}

void gifTransfer(uint32_t pathIndex, const void *data, size_t size)
{
    Core &c = core();
    const uint64_t t0 = steadyNs();
    std::lock_guard<std::mutex> lk(c.m);
    const uint64_t t1 = steadyNs();
    if (!c.ok.load())
        return;
    Util::register_thread_index(0);
    c.iface->gif_transfer(pathIndex & 3u, data, size);
    const uint64_t t2 = steadyNs();
    c.cnt.gifLockNs.fetch_add(t1 - t0);
    c.cnt.gifNs.fetch_add(t2 - t1);
}

void importState(const uint8_t *vram, const RawGsState &s)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    if (!c.ok.load())
        return;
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

ScanResult scanout(const PrivRegs &priv, uint32_t field, uint64_t tick, bool fallback)
{
    Core &c = core();
    (fallback ? c.cnt.requestedFallback : c.cnt.requested).fetch_add(1);
    auto reject = [&](ScanResult r) {
        (r == ScanResult::Lost ? c.cnt.rejectedLost : c.cnt.rejectedStopped).fetch_add(1);
        return r;
    };
    // Advisory fast path (I7): the decision that matters is taken again under Core::m.
    if (c.lost.load())
        return reject(ScanResult::Lost);
    if (!c.ok.load(std::memory_order_acquire) || c.closing.load())
        return reject(ScanResult::Stopped);
    // 1. reserve a Free slot (Ring::m only; I3, I5). The game thread waits for the worker when all slots are in flight
    //    (bounded queue, measured); the worker's own fallback never waits (it is the consumer) and does not claim the
    //    tick when there is no slot (I8): it is retried on the worker's next idle period, or the game thread scans the
    //    tick out at its next GIF packet.
    int idx = -1;
    {
        std::unique_lock<std::mutex> rk(c.ring.m);
        auto freeIdx = [&] {
            for (size_t i = 0; i < c.ring.slots.size(); ++i)
                if (c.ring.slots[i].st == SlotState::Free)
                    return int(i);
            return -1;
        };
        idx = freeIdx();
        if (idx < 0)
        {
            if (fallback)
            {
                c.cnt.fallbackNoSlot.fetch_add(1);
                return ScanResult::NoSlot;
            }
            pstage(1);
            c.cnt.backpressureWaits.fetch_add(1);
            const uint64_t tb = steadyNs();
            c.ring.cvFree.wait(rk, [&] { return c.ring.stop || c.lost.load() || freeIdx() >= 0; });
            c.cnt.backpressureNs.fetch_add(steadyNs() - tb);
            idx = freeIdx();
            if (idx < 0)
            {
                pstage(0);
                return reject(c.lost.load() ? ScanResult::Lost : ScanResult::Stopped);
            }
        }
        c.ring.slots[size_t(idx)].st = SlotState::Reserved;
    }
    Slot &s = c.ring.slots[size_t(idx)];
    ScanResult result = ScanResult::Stopped;
    // 2. claim the tick and record under the GS mutex (I1, I7, I8); no GPU wait here except next_frame_context (I2).
    {
        const uint64_t t0 = steadyNs();
        std::lock_guard<std::mutex> lk(c.m);
        const uint64_t t1 = steadyNs();
        pstage(2);
        c.cnt.scanoutLockNs.fetch_add(t1 - t0);
        if (!c.ok.load() || c.closing.load())
            result = ScanResult::Stopped;
        else if (c.lost.load())
            result = ScanResult::Lost;
        else if (c.lastTick != UINT64_MAX && tick <= c.lastTick)
            result = ScanResult::Duplicate;
        else if (fallback && c.fallbackVeto.load() && c.fallbackVeto.load()(tick))
            result = ScanResult::Yielded;
        else
        {
            if (c.lastTick == UINT64_MAX)
                c.cnt.tickFirst.store(tick);
            else if (tick > c.lastTick + 1)
                c.cnt.ticksMerged.fetch_add(tick - c.lastTick - 1); // ticks no producer scanned out on their own
            c.lastTick = tick;
            c.cnt.tickLast.store(tick);
            Util::register_thread_index(0);
            PrivRegisterState &p = c.iface->get_priv_register_state();
            for (int i = 0; i < 15; ++i)
                p.qwords_lo[i * 2] = priv.lo[i]; // 16-byte stride, PCSX2 layout
            p.qwords_hi[0] = priv.csr;
            p.qwords_hi[2] = priv.imr;
            p.qwords_hi[8] = priv.busdir;
            p.qwords_hi[16] = priv.siglblid;
            c.iface->flush();
            const uint64_t tf = steadyNs();
            VSyncInfo info = {};
            info.phase = field;
            info.dst_layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
            info.dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            info.dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            info.adapt_to_internal_horizontal_resolution = true;
            info.force_progressive = true; // same scanout options as GSDumpParser (PERF_010/011 images)
            info.anti_blur = true;
            ScanoutResult res = c.iface->vsync(info);
            const uint64_t tv = steadyNs();
            c.cnt.flushNs.fetch_add(tf - t1);
            c.cnt.vsyncNs.fetch_add(tv - tf);
            if (res.image)
            {
                const Image &img = *res.image;
                const uint32_t w = img.get_width(), h = img.get_height();
                const VkDeviceSize need = VkDeviceSize(w) * h * 4;
                if (!s.buf || s.cap < need)
                {
                    BufferCreateInfo bi = {};
                    bi.domain = BufferDomain::CachedHost;
                    bi.size = need;
                    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
                    s.buf = c.device->create_buffer(bi); // the previous buffer (if any) is released deferred (I3)
                    s.cap = need;
                }
                auto cmd = c.device->request_command_buffer();
                cmd->image_barrier(img, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT,
                                   VK_ACCESS_2_TRANSFER_READ_BIT);
                VkImageSubresourceLayers sub = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                cmd->copy_image_to_buffer(*s.buf, img, 0, {0, 0, 0}, {w, h, 1}, 0, 0, sub);
                cmd->image_barrier(img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                                   VK_PIPELINE_STAGE_2_COPY_BIT, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                                   VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
                cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                             VK_ACCESS_2_HOST_READ_BIT);
                s.fence.reset();
                const uint64_t tc = steadyNs();
                c.device->submit(cmd, &s.fence);
                c.cnt.copyRecNs.fetch_add(tc - tv);
                c.cnt.submitNs.fetch_add(steadyNs() - tc);
                s.img = res.image; // kept alive until the worker has copied (I3)
                s.w = w;
                s.h = h;
                s.field = field;
                s.tick = tick;
                s.seq = ++c.seq;
                s.tSubmitUs = steadyUs();
                result = ScanResult::Submitted;
                (fallback ? c.cnt.fallbackScanouts : c.cnt.scanouts).fetch_add(1);
            }
            else
            {
                result = ScanResult::NoImage;
                c.cnt.scanoutNoImage.fetch_add(1);
            }
            const uint64_t t2 = steadyNs();
            c.device->next_frame_context();
            c.cnt.nextFrameNs.fetch_add(steadyNs() - t2);
            c.cnt.scanoutRecordNs.fetch_add(t2 - t1);
        }
    }
    if (result == ScanResult::Duplicate)
        c.cnt.duplicate.fetch_add(1);
    else if (result == ScanResult::Yielded)
        c.cnt.fallbackYielded.fetch_add(1);
    else if (result == ScanResult::Stopped || result == ScanResult::Lost)
        reject(result);
    // 3. hand over to the worker (I4); when the worker has already exited the frame is counted as abandoned (I9);
    //    otherwise give the slot back.
    const bool submitted = result == ScanResult::Submitted;
    bool queued = false;
    {
        std::lock_guard<std::mutex> rk(c.ring.m);
        if (submitted && !c.ring.workerExited)
        {
            s.st = SlotState::InFlight;
            c.ring.inflight.push_back(idx);
            queued = true;
            uint64_t n = 0;
            for (auto &x : c.ring.slots)
                n += x.st == SlotState::InFlight ? 1u : 0u;
            bumpMax(c.cnt.ringHighWater, n);
        }
        else
        {
            if (submitted)
                c.cnt.framesAbandoned.fetch_add(1); // its GPU handles go with destroyNoLock() (Core::m)
            s.st = SlotState::Free;
        }
    }
    if (queued)
        c.ring.cvWork.notify_one();
    else
        c.ring.cvFree.notify_all();
    pstage(0);
    return result;
}

FrameQuery latestFrame(uint64_t haveSeq, Frame &out, uint64_t minTick, uint32_t waitMs)
{
    Core &c = core();
    FrameQuery q;
    std::unique_lock<std::mutex> mk(c.mail.m);
    auto good = [&] { return c.mail.latest.seq > haveSeq && c.mail.latest.tick >= minTick; };
    auto quit = [&] { return c.closing.load() || c.lost.load() || !c.ok.load(); }; // advisory (I7)
    if (waitMs && !good() && !quit())
    {
        q.waited = true;
        c.mail.cv.wait_for(mk, std::chrono::milliseconds(waitMs), [&] { return good() || quit(); });
        q.timedOut = !good();
    }
    if (c.mail.latest.seq == 0 || c.mail.latest.seq <= haveSeq)
        return q; // Repeat: nothing newer than what the caller already shows
    // A newer frame is always handed out (it is the best image available and seq/tick only increase, I4/I8); one of a
    // tick older than the one asked for is classified as late, not as a valid new frame.
    q.status = c.mail.latest.tick >= minTick ? FrameStatus::NewValid : FrameStatus::NewLate;
    ++(q.status == FrameStatus::NewValid ? c.mail.consumedValid : c.mail.consumedLate);
    out = c.mail.latest; // copy (render thread); never touches the GPU
    c.mail.consumedSeq = c.mail.latest.seq;
    return q;
}

void readVram(std::vector<uint8_t> &out)
{
    Core &c = core();
    std::lock_guard<std::mutex> lk(c.m);
    constexpr size_t kVram = 4u * 1024u * 1024u;
    out.resize(kVram);
    if (!c.ok.load() || c.lost.load())
    {
        std::fill(out.begin(), out.end(), uint8_t(0));
        return;
    }
    Util::register_thread_index(0);
    std::memcpy(out.data(), c.iface->map_vram_read(0, kVram), kVram);
}

Counters counters()
{
    Core &c = core();
    const AtomicCounters &a = c.cnt;
    Counters r;
    // PERF_013R: one consistent cut, so the identities in dmc_pgs_core.h can be checked while running. Core::m (tick
    // claim and submission happen under it) is only tried for a bounded time: the watchdog must never hang behind a
    // thread stuck in a GPU wait under Core::m (I2); then exact = false. Then Ring::m and Mail::m (I5).
    std::unique_lock<std::mutex> lk(c.m, std::defer_lock);
    for (int i = 0; i < 50 && !lk.try_lock(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    r.exact = lk.owns_lock();
    std::lock_guard<std::mutex> rk(c.ring.m);
    std::lock_guard<std::mutex> mk(c.mail.m);
    r.requested = a.requested; r.requestedFallback = a.requestedFallback; r.scanouts = a.scanouts;
    r.fallbackScanouts = a.fallbackScanouts; r.scanoutNoImage = a.scanoutNoImage; r.duplicate = a.duplicate;
    r.fallbackNoSlot = a.fallbackNoSlot; r.fallbackYielded = a.fallbackYielded; r.rejectedStopped = a.rejectedStopped;
    r.rejectedLost = a.rejectedLost;
    r.ticksMerged = a.ticksMerged; r.tickFirst = a.tickFirst; r.tickLast = a.tickLast;
    r.framesLost = a.framesLost; r.framesAbandoned = a.framesAbandoned;
    r.backpressureWaits = a.backpressureWaits; r.fenceTimeouts = a.fenceTimeouts; r.ringHighWater = a.ringHighWater;
    r.gifNs = a.gifNs; r.gifLockNs = a.gifLockNs; r.scanoutLockNs = a.scanoutLockNs; r.scanoutRecordNs = a.scanoutRecordNs;
    r.flushNs = a.flushNs; r.vsyncNs = a.vsyncNs; r.copyRecNs = a.copyRecNs; r.submitNs = a.submitNs;
    r.nextFrameNs = a.nextFrameNs; r.backpressureNs = a.backpressureNs; r.fenceWaitNs = a.fenceWaitNs;
    r.copyOutNs = a.copyOutNs; r.latencyNs = a.latencyNs;
    r.framesReady = c.mail.ready;
    r.framesSuperseded = c.mail.superseded;
    r.consumedValid = c.mail.consumedValid;
    r.consumedLate = c.mail.consumedLate;
    r.mailPending = c.mail.latest.seq > c.mail.consumedSeq ? 1u : 0u;
    for (auto &x : c.ring.slots)
        r.inFlight += x.st != SlotState::Free ? 1u : 0u; // Reserved (maybe already submitted) or InFlight
    return r;
}

Stages stages()
{
    Core &c = core();
    Stages s;
    const uint64_t now = steadyUs();
    s.producer = c.producerStage.load();
    s.worker = c.workerStage.load();
    s.producerMs = (now - c.producerStageUs.load()) / 1000.0;
    s.workerMs = (now - c.workerStageUs.load()) / 1000.0;
    s.deviceLost = c.lost.load();
    return s;
}

double gpuTimestampsMs(std::string *breakdown)
{
    Core &c = core();
    if (!c.opt.gpuTimestamps) // fixed at init; without timestamps the watchdog does not take the GS mutex here
        return 0.0;
    std::lock_guard<std::mutex> lk(c.m);
    if (!c.ok.load() || !c.iface)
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
