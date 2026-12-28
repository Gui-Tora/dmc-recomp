// PERF_012/013/014A (experimental, opt-in): paraLLEl-GS as the GS of DMC-Recomp, runtime side.
//  * GIF: an own GifArbiter is installed with PS2Memory::setGifArbiter (public). Its process function forwards every
//    raw packet to paraLLEl-GS on the packet's real PATH, in the arbiter's processing order. The software frontend
//    receives no packet. paraLLEl-GS keeps GIF tag state per PATH across packets.
//    The arbiter's process function has no PATH argument; since PERF_014A the PATH (and the DIRECTHL / IMAGE flags)
//    come from vendor patch 43 (PERF_014A_gif_arbiter_packet_info: gifArbiterCurrentPacket(), valid only during the
//    synchronous delivery by GifArbiter::drain()). The former layout mirror of GifArbiter and the queue search are
//    gone. A packet delivered without an identity is NOT sent (never PATH3 by default): explicit error, counted, the
//    stream is marked unreliable.
//  * Privileged registers: PS2Memory::gs() (GSRegisters); stub pseudo-registers 0x59-0x5f found in the GIF stream
//    are applied to it with the frontend's semantics. SMODE1/SRFSH/SYNCH1/SYNCH2/SYNCV: PAL kernel values when 0.
//  * SIGNAL/FINISH/LABEL: paraLLEl-GS' SignalInterface updates CSR/SIGLBLID (game thread, inside gif_transfer).
//  * Presentation (PERF_013): the scanout of a VSync tick is made by the game thread, in GIF stream order, at the
//    first GIF packet after the tick changed (flush + vsync + copy into a ring slot + submit, see dmc_pgs_core.h);
//    a worker waits for the fence and publishes the pixels. Ticks without GIF traffic are scanned out by the worker
//    (fallback). The window's Present() only copies the newest published frame: it never touches the GPU, so a
//    minimised window (raylib stops its loop) no longer stops the GPU pipeline, and the game thread never waits for
//    the window.
//  * Fallback registers (PERF_013R): the privileged registers are written by the game thread only (guest stores, GS
//    stubs, and the scheduler's VBlankStart, which runs on the executor = game thread). The game thread publishes a
//    snapshot of them after every forwarded GIF packet (seqlock of atomics: it never blocks); the fallback uses that
//    snapshot (never GSRegisters' plain fields) and FIELD = tick & 1 (EeScheduler's VBlankStart rule). A fallback
//    scanout therefore shows the registers as of the last GIF packet. DMC_PGS_FALLBACK=0 disables it.
//  * Scanout accounting (PERF_013R): a tick is claimed by the core under the GS mutex (dmcpgs::ScanResult); a tick is
//    marked as scanned out here only when the core consumed it. A fallback without a free slot does not consume it.
//  * Test injections (PERF_013R: shutdown at tick, fence delay, fallback only, fallback race, GIF gap; PERF_014A: GIF
//    stream digest) exist only in builds with DMC_PGS_TEST_HOOKS (CMake option, OFF by default); a normal build
//    ignores DMC_PGS_TEST_* variables and says so.
//  * Checkpoint: at the first GIF packet the guest VRAM and the frontend's register state are imported. Checkpoint
//    SAVE is refused while the GPU GS is active (the guest VRAM lives in GPU memory; GetTransferSnapshot reports a
//    pending local->host transfer so the safe-point gate refuses, and an explicit line says why).
//  * Anything that still reaches the software frontend (stub draws, HLE clears, CPU VRAM reads/writes, local->host)
//    is reported as an explicit error and counted; image uploads are forwarded as GIF.
//  * Lifetime: the watchdog and the worker are owned threads, stopped and joined before the backend, the Vulkan
//    device or PS2Memory go away; nothing here dereferences the scheduler (destroyed before the GS).
#include "dmc_gs_pgs.h"
#include "dmc_pgs_core.h"
#include "dmc_pgs_diag.h"

#include "ps2_runtime.h"
#include "runtime/gs/gs_backend.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/gs/ps2_gif_arbiter.h"
#include "runtime/gs/ps2_gif_arbiter_packet.h" // vendor patch 43 (PERF_014A)
#include "raylib.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
using A64 = std::atomic<uint64_t>;
struct Counters // atomics: written by the game, render or worker thread, read by the watchdog
{
    A64 packets[4] = {}, bytes[4] = {}, pathNotFound{0}, oddSize{0}, signals{0}, finishes{0}, labels{0},
        pseudoWrites{0}, feSubmits{0}, feTransfers{0}, feUploadBytes{0}, feL2H{0}, feL2HConsume{0}, feClears{0},
        feReadVram{0}, feWriteVram{0}, imports{0}, presentCalls{0}, presentsNew{0}, presentsRepeat{0},
        presentsEmpty{0}, checkpointGate{0}, vramSnapshots{0}, visibleLatencyUs{0},
        droppedLostDevice{0}, presentWaits{0}, presentWaitTimeouts{0}, presentWaitUs{0}, presentsLate{0},
        presentTimeoutsNoValid{0}, fieldMismatch{0}, snapReadFail{0}, fallbackNoSnapshot{0},
        fallbackNoSlotRetries{0}, testGapDropped{0};
};

struct HwPath { bool act = false; uint64_t hi = 0; uint32_t flg = 0, nloop = 0, nreg = 0, loop = 0, reg = 0; };

// Privileged-register snapshot published by the game thread (single writer) for the fallback (reader). Seqlock over
// atomics: no data race, the writer never blocks, the reader retries a bounded number of times.
struct RegSnapshot
{
    static constexpr int kN = 19; // lo[15], csr, imr, busdir, siglblid
    std::atomic<uint64_t> seq{0};
    std::atomic<uint64_t> v[kN] = {};
};

struct State
{
    PS2Runtime *rt = nullptr;       // install time and game thread only
    GSRegisters *regs = nullptr;    // lives in PS2Memory, which outlives the GS (and this backend)
    GifArbiter arbiter;
    std::atomic<bool> imported{false};
    std::atomic<bool> streamUnreliable{false};
    std::atomic<uint64_t> lastScanTick{UINT64_MAX};
    std::atomic<uint64_t> gameIntentTick{0}; // the game thread started the scanout of this tick (fallback veto)
    std::atomic<uint64_t> lastPacketUs{0};
    HwPath hw[4];                   // game thread
    GSTransferCommand pendingTransfer{}; // game thread (frontend callbacks)
    bool havePendingTransfer = false;
    RegSnapshot snap;               // written by the game thread, read by the fallback
    uint32_t fallbackQuietUs = 40000u;
    bool fallbackEnabled = true;    // install time
    Counters n;
#ifdef DMC_PGS_TEST_HOOKS
    struct
    {
        uint64_t shutdownAtTick = 0, gapFrom = 0, gapLen = 0;
        int gapState = 0;           // game thread: 0 before, 1 dropping, 2 done
        bool fallbackOnly = false;
    } test;
#endif
    // watchdog
    std::mutex wdMutex;
    std::condition_variable wdCv;
    bool wdStop = false;
    std::thread watchdog;
    std::atomic<bool> shutDown{false};
    std::mutex shutdownMutex;
};
State &st()
{
    static State s;
    return s;
}

