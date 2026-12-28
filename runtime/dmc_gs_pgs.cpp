// PERF_012 (experimental, opt-in): paraLLEl-GS as the GS of DMC-Recomp, runtime side. No vendor change:
//  * GIF: an own GifArbiter is installed with PS2Memory::setGifArbiter (public). Its process function forwards every
//    raw packet to paraLLEl-GS on the packet's real PATH, in the arbiter's processing order. The software frontend
//    receives no packet, so no primitive is reconstructed on the CPU and the frontend can no longer misparse split
//    IMAGE packets (PERF_011 §4.3). paraLLEl-GS keeps GIF tag state per PATH across packets.
//    The arbiter's process function has no PATH argument (ps2_runtime.cpp discards it); the PATH is recovered by
//    locating the packet in the arbiter's own queue through a layout mirror of GifArbiter (static_assert on size).
//    This is the fragile part; the clean alternative is a one-line vendor change (candidate patch, NOT applied).
//  * Privileged registers: PS2Memory::gs() (GSRegisters), which the game writes through the memory map and the
//    checkpoint restores; stub pseudo-registers 0x59-0x5f found in the GIF stream (parsed with per-PATH tag state)
//    are applied to it with the frontend's semantics. SMODE1/SRFSH/SYNCH1/SYNCH2/SYNCV are not modelled by the
//    runtime (0): PAL interlaced kernel values are used when they are 0.
//  * SIGNAL/FINISH/LABEL: paraLLEl-GS' SignalInterface updates CSR/SIGLBLID with the frontend's semantics, no wait.
//  * Presentation: a GSRasterBackend installed with GS::setRasterBackend; Present() = flush + vsync + synchronous
//    GPU->CPU readback (RGBA8) once per VSync tick latched by the window. Skipped ticks are counted, never hidden.
//  * Checkpoint: at the first GIF packet the guest VRAM (4 MiB, restored by the checkpoint) and the frontend's
//    register state are imported into paraLLEl-GS (registers the frontend does not keep are listed in the log).
//  * Anything that still reaches the software frontend in this mode (stub writeRegister draws, native upload chains,
//    HLE clears, CPU VRAM accesses, local->host) is counted; image uploads are forwarded as GIF, the rest is logged.
#include "dmc_gs_pgs.h"
#include "dmc_pgs_core.h"

#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "runtime/gs/gs_backend.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/gs/ps2_gif_arbiter.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
using clk = std::chrono::steady_clock;
double msSince(clk::time_point t) { return std::chrono::duration<double, std::milli>(clk::now() - t).count(); }

// Layout mirror of GifArbiter (ps2_gif_arbiter.h: m_processFn then m_queue). Checked by size; validated at run time
// on every lookup (a packet that cannot be found is counted and sent on PATH index 3).
struct GifArbiterMirror
{
    GifArbiter::ProcessPacketFn processFn;
    std::vector<GifArbiterPacket> queue;
};
static_assert(sizeof(GifArbiterMirror) == sizeof(GifArbiter), "GifArbiter layout changed: PATH recovery invalid");

struct Stats
{
    uint64_t packets[4] = {}, bytes[4] = {}, pathNotFound = 0, oddSize = 0, presents = 0, presentFail = 0,
             skippedTicks = 0, signals = 0, finishes = 0, labels = 0, pseudoWrites = 0, feSubmits = 0,
             feTransfers = 0, feUploadBytes = 0, feL2H = 0, feClears = 0, feReadVram = 0, feWriteVram = 0, imports = 0;
    double gifWorkMs = 0, gifLockMs = 0, gifHandlerMs = 0, presentLockMs = 0, presentFlushMs = 0, presentVsyncMs = 0,
           presentReadbackMs = 0, presentTotalMs = 0;
};

struct HwPath { bool act = false; uint64_t hi = 0; uint32_t flg = 0, nloop = 0, nreg = 0, loop = 0, reg = 0; };

struct State
{
    PS2Runtime *rt = nullptr;
    GifArbiter arbiter;
    size_t cursor = 0;
    bool imported = false;
    uint64_t lastPresentTick = UINT64_MAX;
    std::mutex statsMutex;
    Stats s, w; // totals, window
    clk::time_point windowStart = clk::now();
    HwPath hw[4];
    GSTransferCommand pendingTransfer{};
    bool havePendingTransfer = false;
    std::string importNote;
    std::atomic<uint64_t> presentCalls{0};
};
State &st()
{
    static State s;
    return s;
}