void errorOnce(std::atomic<int> &count, int limit, const char *fmt, ...)
{
    if (count.fetch_add(1) >= limit)
        return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
}

// --- privileged registers ----------------------------------------------------------------------------------------
void applyPseudo(uint8_t addr, uint64_t v)
{
    GSRegisters &r = *st().regs;
    switch (addr) // same set and semantics as GS::writeRegisterUnlocked (gs_frontend.cpp)
    {
    case 0x59: r.dispfb1 = v; break;
    case 0x5a: r.display1 = v; break;
    case 0x5b: r.dispfb2 = v; break;
    case 0x5c: r.display2 = v; break;
    case 0x5f: r.bgcolor = v; break;
    default: return;
    }
    ++st().n.pseudoWrites;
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

// Game thread only (the single writer of the plain GSRegisters fields): consistent with the GIF stream. The fallback
// never calls this; it reads the snapshot below (PERF_013R; B4's fallback read the plain fields from the worker).
dmcpgs::PrivRegs privFromRegs(uint32_t &field)
{
    const GSRegisters &r = *st().regs;
    dmcpgs::PrivRegs p;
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

// Game thread: publish the registers as of the end of the last forwarded GIF packet.
void publishSnapshot()
{
    RegSnapshot &q = st().snap;
    uint32_t f = 0;
    const dmcpgs::PrivRegs p = privFromRegs(f);
    const uint64_t s0 = q.seq.load(std::memory_order_relaxed);
    q.seq.store(s0 + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (int i = 0; i < 15; ++i)
        q.v[i].store(p.lo[i], std::memory_order_relaxed);
    q.v[15].store(p.csr, std::memory_order_relaxed);
    q.v[16].store(p.imr, std::memory_order_relaxed);
    q.v[17].store(p.busdir, std::memory_order_relaxed);
    q.v[18].store(p.siglblid, std::memory_order_relaxed);
    q.seq.store(s0 + 2, std::memory_order_release);
}

// Fallback (worker): a coherent copy of the last published snapshot; false if none yet or the writer kept it busy.
bool readSnapshot(dmcpgs::PrivRegs &p)
{
    const RegSnapshot &q = st().snap;
    for (int tries = 0; tries < 64; ++tries)
    {
        const uint64_t s1 = q.seq.load(std::memory_order_acquire);
        if (s1 == 0)
            return false;
        if (s1 & 1u)
        {
            std::this_thread::yield();
            continue;
        }
        uint64_t v[RegSnapshot::kN];
        for (int i = 0; i < RegSnapshot::kN; ++i)
            v[i] = q.v[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (q.seq.load(std::memory_order_relaxed) != s1)
            continue;
        std::memcpy(p.lo, v, sizeof(p.lo));
        p.csr = v[15];
        p.imr = v[16];
        p.busdir = v[17];
        p.siglblid = v[18];
        return true;
    }
    ++st().n.snapReadFail;
    return false;
}

// --- state import after a checkpoint load ------------------------------------------------------------------------
thread_local bool t_inImport = false;

uint64_t encPrim(const GSPrimReg &p)
{
    return uint64_t(p.type) | (uint64_t(p.iip) << 3) | (uint64_t(p.tme) << 4) | (uint64_t(p.fge) << 5) |
           (uint64_t(p.abe) << 6) | (uint64_t(p.aa1) << 7) | (uint64_t(p.fst) << 8) | (uint64_t(p.ctxt) << 9) |
           (uint64_t(p.fix) << 10);
}

void importFromRuntime()
{
    State &S = st();
    t_inImport = true;
    const GSDebugSnapshot s = S.rt->gs().getDebugSnapshot();
    t_inImport = false;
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
    S.imported.store(true, std::memory_order_release);
    ++S.n.imports;
    std::fprintf(stderr, "[PGS] state imported at tick %llu: VRAM 4 MiB from PS2Memory, registers from "
                         "GS::getDebugSnapshot(); not kept by the frontend (defaults used): PRMODECONT=1, PABE=0, "
                         "FOGCOL=0, RGBAQ/ST/UV/FOG vertex values, GIF path state (idle)\n",
                 (unsigned long long)S.regs->vsyncTick.load(std::memory_order_acquire));
}

// --- scanout -------------------------------------------------------------------------------------------------------
// Scan out one tick and mark it as done when the core consumed it (PERF_013R). The core claims the tick under the GS
// mutex, so a race between the game thread and the fallback ends in Duplicate for the loser, never in two scanouts.
// Retry policy: NoSlot and Yielded (fallback only) leave the tick unclaimed (Yielded: the game thread is on it);
// NoSlot: retried at the worker's next idle period (>= 20 ms,
// only while the worker is idle, so never a busy loop) or scanned out by the game thread at its next GIF packet.
// Submitted / NoImage / Duplicate / Stopped / Lost are final for that tick (no retry: a repeat would give the same
// result, and the core would answer Duplicate anyway).
dmcpgs::ScanResult scanoutTick(uint64_t tick, bool fallback, const dmcpgs::PrivRegs &priv, uint32_t field)
{
    State &S = st();
    const dmcpgs::ScanResult r = dmcpgs::scanout(priv, field, tick, fallback);
    if (r == dmcpgs::ScanResult::NoSlot || r == dmcpgs::ScanResult::Yielded)
    {
        if (r == dmcpgs::ScanResult::NoSlot)
            ++S.n.fallbackNoSlotRetries;
        return r;
    }
    uint64_t cur = S.lastScanTick.load();
    while ((cur == UINT64_MAX || tick > cur) && !S.lastScanTick.compare_exchange_weak(cur, tick)) {}
    return r;
}

// Worker thread (dmc_pgs_core), every 20 ms without work: scan out a tick that saw no GIF packet for 2 field periods.
void fallbackScanout()
{
    State &S = st();
    if (!S.imported.load(std::memory_order_acquire) || S.shutDown.load())
        return;
    const uint64_t tick = S.regs->vsyncTick.load(std::memory_order_acquire);
    const uint64_t last = S.lastScanTick.load();
    if (last != UINT64_MAX && tick <= last)
        return;
    if (dmcpgs::nowUs() - S.lastPacketUs.load() < S.fallbackQuietUs)
        return; // the game thread is still producing GIF for this field; it will scan out in stream order
    dmcpgs::PrivRegs priv;
    if (!readSnapshot(priv))
    {
        ++S.n.fallbackNoSnapshot; // retried at the next idle period; the tick is not claimed
        return;
    }
    // FIELD of this tick (EeScheduler VBlankStart: FIELD = 1 on odd ticks), not the CSR captured at the last packet.
    const uint32_t field = uint32_t(tick & 1u);
    priv.csr = (priv.csr & ~0x2000ull) | (uint64_t(field) << 13);
    scanoutTick(tick, true, priv, field);
}

// Evaluated by the core under the GS mutex before a fallback claims tick: the game thread announced (before it asked
// for the GS mutex) that it is scanning this tick out at its first GIF packet, with the current registers.
bool fallbackVeto(uint64_t tick) { return st().gameIntentTick.load() >= tick; }

// --- GIF from the arbiter ----------------------------------------------------------------------------------------
// Identity of the packet being delivered (vendor patch 43). path < 0: no identity (the callback was not called by
// GifArbiter::drain() on this thread); such a packet is rejected, never sent on a guessed PATH.
struct PacketId
{
    int path = -1;
    bool directHl = false, image = false;
};
PacketId identifyPacket()
{
    PacketId id;
    GifArbiterPacketInfo info;
    if (gifArbiterCurrentPacket(info))
    {
        id.path = static_cast<int>(info.pathId);
        id.directHl = info.path2DirectHl;
        id.image = info.path3Image;
    }
    return id;
}

#ifdef DMC_PGS_TEST_HOOKS
// DMC_PGS_TEST_GIF_DIGEST=1 (test builds only, PERF_014A): digest of the GIF stream the arbiter delivers, for an exact
// comparison between builds. Per PATH: packet count, bytes and a chained FNV-1a 64 hash of the contents; globally: a
// chained hash of (PATH, DIRECTHL, IMAGE, size, content hash) in delivery order, DIRECTHL / IMAGE counts and packets
// without identity. Printed (cumulative) before the first packet of every new tick. Game thread only.
struct GifDigest
{
    bool on = false;
    uint64_t lastTick = UINT64_MAX;
    uint64_t n[4] = {}, bytes[4] = {}, h[4] = {}, g = 0, dhl = 0, img = 0, noId = 0, total = 0;
} g_digest;
uint64_t fnv(const uint8_t *d, size_t n, uint64_t h = 1469598103934665603ull)
{
    for (size_t i = 0; i < n; ++i)
        h = (h ^ d[i]) * 1099511628211ull;
    return h;
}
void digestPacket(uint64_t tick, const PacketId &id, const uint8_t *data, uint32_t size)
{
    GifDigest &D = g_digest;
    if (tick != D.lastTick)
    {
        if (D.lastTick != UINT64_MAX)
            std::fprintf(stderr, "[PGS:digest] tick=%llu total=%llu n=[%llu,%llu,%llu] bytes=[%llu,%llu,%llu] dhl=%llu "
                                 "img=%llu noId=%llu h=[%016llx,%016llx,%016llx] order=%016llx\n",
                         (unsigned long long)D.lastTick, (unsigned long long)D.total, (unsigned long long)D.n[1],
                         (unsigned long long)D.n[2], (unsigned long long)D.n[3], (unsigned long long)D.bytes[1],
                         (unsigned long long)D.bytes[2], (unsigned long long)D.bytes[3], (unsigned long long)D.dhl,
                         (unsigned long long)D.img, (unsigned long long)D.noId, (unsigned long long)D.h[1],
                         (unsigned long long)D.h[2], (unsigned long long)D.h[3], (unsigned long long)D.g);
        D.lastTick = tick;
    }
    const uint64_t ch = fnv(data, size);
    const int p = (id.path >= 1 && id.path <= 3) ? id.path : 0;
    ++D.total;
    if (!p)
        ++D.noId;
    ++D.n[p];
    D.bytes[p] += size;
    const uint64_t rec[3] = {uint64_t(p) | (uint64_t(id.directHl) << 8) | (uint64_t(id.image) << 9), uint64_t(size), ch};
    D.h[p] = fnv(reinterpret_cast<const uint8_t *>(&rec[1]), 16, D.h[p] ? D.h[p] : 1469598103934665603ull);
    D.g = fnv(reinterpret_cast<const uint8_t *>(rec), sizeof(rec), D.g ? D.g : 1469598103934665603ull);
    D.dhl += id.directHl ? 1u : 0u;
    D.img += id.image ? 1u : 0u;
}
#endif

std::atomic<int> g_errPath{0}, g_errOdd{0}, g_errLost{0};

void onArbiterPacket(const uint8_t *data, uint32_t size)
{
    State &S = st();
    if (!S.imported.load(std::memory_order_relaxed))
    {
        importFromRuntime();
        publishSnapshot();
    }
    const uint64_t tick = S.regs->vsyncTick.load(std::memory_order_acquire);
    const PacketId pid = identifyPacket();
#ifdef DMC_PGS_TEST_HOOKS
    if (g_digest.on)
        digestPacket(tick, pid, data, size);
    // DMC_PGS_TEST_GIF_GAP=X:N drops every GIF packet from the first packet boundary of tick >= X where all PATHs are
    // between GIFtags until the first such boundary of tick >= X+N: a real interval without GIF traffic while the game
    // keeps running, for the fallback. The tag walk keeps following the dropped packets, so paraLLEl-GS receives a
    // tag-aligned stream again afterwards (the image of those ticks lacks the dropped draws: test only).
    if (S.test.gapLen)
    {
        const bool idle = !S.hw[1].act && !S.hw[2].act && !S.hw[3].act;
        if (S.test.gapState == 0 && tick >= S.test.gapFrom && idle)
        {
            S.test.gapState = 1;
            std::fprintf(stderr, "[PGS] TEST: GIF gap starts at tick %llu\n", (unsigned long long)tick);
        }
        else if (S.test.gapState == 1 && tick >= S.test.gapFrom + S.test.gapLen && idle)
        {
            S.test.gapState = 2;
            std::fprintf(stderr, "[PGS] TEST: GIF gap ends at tick %llu (%llu packets dropped)\n", (unsigned long long)tick,
                         (unsigned long long)S.n.testGapDropped.load());
        }
        if (S.test.gapState == 1)
        {
            if (pid.path >= 1 && pid.path <= 3)
                hwFeed(pid.path, data, size & ~15u);
            ++S.n.testGapDropped;
            return;
        }
    }
    const bool gameScanout = !S.test.fallbackOnly;
#else
    const bool gameScanout = true;
#endif
    // Stream order: a VSync tick that changed since the last packet is scanned out before this packet is drawn.
    if (gameScanout && tick != S.lastScanTick.load(std::memory_order_relaxed))
    {
        uint32_t field = 0;
        const dmcpgs::PrivRegs priv = privFromRegs(field);
        if (field != uint32_t(tick & 1u))
            ++S.n.fieldMismatch; // diagnostic: CSR.FIELD should follow the tick parity on this thread
        S.lastPacketUs.store(dmcpgs::nowUs(), std::memory_order_relaxed); // GIF traffic: no fallback now
        S.gameIntentTick.store(tick);                                     // before the GS mutex (veto, PERF_013R)
        scanoutTick(tick, false, priv, field);
    }
    S.lastPacketUs.store(dmcpgs::nowUs(), std::memory_order_relaxed);
    const int path = pid.path;
    if (path < 1 || path > 3)
    {
        ++S.n.pathNotFound;
        S.streamUnreliable.store(true);
        errorOnce(g_errPath, 5, "[PGS] ERROR: GIF packet (%u bytes) delivered without an arbiter packet identity "
                                "(not inside GifArbiter::drain() on this thread): PATH unknown, packet NOT sent (the GPU "
                                "image is no longer reliable)\n",
                  size);
        return;
    }
    if (size % 16u)
    {
        ++S.n.oddSize;
        errorOnce(g_errOdd, 5, "[PGS] ERROR: GIF packet of %u bytes on PATH%d is not a multiple of 16; the tail is "
                               "dropped\n", size, path);
        size &= ~15u;
    }
    if (dmcpgs::deviceLost())
    {
        ++S.n.droppedLostDevice;
        errorOnce(g_errLost, 1, "[PGS] ERROR: device lost: GIF packets are no longer forwarded\n");
        return;
    }
    hwFeed(path, data, size);
    dmcpgs::gifTransfer(uint32_t(path), data, size);
    ++S.n.packets[path];
    S.n.bytes[path] += size;
    if (S.fallbackEnabled)
        publishSnapshot(); // after the packet: pseudo-registers and SIGNAL/FINISH/LABEL of this packet included
}

void sendSynthesized(const std::vector<uint8_t> &pkt) // stub / HLE uploads re-expressed as GIF on PATH index 0
{
    dmcpgs::gifTransfer(0, pkt.data(), pkt.size());
}

// --- signals (game thread, inside gif_transfer) --------------------------------------------------------------------
void sigSignal(void *, uint64_t v) // GS_REG_SIGNAL semantics of gs_frontend.cpp
{
    GSRegisters &r = *st().regs;
    const uint32_t id = uint32_t(v & 0xFFFFFFFF), mask = uint32_t(v >> 32);
    uint32_t lo = uint32_t(r.siglblid & 0xFFFFFFFF);
    lo = (lo & ~mask) | (id & mask);
    r.siglblid = (r.siglblid & 0xFFFFFFFF00000000ull) | lo;
    r.csr.fetch_or(0x1);
    ++st().n.signals;
}
void sigFinish(void *, uint64_t)
{
    st().regs->csr.fetch_or(0x2);
    ++st().n.finishes;
}
void sigLabel(void *, uint64_t v)
{
    GSRegisters &r = *st().regs;
    const uint32_t id = uint32_t(v & 0xFFFFFFFF), mask = uint32_t(v >> 32);
    uint32_t hi = uint32_t(r.siglblid >> 32);
    hi = (hi & ~mask) | (id & mask);
    r.siglblid = (uint64_t(hi) << 32) | (r.siglblid & 0xFFFFFFFF);
    ++st().n.labels;
}

// --- statistics (watchdog thread) -----------------------------------------------------------------------------------
struct Snap
{
    uint64_t presentCalls = 0, presentsNew = 0, presentsLate = 0, presentsRepeat = 0, presentsEmpty = 0, latUs = 0,
             packets[4] = {}, bytes[4] = {}, tick = 0, t = 0, pw = 0, pwt = 0, pwnv = 0, pwUs = 0;
    dmcpgs::Counters c;
};
Snap snap()
{
    State &S = st();
    Snap s;
    s.presentCalls = S.n.presentCalls; s.presentsNew = S.n.presentsNew; s.presentsLate = S.n.presentsLate;
    s.presentsRepeat = S.n.presentsRepeat; s.presentsEmpty = S.n.presentsEmpty;
    s.latUs = S.n.visibleLatencyUs;
    s.pw = S.n.presentWaits; s.pwt = S.n.presentWaitTimeouts; s.pwnv = S.n.presentTimeoutsNoValid;
    s.pwUs = S.n.presentWaitUs;
    for (int i = 0; i < 4; ++i) { s.packets[i] = S.n.packets[i]; s.bytes[i] = S.n.bytes[i]; }
    s.tick = S.regs->vsyncTick.load(std::memory_order_acquire);
    s.t = dmcpgs::nowUs();
    s.c = dmcpgs::counters();
    return s;
}

// Cumulative accounting (PERF_013R; identities in dmc_pgs_core.h), checked on every stats line and after shutdown.
// counters() reads one consistent cut (c.exact): then the ticks and mailbox identities must hold exactly, the frames
// identity up to the frames still in the ring, and the scanout identity up to the scanout() calls still running (at
// most one per producer: game thread and fallback). After shutdown every identity must be exact.
std::string accounting(const Snap &s, bool afterShutdown)
{
    const dmcpgs::Counters &c = s.c;
    const uint64_t req = c.requested + c.requestedFallback, sub = c.scanouts + c.fallbackScanouts;
    const uint64_t outcomes = sub + c.scanoutNoImage + c.duplicate + c.fallbackNoSlot + c.fallbackYielded +
                              c.rejectedStopped + c.rejectedLost;
    const uint64_t published = c.framesReady + c.framesLost + c.framesAbandoned;
    const char *scanSt = req == outcomes ? "OK"
                         : (!afterShutdown && req > outcomes && req - outcomes <= 2) ? "inProgress"
                                                                                       : "MISMATCH";
    const bool frameOk = afterShutdown ? published == sub : (published <= sub && sub - published <= c.inFlight);
    const bool mailOk = c.framesReady == c.consumedValid + c.consumedLate + c.framesSuperseded + c.mailPending;
    const uint64_t accepted = sub + c.scanoutNoImage;
    const bool tickOk = accepted == 0 || (c.tickLast - c.tickFirst + 1 == accepted + c.ticksMerged);
    const char *notExact = (afterShutdown || c.exact) ? "MISMATCH" : "notExact"; // GS mutex busy: no consistent cut
    char b[1024];
    std::snprintf(b, sizeof(b),
                  "acct{scan{req=%llu reqFb=%llu sub=%llu subFb=%llu noImage=%llu dup=%llu fbNoSlot=%llu fbYield=%llu "
                  "stopped=%llu lost=%llu %s} frames{sub=%llu ready=%llu lost=%llu abandoned=%llu inRing=%llu %s} "
                  "mail{ready=%llu valid=%llu late=%llu superseded=%llu pending=%llu %s} "
                  "ticks{first=%llu last=%llu accepted=%llu merged=%llu %s} cut=%s}",
                  (unsigned long long)c.requested, (unsigned long long)c.requestedFallback,
                  (unsigned long long)c.scanouts, (unsigned long long)c.fallbackScanouts,
                  (unsigned long long)c.scanoutNoImage, (unsigned long long)c.duplicate,
                  (unsigned long long)c.fallbackNoSlot, (unsigned long long)c.fallbackYielded,
                  (unsigned long long)c.rejectedStopped, (unsigned long long)c.rejectedLost, scanSt,
                  (unsigned long long)sub, (unsigned long long)c.framesReady, (unsigned long long)c.framesLost,
                  (unsigned long long)c.framesAbandoned, (unsigned long long)c.inFlight, frameOk ? "OK" : notExact,
                  (unsigned long long)c.framesReady, (unsigned long long)c.consumedValid,
                  (unsigned long long)c.consumedLate, (unsigned long long)c.framesSuperseded,
                  (unsigned long long)c.mailPending, mailOk ? "OK" : notExact, (unsigned long long)c.tickFirst,
                  (unsigned long long)c.tickLast, (unsigned long long)accepted, (unsigned long long)c.ticksMerged,
                  tickOk ? "OK" : notExact, c.exact ? "exact" : "approx");
    return b;
}

void logStats(const Snap &a, const Snap &b, bool final)
{
    State &S = st();
    const double sec = (b.t - a.t) / 1e6;
    const uint64_t sub = (b.c.scanouts - a.c.scanouts) + (b.c.fallbackScanouts - a.c.fallbackScanouts);
    const uint64_t noImg = b.c.scanoutNoImage - a.c.scanoutNoImage;
    const uint64_t sc = sub + noImg; // scanouts recorded (with or without image), as in PERF_013
    const double per = sc ? double(sc) : 1.0;
    const uint64_t fr = b.c.framesReady - a.c.framesReady, pn = b.presentsNew - a.presentsNew,
                   pl = b.presentsLate - a.presentsLate;
    std::string gpu;
    const double gpuMs = dmcpgs::gpuTimestampsMs(&gpu);
    auto ms = [&](uint64_t x, uint64_t y) { return (y - x) / 1e6 / per; };
    std::fprintf(stderr,
                 "[PGS] %s window=%.2fs ticks=%llu scanouts=%llu (%.2f/s) fallback=%llu noImage=%llu framesReady=%llu "
                 "superseded=%llu presentCalls=%llu presentsNew=%llu late=%llu repeat=%llu empty=%llu ticksMerged=%llu "
                 "packets=[%llu,%llu,%llu,%llu] MB=[%.2f,%.2f,%.2f,%.2f] perScanoutMs{gif=%.3f gifLock=%.3f "
                 "scanLock=%.3f record=%.3f flush=%.3f vsync=%.3f copyRec=%.3f submitQ=%.3f nextFrame=%.3f "
                 "backpressure=%.3f fenceWait=%.3f copyOut=%.3f} "
                 "latencyMs{ready=%.2f visible=%.2f} presentWait{n=%llu timeouts=%llu noValid=%llu msPerWait=%.2f} "
                 "ring{inFlight=%llu highWater=%llu bpWaits=%llu fenceTimeouts=%llu} "
                 "pathNotFound=%llu oddSize=%llu signal=%llu finish=%llu label=%llu pseudo=%llu fe{submit=%llu "
                 "transfer=%llu uploadB=%llu l2h=%llu l2hConsume=%llu clear=%llu readVram=%llu writeVram=%llu} "
                 "ckptGate=%llu vramSnap=%llu imports=%llu unreliable=%d deviceLost=%d fieldMismatch=%llu "
                 "fallbackPath{enabled=%d noSnapshot=%llu snapReadFail=%llu noSlotRetries=%llu testGapDropped=%llu} "
                 "%s gpuTimestampsTotalMs=%.1f %s\n",
                 final ? "FINAL" : "stats", sec, (unsigned long long)(b.tick - a.tick), (unsigned long long)sc,
                 sc / (sec > 0 ? sec : 1), (unsigned long long)(b.c.fallbackScanouts - a.c.fallbackScanouts),
                 (unsigned long long)noImg, (unsigned long long)fr,
                 (unsigned long long)(b.c.framesSuperseded - a.c.framesSuperseded),
                 (unsigned long long)(b.presentCalls - a.presentCalls), (unsigned long long)pn, (unsigned long long)pl,
                 (unsigned long long)(b.presentsRepeat - a.presentsRepeat),
                 (unsigned long long)(b.presentsEmpty - a.presentsEmpty),
                 (unsigned long long)(b.c.ticksMerged - a.c.ticksMerged),
                 (unsigned long long)(b.packets[0] - a.packets[0]), (unsigned long long)(b.packets[1] - a.packets[1]),
                 (unsigned long long)(b.packets[2] - a.packets[2]), (unsigned long long)(b.packets[3] - a.packets[3]),
                 (b.bytes[0] - a.bytes[0]) / 1e6, (b.bytes[1] - a.bytes[1]) / 1e6, (b.bytes[2] - a.bytes[2]) / 1e6,
                 (b.bytes[3] - a.bytes[3]) / 1e6, ms(a.c.gifNs, b.c.gifNs), ms(a.c.gifLockNs, b.c.gifLockNs),
                 ms(a.c.scanoutLockNs, b.c.scanoutLockNs), ms(a.c.scanoutRecordNs, b.c.scanoutRecordNs),
                 ms(a.c.flushNs, b.c.flushNs), ms(a.c.vsyncNs, b.c.vsyncNs), ms(a.c.copyRecNs, b.c.copyRecNs),
                 ms(a.c.submitNs, b.c.submitNs), ms(a.c.nextFrameNs, b.c.nextFrameNs),
                 ms(a.c.backpressureNs, b.c.backpressureNs), ms(a.c.fenceWaitNs, b.c.fenceWaitNs),
                 ms(a.c.copyOutNs, b.c.copyOutNs), fr ? (b.c.latencyNs - a.c.latencyNs) / 1e6 / fr : 0.0,
                 (pn + pl) ? (b.latUs - a.latUs) / 1e3 / double(pn + pl) : 0.0, (unsigned long long)(b.pw - a.pw),
                 (unsigned long long)(b.pwt - a.pwt), (unsigned long long)(b.pwnv - a.pwnv),
                 (b.pw - a.pw) ? (b.pwUs - a.pwUs) / 1e3 / double(b.pw - a.pw) : 0.0,
                 (unsigned long long)b.c.inFlight, (unsigned long long)b.c.ringHighWater,
                 (unsigned long long)b.c.backpressureWaits, (unsigned long long)b.c.fenceTimeouts,
                 (unsigned long long)S.n.pathNotFound.load(), (unsigned long long)S.n.oddSize.load(),
                 (unsigned long long)S.n.signals.load(), (unsigned long long)S.n.finishes.load(),
                 (unsigned long long)S.n.labels.load(), (unsigned long long)S.n.pseudoWrites.load(),
                 (unsigned long long)S.n.feSubmits.load(), (unsigned long long)S.n.feTransfers.load(),
                 (unsigned long long)S.n.feUploadBytes.load(), (unsigned long long)S.n.feL2H.load(),
                 (unsigned long long)S.n.feL2HConsume.load(), (unsigned long long)S.n.feClears.load(),
                 (unsigned long long)S.n.feReadVram.load(), (unsigned long long)S.n.feWriteVram.load(),
                 (unsigned long long)S.n.checkpointGate.load(), (unsigned long long)S.n.vramSnapshots.load(),
                 (unsigned long long)S.n.imports.load(), S.streamUnreliable.load() ? 1 : 0,
                 dmcpgs::deviceLost() ? 1 : 0, (unsigned long long)S.n.fieldMismatch.load(),
                 S.fallbackEnabled ? 1 : 0, (unsigned long long)S.n.fallbackNoSnapshot.load(),
                 (unsigned long long)S.n.snapReadFail.load(), (unsigned long long)S.n.fallbackNoSlotRetries.load(),
                 (unsigned long long)S.n.testGapDropped.load(), accounting(b, false).c_str(), gpuMs, gpu.c_str());
}

// Watchdog: owned thread, 1 s period, stopped and joined in shutdownAll(). Reads only atomics, GSRegisters::vsyncTick
// (PS2Memory outlives the backend) and Win32 window state.
void watchdogMain()
{
    State &S = st();
    Snap base = snap(), win = base, prev = base;
    int quietPresent = 0, quietScan = 0, displayReports = 0;
    bool pausedReported = false;
    std::unique_lock<std::mutex> lk(S.wdMutex);
    for (int q = 1, sec = 0;; ++q)
    {
        if (S.wdCv.wait_for(lk, std::chrono::milliseconds(250), [&] { return S.wdStop; }))
            break;
        // The window loop asked the runtime to stop (window closed): main() ends with std::_Exit right after run(),
        // without destructors, so the GPU GS is shut down from here (best effort, before the process exits).
        if (S.rt->isStopRequested())
        {
            std::fprintf(stderr, "[PGS] runtime stop requested: shutting down the GPU GS\n");
            break;
        }
#ifdef DMC_PGS_TEST_HOOKS
        // Test injection (PERF_013 B4; test builds only since PERF_013R): DMC_PGS_TEST_SHUTDOWN_AT_TICK=N runs the same
        // ordered shutdown as a window close once the VSync tick reaches N, while the game keeps running and feeding
        // GIF packets, so the shutdown path is exercised deterministically (a real close races with main()'s _Exit).
        if (S.test.shutdownAtTick && S.regs->vsyncTick.load(std::memory_order_acquire) >= S.test.shutdownAtTick)
        {
            std::fprintf(stderr, "[PGS] TEST: forced shutdown at tick %llu (game still running)\n",
                         (unsigned long long)S.regs->vsyncTick.load(std::memory_order_acquire));
            break;
        }
#endif
        if (q % 4)
            continue;
        ++sec;
        const Snap cur = snap();
        const bool ticksAdvance = cur.tick > prev.tick;
        // ticks the core consumed (with or without image): a display that is off is not a stall
        const uint64_t sc = cur.c.scanouts + cur.c.fallbackScanouts + cur.c.scanoutNoImage,
                       psc = prev.c.scanouts + prev.c.fallbackScanouts + prev.c.scanoutNoImage;
        // GPU pipeline: scanouts must follow the ticks, whatever the window does.
        quietScan = (ticksAdvance && sc == psc && S.imported.load()) ? quietScan + 1 : 0;
        if (quietScan == 3)
        {
            const dmcpgs::Stages g = dmcpgs::stages();
            std::fprintf(stderr, "[PGS:watchdog] SCANOUT STALL: no scanout for 3 s while ticks advance (tick %llu, "
                                 "producer stage %d for %.0f ms, worker stage %d for %.0f ms, inFlight %llu, "
                                 "deviceLost %d)\n", (unsigned long long)cur.tick, g.producer, g.producerMs, g.worker,
                         g.workerMs, (unsigned long long)cur.c.inFlight, g.deviceLost ? 1 : 0);
        }
        // Display: the window loop calls Present; a minimised window stops it (raylib), anything else is a stall.
        quietPresent = (ticksAdvance && cur.presentCalls == prev.presentCalls) ? quietPresent + 1 : 0;
        if (quietPresent >= 3 && (quietPresent % 3) == 0)
        {
            const std::string ws = dmcdiag::windowState();
            const bool minimised = ws.find("iconic=1") != std::string::npos;
            if (minimised)
            {
                if (!pausedReported)
                    std::fprintf(stderr, "[PGS:watchdog] display paused: window minimised (raylib waits for window "
                                         "events); GPU scanouts continue (tick %llu, scanouts %llu) window=%s\n",
                                 (unsigned long long)cur.tick, (unsigned long long)sc, ws.c_str());
                pausedReported = true;
            }
            else if (displayReports < 20)
            {
                ++displayReports;
                std::fprintf(stderr, "[PGS:watchdog] DISPLAY STALL: no Present call for %d s while ticks advance and "
                                     "the window is not minimised (tick %llu) window=%s\n[PGS:diag] renderStack %s\n",
                             quietPresent, (unsigned long long)cur.tick, ws.c_str(),
                             dmcdiag::renderThreadStack().c_str());
            }
        }
        else if (quietPresent == 0 && pausedReported)
        {
            std::fprintf(stderr, "[PGS:watchdog] display resumed (tick %llu)\n", (unsigned long long)cur.tick);
            pausedReported = false;
        }
        const dmcpgs::Stages g = dmcpgs::stages();
        if (g.worker == 3 && g.workerMs > 2000.0)
            std::fprintf(stderr, "[PGS:watchdog] worker waiting for a fence for %.0f ms\n", g.workerMs);
        if (sec % 2 == 0)
        {
            logStats(win, cur, false);
            win = cur;
        }
        prev = cur;
    }
    logStats(base, snap(), true);
    lk.unlock();
    dmcpgs::shutdown(); // idempotent; also called by shutdownAll()
    std::fprintf(stderr, "[PGS] shut down (worker joined, device %s)\n",
                 dmcpgs::deviceLost() ? "lost: not waited for" : "idle and destroyed");
    // After the worker joined, every submitted frame is published, lost or abandoned: the identities must be exact.
    const Snap end = snap();
    std::fprintf(stderr, "[PGS] ACCOUNTING after shutdown %s present{calls=%llu new=%llu late=%llu repeat=%llu "
                         "empty=%llu waits=%llu timeouts=%llu timeoutsNoValid=%llu}\n",
                 accounting(end, true).c_str(), (unsigned long long)end.presentCalls,
                 (unsigned long long)end.presentsNew, (unsigned long long)end.presentsLate,
                 (unsigned long long)end.presentsRepeat, (unsigned long long)end.presentsEmpty,
                 (unsigned long long)end.pw, (unsigned long long)end.pwt, (unsigned long long)end.pwnv);
}

void shutdownAll()
{
    State &S = st();
    std::lock_guard<std::mutex> g(S.shutdownMutex);
    if (S.shutDown.exchange(true))
        return;
    {
        std::lock_guard<std::mutex> lk(S.wdMutex);
        S.wdStop = true;
    }
    S.wdCv.notify_all();
    if (S.watchdog.joinable())
        S.watchdog.join(); // prints the FINAL line and shuts the core down
    dmcpgs::shutdown();    // idempotent (no watchdog: install failed half-way)
}

std::atomic<int> g_errVram{0}, g_errL2H{0}, g_errClear{0}, g_errDraw{0}, g_errCkpt{0};

class PgsPresentBackend final : public GSRasterBackend
{
public:
    void Initialize(uint8_t *, uint32_t) override {}
    void Reset() override { std::fprintf(stderr, "[PGS] backend Reset() (no-op)\n"); }
    void Submit(const GSPrimitiveBatch &) override // a draw reconstructed by the software frontend (stub path)
    {
        ++st().n.feSubmits;
        errorOnce(g_errDraw, 3, "[PGS] ERROR: the software frontend produced a draw (stub/native path); it is NOT "
                                "rendered by the GPU GS\n");
    }
    void BeginTransfer(const GSTransferCommand &c) override
    {
        ++st().n.feTransfers;
        st().pendingTransfer = c;
        st().havePendingTransfer = true;
        if (c.direction == 1)
        {
            ++st().n.feL2H;
            errorOnce(g_errL2H, 3, "[PGS] ERROR: local->host transfer requested through the software frontend; not "
                                   "supported by the GPU GS (the guest receives no data)\n");
        }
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
        S.n.feUploadBytes += size;
    }
    void Flush() override {}
    void TextureFlush() override {}
    void Sync(GSSyncReason) override {}
    PresentationFrame Present(const GSPresentationRequest &request) override // render thread; never touches the GPU
    {
        State &S = st();
        ++S.n.presentCalls;
        dmcdiag::setRenderThread();
        dmcpgs::Frame f;
        // Wait (bounded by DMC_PGS_PRESENT_WAIT_MS, default 40 ms, render thread only, woken by a new frame or by the
        // shutdown) for the scanout of the tick the window asks for: it is produced by the game thread at the first GIF
        // packet of that tick plus the GPU time. PERF_013R: the wait happens whenever the mailbox has no frame of that
        // tick (B4's comment "never waits while nothing is pending" was not what the code did); it stays bounded.
        // Outcome per call (counted): new valid frame / new but late frame (older tick than asked, still the newest one,
        // shown) / repeat (nothing newer) / empty (nothing ever); a timeout without a valid frame is counted as well.
        static const uint32_t waitMs = std::getenv("DMC_PGS_PRESENT_WAIT_MS") ? uint32_t(std::strtoul(std::getenv("DMC_PGS_PRESENT_WAIT_MS"), nullptr, 0)) : 40u;
        const uint64_t tw = dmcpgs::nowUs();
        const dmcpgs::FrameQuery q = dmcpgs::latestFrame(m_lastSeq, f, request.vsyncTick, waitMs);
        if (q.waited)
        {
            ++S.n.presentWaits;
            S.n.presentWaitUs += dmcpgs::nowUs() - tw;
            if (q.timedOut)
                ++S.n.presentWaitTimeouts;
        }
        if (q.timedOut && q.status != dmcpgs::FrameStatus::NewValid)
            ++S.n.presentTimeoutsNoValid;
        if (q.status != dmcpgs::FrameStatus::Repeat)
        {
            m_lastSeq = f.seq;
            S.n.visibleLatencyUs += dmcpgs::nowUs() - f.tSubmitUs;
            ++(q.status == dmcpgs::FrameStatus::NewValid ? S.n.presentsNew : S.n.presentsLate);
            m_frame.width = f.width;
            m_frame.height = f.height;
            m_frame.pixels = std::move(f.pixels);
            m_have = true;
            dump(f.tick);
        }
        else if (m_have)
            ++S.n.presentsRepeat;
        else
            ++S.n.presentsEmpty;
        PresentationFrame out;
        if (m_have)
        {
            out.width = m_frame.width;
            out.height = m_frame.height;
            out.pixels = m_frame.pixels; // the GS keeps its own copy; ours stays for repeats
        }
        return out;
    }
    bool ClearFramebuffer(const GSContext &, uint32_t) override
    {
        ++st().n.feClears;
        errorOnce(g_errClear, 3, "[PGS] ERROR: HLE framebuffer clear through the software frontend; not applied by "
                                 "the GPU GS\n");
        return false;
    }
    uint32_t ConsumeLocalToHostBytes(uint8_t *, uint32_t) override
    {
        ++st().n.feL2HConsume;
        errorOnce(g_errL2H, 3, "[PGS] ERROR: local->host data requested; not supported by the GPU GS (0 bytes)\n");
        return 0u;
    }
    uint32_t ReadVram(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) const override
    {
        ++st().n.feReadVram;
        errorOnce(g_errVram, 3, "[PGS] ERROR: CPU VRAM read through the software frontend; not supported by the GPU "
                                "GS (returns 0, NOT the VRAM content)\n");
        return 0u;
    }
    void WriteVram(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) override
    {
        ++st().n.feWriteVram;
        errorOnce(g_errVram, 3, "[PGS] ERROR: CPU VRAM write through the software frontend; not applied by the GPU "
                                "GS\n");
    }
    void SnapshotVram(std::vector<uint8_t> &out) const override
    {
        ++st().n.vramSnapshots;
        dmcpgs::readVram(out); // the GPU VRAM (waits for the GPU)
    }
    GSTransferSnapshot GetTransferSnapshot() const override
    {
        GSTransferSnapshot t{};
        if (t_inImport)
            return t; // our own import (getDebugSnapshot)
        // Checkpoint gate: report a pending local->host transfer so GS::checkpointIdle() refuses a SAVE while the
        // GPU GS is active (the guest VRAM lives in GPU memory and the frontend registers are stale).
        ++st().n.checkpointGate;
        errorOnce(g_errCkpt, 3, "[PGS] checkpoint: GS reported NOT idle on purpose: checkpoint SAVE is disabled while "
                                "the GPU GS is active (VRAM in GPU memory); a refusal 'GS local->host buffer not fully "
                                "consumed' comes from this\n");
        t.localToHostPendingBytes = 1u;
        return t;
    }
    ~PgsPresentBackend() override { shutdownAll(); }

private:
    void dump(uint64_t frameTick)
    {
        // DMC_PGS_DUMP_DIR=<dir>: write the presented frame (the exact pixels handed to the window) every
        // DMC_PGS_DUMP_EVERY new frames (default 25), at most DMC_PGS_DUMP_MAX files (default 20). Raw RGBA with the
        // PERF_010 16-byte header ('RGBA', w, h, VkFormat 37). File name: the scanned-out tick.
        static const char *dumpDir = std::getenv("DMC_PGS_DUMP_DIR");
        static const uint64_t every = std::getenv("DMC_PGS_DUMP_EVERY") ? std::strtoull(std::getenv("DMC_PGS_DUMP_EVERY"), nullptr, 0) : 25u;
        static const uint64_t maxN = std::getenv("DMC_PGS_DUMP_MAX") ? std::strtoull(std::getenv("DMC_PGS_DUMP_MAX"), nullptr, 0) : 20u;
        if (!dumpDir || m_dumped >= maxN || !every || (m_seen++ % every) != 0)
            return;
        char name[512];
        std::snprintf(name, sizeof(name), "%s/present_t%llu.rgba", dumpDir, (unsigned long long)frameTick);
        if (FILE *fp = std::fopen(name, "wb"))
        {
            const uint32_t hdr[4] = {0x41424752u, m_frame.width, m_frame.height, 37u};
            std::fwrite(hdr, sizeof(hdr), 1, fp);
            for (uint32_t y = 0; y < m_frame.height; ++y) // rows of the declared width (buffer stride is 640)
                std::fwrite(m_frame.pixels.data() + size_t(y) * 640u * 4u, 1, size_t(m_frame.width) * 4u, fp);
            std::fclose(fp);
            ++m_dumped;
        }
    }
    uint64_t m_lastSeq = 0, m_dumped = 0, m_seen = 0;
    bool m_have = false;
    struct
    {
        uint32_t width = 0, height = 0;
        std::vector<uint8_t> pixels;
    } m_frame;
};

// Destroyed before dmcpgs' Core and before State (function-local statics are destroyed in reverse order of
// construction): covers an exit without destruction of the runtime.
struct ShutdownGuard
{
    ~ShutdownGuard() { shutdownAll(); }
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
    dmcpgs::Options o;
    if (const char *d = std::getenv("DMC_PGS_DEVICE"))
        o.deviceIndex = std::atoi(d);
    o.gpuTimestamps = std::getenv("DMC_PGS_TIMESTAMPS") && std::string(std::getenv("DMC_PGS_TIMESTAMPS")) == "1";
    if (const char *r = std::getenv("DMC_PGS_RING"))
        o.ringSlots = uint32_t(std::strtoul(r, nullptr, 0));
    State &S = st();
    std::string test;
#ifdef DMC_PGS_TEST_HOOKS
    // Test injections (PERF_013/013R), compiled only with -DDMC_PGS_TEST_HOOKS=ON.
    auto envU64 = [](const char *n) { const char *v = std::getenv(n); return v ? std::strtoull(v, nullptr, 0) : 0ull; };
    o.testFenceDelayMs = uint32_t(envU64("DMC_PGS_TEST_FENCE_DELAY_MS"));
    S.test.shutdownAtTick = envU64("DMC_PGS_TEST_SHUTDOWN_AT_TICK");
    S.test.fallbackOnly = envU64("DMC_PGS_TEST_FALLBACK_ONLY") != 0;
    if (const char *g = std::getenv("DMC_PGS_TEST_GIF_GAP")) // X:N
    {
        char *e = nullptr;
        S.test.gapFrom = std::strtoull(g, &e, 0);
        S.test.gapLen = (e && *e == ':') ? std::strtoull(e + 1, nullptr, 0) : 0ull;
    }
    // DMC_PGS_TEST_FALLBACK_RACE=1: no quiet period for the fallback while the game thread keeps scanning out too, so
    // both producers race for every tick (veto / Duplicate / NoSlot paths).
    const bool fallbackRace = envU64("DMC_PGS_TEST_FALLBACK_RACE") != 0;
    if (S.test.fallbackOnly || fallbackRace)
        S.fallbackQuietUs = 0; // no quiet period
    g_digest.on = envU64("DMC_PGS_TEST_GIF_DIGEST") != 0; // PERF_014A
    char tb[256];
    std::snprintf(tb, sizeof(tb),
                  " TEST HOOKS BUILD{fenceDelayMs=%u shutdownAtTick=%llu fallbackOnly=%d fallbackRace=%d "
                  "gifGap=%llu:%llu "
                  "gifDigest=%d}",
                  o.testFenceDelayMs, (unsigned long long)S.test.shutdownAtTick, S.test.fallbackOnly ? 1 : 0,
                  fallbackRace ? 1 : 0, (unsigned long long)S.test.gapFrom, (unsigned long long)S.test.gapLen,
                  g_digest.on ? 1 : 0);
    test = tb;
#else
    // A normal build has no test injection: say so instead of silently ignoring a test variable.
    for (const char *n : {"DMC_PGS_TEST_FENCE_DELAY_MS", "DMC_PGS_TEST_SHUTDOWN_AT_TICK", "DMC_PGS_TEST_FALLBACK_ONLY",
                          "DMC_PGS_TEST_FALLBACK_RACE", "DMC_PGS_TEST_GIF_GAP", "DMC_PGS_TEST_GIF_DIGEST"})
        if (std::getenv(n))
            std::fprintf(stderr, "[PGS] WARNING: %s is set but this build has no test hooks (DMC_PGS_TEST_HOOKS=OFF): "
                                 "ignored\n", n);
#endif
    {
        const char *fb = std::getenv("DMC_PGS_FALLBACK");
        S.fallbackEnabled = !(fb && std::string(fb) == "0");
    }
    dmcpgs::SignalCallbacks cb;
    cb.onSignal = &sigSignal;
    cb.onFinish = &sigFinish;
    cb.onLabel = &sigLabel;
    std::string gpu, err;
    S.rt = &runtime;
    S.regs = &runtime.memory().gs();
    if (!dmcpgs::init(o, cb, gpu, err))
    {
        std::fprintf(stderr, "[PGS] initialisation failed (%s): GPU GS not installed, software GS unchanged\n", err.c_str());
        return false;
    }
    static ShutdownGuard guard; // constructed after dmcpgs' Core: destroyed before it
    (void)guard;
    if (S.fallbackEnabled)
        dmcpgs::setFallback(&fallbackScanout, 20u, &fallbackVeto);
    else
        std::fprintf(stderr, "[PGS] DMC_PGS_FALLBACK=0: no scanout for ticks without GIF traffic (the window repeats "
                             "the last frame; those ticks are counted as merged)\n");
    S.arbiter.setProcessPacketFn([](const uint8_t *data, uint32_t size) { onArbiterPacket(data, size); });
    runtime.memory().setGifArbiter(&S.arbiter);
    runtime.gs().setRasterBackend(std::make_unique<PgsPresentBackend>());
    S.watchdog = std::thread(watchdogMain);
    // raylib stops its window loop while the window is minimised (PollInputEvents: glfwWaitEvents until restored) and
    // then also ignores WM_CLOSE until the window is restored (PERF_013 T3c). With the GPU GS the loop keeps running
    // (FLAG_WINDOW_ALWAYS_RUN); DMC_PGS_WINDOW_ALWAYS_RUN=0 keeps raylib's default. Main thread, after InitWindow.
    const char *ar = std::getenv("DMC_PGS_WINDOW_ALWAYS_RUN");
    const bool alwaysRun = !(ar && std::string(ar) == "0");
    if (alwaysRun)
    {
        if (IsWindowReady())
            SetWindowState(FLAG_WINDOW_ALWAYS_RUN);
        else
            SetConfigFlags(FLAG_WINDOW_ALWAYS_RUN);
    }
    const std::string devDesc = o.deviceIndex < 0 ? std::string("Granite default, discrete preferred")
                                                  : "device index " + std::to_string(o.deviceIndex) + ", verified";
    std::fprintf(stderr, "[PGS] GPU GS installed: paraLLEl-GS on '%s' (%s), GPU timestamps %d, scanout ring %u slots%s; "
                         "software frontend receives no GIF packet in this mode; checkpoint SAVE disabled; window always-run %d; "
                         "fallback %d (registers from the game-thread snapshot)\n",
                 gpu.c_str(), devDesc.c_str(), o.gpuTimestamps ? 1 : 0,
                 o.ringSlots < 1 ? 1u : (o.ringSlots > 8 ? 8u : o.ringSlots), test.c_str(), alwaysRun ? 1 : 0,
                 S.fallbackEnabled ? 1 : 0);
    return true;
}