// --- privileged registers ----------------------------------------------------------------------------------------
void applyPseudo(uint8_t addr, uint64_t v)
{
    GSRegisters &r = st().rt->memory().gs();
    switch (addr) // same set and semantics as GS::writeRegisterUnlocked (gs_frontend.cpp)
    {
    case 0x59: r.dispfb1 = v; break;
    case 0x5a: r.display1 = v; break;
    case 0x5b: r.dispfb2 = v; break;
    case 0x5c: r.display2 = v; break;
    case 0x5f: r.bgcolor = v; break;
    default: return;
    }
    ++st().s.pseudoWrites;
}

// Hardware-view walk (tag state per PATH) used only to find the stub pseudo-registers in the stream.
void hwFeed(int idx, const uint8_t *d, uint32_t n)
{
    HwPath &p = st().hw[idx & 3];
    uint32_t off = 0;
    while (off + 16 <= n)
    {
        uint64_t lo, hi;
        std::memcpy(&lo, d + off, 8);
        std::memcpy(&hi, d + off + 8, 8);
        if (!p.act)
        {
            off += 16;
            p.hi = hi; p.flg = uint32_t((lo >> 58) & 3); p.nloop = uint32_t(lo & 0x7FFF);
            p.nreg = uint32_t((lo >> 60) & 0xF); if (p.nreg == 0) p.nreg = 16;
            p.loop = p.reg = 0; p.act = p.nloop != 0;
            continue;
        }
        if (p.flg == 0)
        {
            off += 16;
            if (((p.hi >> (4 * p.reg)) & 0xF) == 0xE)
            {
                const uint8_t a = uint8_t(hi & 0xFF);
                if (a >= 0x59 && a <= 0x5f) applyPseudo(a, lo);
            }
            if (++p.reg == p.nreg) { p.reg = 0; if (++p.loop == p.nloop) p.act = false; }
        }
        else if (p.flg == 1)
        {
            off += 16;
            for (int half = 0; half < 2 && p.act; ++half)
                if (++p.reg == p.nreg) { p.reg = 0; if (++p.loop == p.nloop) p.act = false; }
        }
        else
        {
            const uint32_t avail = (n - off) / 16, rem = p.nloop - p.loop, take = avail < rem ? avail : rem;
            off += take * 16;
            p.loop += take;
            if (p.loop == p.nloop) p.act = false;
        }
    }
}

dmcpgs::PrivRegs privFromRuntime(uint32_t &field)
{
    const GSRegisters &r = st().rt->memory().gs();
    dmcpgs::PrivRegs p;
    // SMODE1/SRFSH/SYNCH1/SYNCH2/SYNCV: written by the kernel's SetGsCrt on hardware, not modelled by the runtime
    // (0 there). PAL interlaced values (from the PCSX2 dumps of PERF_010) when the runtime has none.
    const uint64_t v[15] = {r.pmode, r.smode1 ? r.smode1 : 0x740816504ull, r.smode2, r.srfsh ? r.srfsh : 0x8ull,
                            r.synch1 ? r.synch1 : 0x7f5c21fc83030ull, r.synch2 ? r.synch2 : 0x3484bcull,
                            r.syncv ? r.syncv : 0xa9000502101401ull, r.dispfb1, r.display1, r.dispfb2, r.display2,
                            r.extbuf, r.extdata, r.extwrite, r.bgcolor};
    std::memcpy(p.lo, v, sizeof(v));
    p.csr = r.csr.load(std::memory_order_acquire);
    p.imr = r.imr;
    p.busdir = r.busdir;
    p.siglblid = r.siglblid;
    field = uint32_t((p.csr >> 13) & 1u);
    return p;
}

// --- state import after a checkpoint load ------------------------------------------------------------------------
uint64_t encPrim(const GSPrimReg &p)
{
    return uint64_t(p.type) | (uint64_t(p.iip) << 3) | (uint64_t(p.tme) << 4) | (uint64_t(p.fge) << 5) |
           (uint64_t(p.abe) << 6) | (uint64_t(p.aa1) << 7) | (uint64_t(p.fst) << 8) | (uint64_t(p.ctxt) << 9) |
           (uint64_t(p.fix) << 10);
}

void importFromRuntime()
{
    State &S = st();
    const GSDebugSnapshot s = S.rt->gs().getDebugSnapshot();
    dmcpgs::RawGsState g;
    g.prim = encPrim(s.prim);
    g.texclut = uint64_t(s.texclut.cbw) | (uint64_t(s.texclut.cou) << 6) | (uint64_t(s.texclut.cov) << 12);
    g.scanmsk = s.scanmsk;
    g.texa = uint64_t(s.texa.ta0) | (uint64_t(s.texa.aem) << 15) | (uint64_t(s.texa.ta1) << 32);
    g.dimx = s.dimx;
    g.dthe = s.dthe;
    g.colclamp = s.colclamp;
    g.bitbltbuf = uint64_t(s.bitbltbuf.sbp) | (uint64_t(s.bitbltbuf.sbw) << 16) | (uint64_t(s.bitbltbuf.spsm) << 24) |
                  (uint64_t(s.bitbltbuf.dbp) << 32) | (uint64_t(s.bitbltbuf.dbw) << 48) | (uint64_t(s.bitbltbuf.dpsm) << 56);
    g.trxpos = uint64_t(s.trxpos.ssax) | (uint64_t(s.trxpos.ssay) << 16) | (uint64_t(s.trxpos.dsax) << 32) |
               (uint64_t(s.trxpos.dsay) << 48) | (uint64_t(s.trxpos.dir) << 59);
    g.trxreg = uint64_t(s.trxreg.rrw) | (uint64_t(s.trxreg.rrh) << 32);
    g.trxdir = 3; // idle at a checkpoint safe point (checkpointIdle refuses a partial transfer)
    for (int i = 0; i < 2; ++i)
    {
        const GSContext &c = s.ctx[i];
        uint64_t *x = g.ctx[i];
        x[0] = uint64_t(c.xyoffset.ofx) | (uint64_t(c.xyoffset.ofy) << 32);
        x[1] = uint64_t(c.tex0.tbp0) | (uint64_t(c.tex0.tbw) << 14) | (uint64_t(c.tex0.psm) << 20) |
               (uint64_t(c.tex0.tw) << 26) | (uint64_t(c.tex0.th) << 30) | (uint64_t(c.tex0.tcc) << 34) |
               (uint64_t(c.tex0.tfx) << 35) | (uint64_t(c.tex0.cbp) << 37) | (uint64_t(c.tex0.cpsm) << 51) |
               (uint64_t(c.tex0.csm) << 55) | (uint64_t(c.tex0.csa) << 56) | (uint64_t(c.tex0.cld) << 61);
        x[2] = c.tex1; x[3] = c.clamp; x[4] = c.miptbp1; x[5] = c.miptbp2;
        x[6] = uint64_t(c.scissor.x0) | (uint64_t(c.scissor.x1) << 16) | (uint64_t(c.scissor.y0) << 32) |
               (uint64_t(c.scissor.y1) << 48);
        x[7] = c.alpha; x[8] = c.test; x[9] = c.fba;
        x[10] = uint64_t(c.frame.fbp) | (uint64_t(c.frame.fbw) << 16) | (uint64_t(c.frame.psm) << 24) |
                (uint64_t(c.frame.fbmsk) << 32);
        x[11] = uint64_t(c.zbuf.zbp) | (uint64_t(c.zbuf.psm & 0xF) << 24) | (uint64_t(c.zbuf.zmask) << 32);
    }
    dmcpgs::importState(S.rt->memory().getGSVRAM(), g);
    S.imported = true;
    ++S.s.imports;
    S.importNote = "registers from GS::getDebugSnapshot(); not kept by the frontend (defaults used): PRMODECONT=1, "
                   "PABE=0, FOGCOL=0, RGBAQ/ST/UV/FOG vertex values, GIF path state (idle)";
    std::fprintf(stderr, "[PGS] state imported at tick %llu: VRAM 4 MiB from PS2Memory, %s; l2h pending %zu B\n",
                 (unsigned long long)S.rt->eeScheduler().currentVSyncTick(), S.importNote.c_str(),
                 s.localToHostPendingBytes);
}

// --- GIF from the arbiter ----------------------------------------------------------------------------------------
int recoverPath(const uint8_t *data)
{
    State &S = st();
    const auto &q = reinterpret_cast<const GifArbiterMirror *>(&S.arbiter)->queue;
    if (S.cursor < q.size() && q[S.cursor].data.data() == data)
        return static_cast<int>(q[S.cursor++].pathId);
    for (size_t i = 0; i < q.size(); ++i)
        if (q[i].data.data() == data)
        {
            S.cursor = i + 1;
            return static_cast<int>(q[i].pathId);
        }
    S.cursor = 0;
    return -1;
}

void onArbiterPacket(const uint8_t *data, uint32_t size)
{
    State &S = st();
    const auto t0 = clk::now();
    if (!S.imported)
        importFromRuntime();
    int path = recoverPath(data);
    if (path < 1 || path > 3)
    {
        ++S.s.pathNotFound;
        path = 3;
    }
    if (size % 16u)
    {
        ++S.s.oddSize;
        size &= ~15u;
    }
    hwFeed(path, data, size);
    double work = 0, lockWait = 0;
    dmcpgs::gifTransfer(uint32_t(path), data, size, work, lockWait);
    std::lock_guard<std::mutex> lk(S.statsMutex);
    for (Stats *x : {&S.s, &S.w})
    {
        ++x->packets[path];
        x->bytes[path] += size;
        x->gifWorkMs += work;
        x->gifLockMs += lockWait;
        x->gifHandlerMs += msSince(t0);
    }
}

void sendSynthesized(const std::vector<uint8_t> &pkt) // stub / HLE paths re-expressed as GIF, PATH index 0
{
    double work = 0, lockWait = 0;
    dmcpgs::gifTransfer(0, pkt.data(), pkt.size(), work, lockWait);
}

// --- signals -----------------------------------------------------------------------------------------------------
void sigSignal(void *, uint64_t v) // GS_REG_SIGNAL semantics of gs_frontend.cpp
{
    GSRegisters &r = st().rt->memory().gs();
    const uint32_t id = uint32_t(v & 0xFFFFFFFF), mask = uint32_t(v >> 32);
    uint32_t lo = uint32_t(r.siglblid & 0xFFFFFFFF);
    lo = (lo & ~mask) | (id & mask);
    r.siglblid = (r.siglblid & 0xFFFFFFFF00000000ull) | lo;
    r.csr.fetch_or(0x1);
    ++st().s.signals;
}
void sigFinish(void *, uint64_t)
{
    st().rt->memory().gs().csr.fetch_or(0x2);
    ++st().s.finishes;
}
void sigLabel(void *, uint64_t v)
{
    GSRegisters &r = st().rt->memory().gs();
    const uint32_t id = uint32_t(v & 0xFFFFFFFF), mask = uint32_t(v >> 32);
    uint32_t hi = uint32_t(r.siglblid >> 32);
    hi = (hi & ~mask) | (id & mask);
    r.siglblid = (uint64_t(hi) << 32) | (r.siglblid & 0xFFFFFFFF);
    ++st().s.labels;
}

// --- presentation backend ----------------------------------------------------------------------------------------
void logStats(bool final)
{
    State &S = st();
    std::lock_guard<std::mutex> lk(S.statsMutex);
    const double sec = std::chrono::duration<double>(clk::now() - S.windowStart).count();
    if (!final && sec < 2.0)
        return;
    const Stats &w = S.w;
    const double pr = w.presents ? double(w.presents) : 1.0;
    std::string gpu;
    const double gpuMs = dmcpgs::gpuTimestampsMs(&gpu);
    std::fprintf(stderr,
                 "[PGS] %s window=%.2fs presents=%llu (%.2f/s) skippedTicks=%llu presentFail=%llu packets=[%llu,%llu,%llu,%llu] "
                 "MB=[%.2f,%.2f,%.2f,%.2f] gifWorkMsPerPresent=%.3f gifLockMsPerPresent=%.3f gifHandlerMsPerPresent=%.3f "
                 "present{lock=%.3f flush=%.3f vsync=%.3f readback=%.3f total=%.3f}ms pathNotFound=%llu oddSize=%llu "
                 "signal=%llu finish=%llu label=%llu pseudo=%llu fe{submit=%llu transfer=%llu uploadB=%llu l2h=%llu "
                 "clear=%llu readVram=%llu writeVram=%llu} imports=%llu gpuTimestampsTotalMs=%.1f %s\n",
                 final ? "FINAL" : "stats", sec, (unsigned long long)w.presents, w.presents / sec,
                 (unsigned long long)w.skippedTicks, (unsigned long long)w.presentFail,
                 (unsigned long long)w.packets[0], (unsigned long long)w.packets[1], (unsigned long long)w.packets[2],
                 (unsigned long long)w.packets[3], w.bytes[0] / 1e6, w.bytes[1] / 1e6, w.bytes[2] / 1e6,
                 w.bytes[3] / 1e6, w.gifWorkMs / pr, w.gifLockMs / pr, w.gifHandlerMs / pr, w.presentLockMs / pr,
                 w.presentFlushMs / pr, w.presentVsyncMs / pr, w.presentReadbackMs / pr, w.presentTotalMs / pr,
                 (unsigned long long)S.s.pathNotFound, (unsigned long long)S.s.oddSize, (unsigned long long)S.s.signals,
                 (unsigned long long)S.s.finishes, (unsigned long long)S.s.labels, (unsigned long long)S.s.pseudoWrites,
                 (unsigned long long)S.s.feSubmits, (unsigned long long)S.s.feTransfers,
                 (unsigned long long)S.s.feUploadBytes, (unsigned long long)S.s.feL2H, (unsigned long long)S.s.feClears,
                 (unsigned long long)S.s.feReadVram, (unsigned long long)S.s.feWriteVram,
                 (unsigned long long)S.s.imports, gpuMs, gpu.c_str());
    S.w = Stats{};
    S.windowStart = clk::now();
}

class PgsPresentBackend final : public GSRasterBackend
{
public:
    void Initialize(uint8_t *, uint32_t) override {}
    void Reset() override { std::fprintf(stderr, "[PGS] backend Reset() (no-op)\n"); }
    void Submit(const GSPrimitiveBatch &) override // a draw reconstructed by the software frontend (stub path)
    {
        if (st().s.feSubmits++ == 0)
            std::fprintf(stderr, "[PGS] WARNING: the software frontend produced a draw (stub/native path); not rendered by the GPU GS\n");
    }
    void BeginTransfer(const GSTransferCommand &c) override
    {
        ++st().s.feTransfers;
        st().pendingTransfer = c;
        st().havePendingTransfer = true;
        if (c.direction == 1)
            ++st().s.feL2H;
    }
    void UploadImage(const uint8_t *data, uint32_t size) override // native upload chains: re-expressed as GIF
    {
        State &S = st();
        if (!S.havePendingTransfer || S.pendingTransfer.direction != 0 || !data || !size)
            return;
        const GSTransferCommand &c = S.pendingTransfer;
        const uint64_t bitbltbuf = uint64_t(c.bitbltbuf.sbp) | (uint64_t(c.bitbltbuf.sbw) << 16) |
                                   (uint64_t(c.bitbltbuf.spsm) << 24) | (uint64_t(c.bitbltbuf.dbp) << 32) |
                                   (uint64_t(c.bitbltbuf.dbw) << 48) | (uint64_t(c.bitbltbuf.dpsm) << 56);
        const uint64_t trxpos = uint64_t(c.trxpos.ssax) | (uint64_t(c.trxpos.ssay) << 16) |
                                (uint64_t(c.trxpos.dsax) << 32) | (uint64_t(c.trxpos.dsay) << 48) |
                                (uint64_t(c.trxpos.dir) << 59);
        const uint64_t trxreg = uint64_t(c.trxreg.rrw) | (uint64_t(c.trxreg.rrh) << 32);
        const uint32_t qw = (size + 15u) / 16u;
        std::vector<uint8_t> pkt(96u + qw * 16u, 0);
        uint64_t *q = reinterpret_cast<uint64_t *>(pkt.data());
        q[0] = 4ull | (1ull << 60); q[1] = 0xE;
        q[2] = bitbltbuf; q[3] = 0x50; q[4] = trxpos; q[5] = 0x51; q[6] = trxreg; q[7] = 0x52; q[8] = 0; q[9] = 0x53;
        q[10] = uint64_t(qw) | (1ull << 15) | (2ull << 58); q[11] = 0;
        std::memcpy(pkt.data() + 96, data, size);
        sendSynthesized(pkt);
        S.s.feUploadBytes += size;
    }
    void Flush() override {}
    void TextureFlush() override {}
    void Sync(GSSyncReason) override {}
    PresentationFrame Present(const GSPresentationRequest &request) override
    {
        State &S = st();
        PresentationFrame f;
        const auto t0 = clk::now();
        ++S.presentCalls;
        if (S.lastPresentTick != UINT64_MAX && request.vsyncTick > S.lastPresentTick + 1)
        {
            std::lock_guard<std::mutex> lk(S.statsMutex);
            S.s.skippedTicks += request.vsyncTick - S.lastPresentTick - 1;
            S.w.skippedTicks += request.vsyncTick - S.lastPresentTick - 1;
        }
        S.lastPresentTick = request.vsyncTick;
        if (!S.imported) // nothing reached the GPU yet (before the first GIF packet)
            return f;
        uint32_t field = 0;
        const dmcpgs::PrivRegs priv = privFromRuntime(field);
        dmcpgs::PresentTimes t;
        std::vector<uint8_t> packed;
        uint32_t pw = 0, ph = 0;
        bool ok = dmcpgs::present(priv, field, packed, pw, ph, t);
        if (ok)
        {
            // GS::copyLatchedHostPresentationFrame reads rows with a fixed 640-pixel stride (kHostFrameWidth), whatever
            // the declared width: re-stride into a 640x512 buffer (the software backend's layout).
            constexpr uint32_t kStride = 640u, kMaxH = 512u;
            f.width = pw < kStride ? pw : kStride;
            f.height = ph < kMaxH ? ph : kMaxH;
            f.pixels.assign(size_t(kStride) * kMaxH * 4u, 0u);
            for (uint32_t y = 0; y < f.height; ++y)
                std::memcpy(f.pixels.data() + size_t(y) * kStride * 4u, packed.data() + size_t(y) * pw * 4u,
                            size_t(f.width) * 4u);
        }
        {
            std::lock_guard<std::mutex> lk(S.statsMutex);
            for (Stats *x : {&S.s, &S.w})
            {
                ++x->presents;
                if (!ok) ++x->presentFail;
                x->presentLockMs += t.lockWaitMs;
                x->presentFlushMs += t.flushMs;
                x->presentVsyncMs += t.vsyncMs;
                x->presentReadbackMs += t.readbackMs;
                x->presentTotalMs += msSince(t0);
            }
        }
        if (!ok)
            f = PresentationFrame{};
        // DMC_PGS_DUMP_DIR=<dir>: write the presented frame (the exact pixels handed to the window) every
        // DMC_PGS_DUMP_EVERY presents (default 25), at most DMC_PGS_DUMP_MAX files (default 20). Raw RGBA with the
        // PERF_010 16-byte header ('RGBA', w, h, VkFormat 37).
        static const char *dumpDir = std::getenv("DMC_PGS_DUMP_DIR");
        static const uint64_t dumpEvery = std::getenv("DMC_PGS_DUMP_EVERY") ? std::strtoull(std::getenv("DMC_PGS_DUMP_EVERY"), nullptr, 0) : 25u;
        static const uint64_t dumpMax = std::getenv("DMC_PGS_DUMP_MAX") ? std::strtoull(std::getenv("DMC_PGS_DUMP_MAX"), nullptr, 0) : 20u;
        static uint64_t dumped = 0, seen = 0;
        if (ok && dumpDir && dumped < dumpMax && dumpEvery && (seen++ % dumpEvery) == 0)
        {
            char name[512];
            std::snprintf(name, sizeof(name), "%s/present_t%llu.rgba", dumpDir, (unsigned long long)request.vsyncTick);
            if (FILE *fp = std::fopen(name, "wb"))
            {
                const uint32_t hdr[4] = {0x41424752u, f.width, f.height, 37u};
                std::fwrite(hdr, sizeof(hdr), 1, fp);
                for (uint32_t y = 0; y < f.height; ++y) // rows of the declared width (buffer stride is 640)
                    std::fwrite(f.pixels.data() + size_t(y) * 640u * 4u, 1, size_t(f.width) * 4u, fp);
                std::fclose(fp);
                ++dumped;
            }
        }
        logStats(false);
        return f;
    }
    bool ClearFramebuffer(const GSContext &, uint32_t) override { ++st().s.feClears; return false; }
    uint32_t ConsumeLocalToHostBytes(uint8_t *, uint32_t) override { return 0u; }
    uint32_t ReadVram(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) const override { ++st().s.feReadVram; return 0u; }
    void WriteVram(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override { ++st().s.feWriteVram; }
    void SnapshotVram(std::vector<uint8_t> &out) const override { dmcpgs::readVram(out); }
    GSTransferSnapshot GetTransferSnapshot() const override { return GSTransferSnapshot{}; }
    ~PgsPresentBackend() override { logStats(true); }
};
} // namespace

bool dmcStartPgsBackend(PS2Runtime &runtime)
{
    const char *sel = std::getenv("DMC_GS_BACKEND");
    if (!sel || std::string(sel) != "pgs")
        return false;
    if (std::getenv("DMC_GS_ASYNC"))
    {
        std::fprintf(stderr, "[PGS] DMC_GS_ASYNC is set: not compatible with the GPU GS prototype; GPU GS not installed\n");
        return false;
    }
    int dev = -1;
    if (const char *d = std::getenv("DMC_PGS_DEVICE"))
        dev = std::atoi(d);
    const bool ts = std::getenv("DMC_PGS_TIMESTAMPS") && std::string(std::getenv("DMC_PGS_TIMESTAMPS")) == "1";
    dmcpgs::SignalCallbacks cb;
    cb.onSignal = &sigSignal;
    cb.onFinish = &sigFinish;
    cb.onLabel = &sigLabel;
    std::string gpu, err;
    State &S = st();
    S.rt = &runtime;
    if (!dmcpgs::init(dev, ts, cb, gpu, err))
    {
        std::fprintf(stderr, "[PGS] initialisation failed (%s): GPU GS not installed, software GS unchanged\n", err.c_str());
        return false;
    }
    S.arbiter.setProcessPacketFn([](const uint8_t *data, uint32_t size) { onArbiterPacket(data, size); });
    runtime.memory().setGifArbiter(&S.arbiter);
    runtime.gs().setRasterBackend(std::make_unique<PgsPresentBackend>());
    // PERF_012 diagnostic watchdog (no behaviour change): reports a present stuck in a stage for > 2 s, or no
    // present call for > 3 s while VSync ticks advance.
    std::thread([&runtime] {
        uint64_t lastCalls = 0, lastTick = 0; int quiet = 0; int lastReported = -1;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            double since = 0, gsince = 0;
            const int s = dmcpgs::presentStage(since);
            const int gin = dmcpgs::gifInFlight(gsince);
            const uint64_t tick = runtime.eeScheduler().currentVSyncTick();
            const uint64_t calls = st().presentCalls.load();
            if (s != 0 && since > 2000.0 && s != lastReported) {
                std::fprintf(stderr, "[PGS:watchdog] present stuck in stage %d for %.0f ms (tick %llu, gifTransfer holding lock=%d for %.0f ms)\n", s, since, (unsigned long long)tick, gin, gsince);
                lastReported = s;
            } else if (s == 0) lastReported = -1;
            quiet = (calls == lastCalls && tick > lastTick) ? quiet + 1 : 0;
            if (quiet == 3) std::fprintf(stderr, "[PGS:watchdog] no present call for 3 s while ticks advance (tick %llu, stage %d, gifTransfer holding lock=%d for %.0f ms)\n", (unsigned long long)tick, s, gin, gsince);
            lastCalls = calls; lastTick = tick;
        }
    }).detach();
    std::fprintf(stderr, "[PGS] GPU GS installed: paraLLEl-GS on '%s' (device index %d%s), GPU timestamps %d; software "
                         "frontend receives no GIF packet in this mode\n",
                 gpu.c_str(), dev, dev < 0 ? " = Granite default, discrete preferred" : "", ts ? 1 : 0);
    return true;
}
