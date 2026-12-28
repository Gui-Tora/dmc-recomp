// PERF_012/013 (experimental, opt-in): thin, raylib-free wrapper around paraLLEl-GS (Arntzen-Software/parallel-gs,
// LGPL-3.0+) for the DMC-Recomp GPU GS prototype. Only plain C++ types cross this header, so the runtime side
// (dmc_gs_pgs.cpp, which sees raylib through the runtime headers) never includes Vulkan/Granite/windows.h.
//
// PERF_013 concurrency model (see analysis/local/PERF_013_GPU_STABILIZATION.md):
//  * GSInterface / Granite command recording: serialised by one mutex (the "GS mutex"). It is held only for CPU work:
//    gif_transfer, flush, vsync recording, copy recording, submit, handle release. Never across a GPU wait.
//  * Scanout ring: N slots (default 3). The producer (game thread, in GIF stream order, or the worker's fallback for
//    ticks without GIF traffic) records scanout + copy into a free slot and submits it with a fence. If no slot is free
//    it waits (without the GS mutex) for the worker: bounded queue, backpressure measured, no field dropped.
//  * Worker thread: takes slots in submission order, waits the fence (bounded waits, no GS mutex), copies the pixels
//    to a CPU frame, releases the GPU handles (GS mutex, microseconds) and publishes the frame in a single-entry
//    mailbox. A newer frame replaces an undisplayed one; that is counted (superseded), never silent.
//  * Display (render thread): latestFrame() never touches the GPU and never blocks on it.
//  * Lifetime (PERF_013R): Core::ok is atomic. It is written only with the GS mutex held (init, destroy); every use of
//    the GS interface, the device or a slot's GPU handles re-reads it under the GS mutex. Lock-free reads (ready(),
//    the scanout fast path, the mailbox wait) are advisory and never lead to a resource access by themselves.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dmcpgs
{
// Raw 64-bit GS register values used to seed paraLLEl-GS' register state (e.g. after a checkpoint load).
struct RawGsState
{
    uint64_t prim = 0, prmodecont = 1, texclut = 0, scanmsk = 0, texa = 0, fogcol = 0, dimx = 0, dthe = 0, colclamp = 0,
             pabe = 0, bitbltbuf = 0, trxpos = 0, trxreg = 0, trxdir = 3, rgbaq = 0x3F80000080808080ull, st = 0, uv = 0,
             fog = 0;
    // per context: xyoffset, tex0, tex1, clamp, miptbp1, miptbp2, scissor, alpha, test, fba, frame, zbuf
    uint64_t ctx[2][12] = {};
    float internalQ = 1.0f;
};

// Privileged registers in PCSX2 order (PMODE..BGCOLOR) plus CSR/IMR/BUSDIR/SIGLBLID.
struct PrivRegs
{
    uint64_t lo[15] = {};
    uint64_t csr = 0, imr = 0, busdir = 0, siglblid = 0;
};

struct SignalCallbacks
{
    void *user = nullptr;
    void (*onSignal)(void *user, uint64_t payload) = nullptr;
    void (*onFinish)(void *user, uint64_t payload) = nullptr;
    void (*onLabel)(void *user, uint64_t payload) = nullptr;
};

struct Options
{
    int deviceIndex = -1;       // < 0: Granite's default choice (prefers a discrete GPU)
    bool gpuTimestamps = false;
    uint32_t ringSlots = 3;     // 1..8
    uint32_t testFenceDelayMs = 0; // test injection: the worker sleeps this long before waiting each fence
};

// A frame read back from the GPU, already re-strided to the software backend layout (640-pixel stride, 512 rows).
struct Frame
{
    std::vector<uint8_t> pixels; // 640 * 512 * 4, alpha forced to 255
    uint32_t width = 0, height = 0;
    uint64_t seq = 0;            // 1, 2, ... in submission order
    uint64_t tick = 0;           // VSync tick scanned out
    uint32_t field = 0;          // CSR.FIELD used for the scanout
    uint64_t tSubmitUs = 0, tReadyUs = 0; // steady clock (us): submit, pixels available
};

// Monotonic counters (totals since init). Times in nanoseconds.
// Scanout accounting (PERF_013R), every scanout() call ends in exactly one bucket:
//   requested + requestedFallback == scanouts + fallbackScanouts (an image was recorded and submitted)
//                                    + scanoutNoImage (tick consumed, paraLLEl-GS produced no image: display off)
//                                    + duplicate (tick already scanned out by the other producer, or older)
//                                    + fallbackNoSlot (fallback found no free slot; the tick is NOT consumed: retried)
//                                    + fallbackYielded (the game thread already started this tick: it scans it out)
//                                    + rejectedStopped + rejectedLost
// Frames: scanouts + fallbackScanouts == framesReady + framesLost (fence of a lost device) + framesAbandoned
//         (submitted after the worker exited at shutdown); exact once shutdown() returned.
// Mailbox (read in one critical section): framesReady == consumedValid + consumedLate + framesSuperseded + mailPending.
// Ticks: tickLast - tickFirst + 1 == (scanouts + fallbackScanouts + scanoutNoImage) + ticksMerged.
struct Counters
{
    uint64_t requested = 0, requestedFallback = 0, scanouts = 0, fallbackScanouts = 0, scanoutNoImage = 0, duplicate = 0,
             fallbackNoSlot = 0, fallbackYielded = 0, rejectedStopped = 0, rejectedLost = 0, ticksMerged = 0,
             tickFirst = 0, tickLast = 0;
    uint64_t framesReady = 0, framesSuperseded = 0, framesLost = 0, framesAbandoned = 0, consumedValid = 0,
             consumedLate = 0, mailPending = 0;
    uint64_t backpressureWaits = 0, fenceTimeouts = 0, ringHighWater = 0, inFlight = 0;
    // true: read in one cut with the GS mutex, the ring and the mailbox locked (ticks identity exact, frames identity
    // 0 <= submitted - (ready + lost + abandoned) <= inFlight); false: the GS mutex was busy for 50 ms (not exact)
    bool exact = false;
    uint64_t gifNs = 0, gifLockNs = 0, scanoutLockNs = 0, scanoutRecordNs = 0, flushNs = 0, vsyncNs = 0, copyRecNs = 0,
             submitNs = 0, nextFrameNs = 0, backpressureNs = 0, fenceWaitNs = 0, copyOutNs = 0, latencyNs = 0;
};

// stage of the worker / producer for the watchdog: 0 idle, 1 waiting for a slot, 2 recording (GS mutex), 3 waiting a
// fence, 4 copying out, 5 releasing (GS mutex)
struct Stages
{
    int producer = 0, worker = 0;
    double producerMs = 0, workerMs = 0;
    bool deviceLost = false;
};

// Initialises Vulkan, the device and paraLLEl-GS and starts the worker. On failure nothing stays initialised and the
// reason is in error (an out-of-range deviceIndex is a failure, not a silent fallback to another GPU).
bool init(const Options &options, const SignalCallbacks &signals, std::string &gpuName, std::string &error);
bool ready();
bool deviceLost();
// Stops the worker (draining in-flight slots), waits for the device and destroys everything. Idempotent.
void shutdown();
// One raw GIF transfer on paraLLEl-GS path index (1..3). size must be a multiple of 16.
void gifTransfer(uint32_t pathIndex, const void *data, size_t size);
// Uploads 4 MiB of guest VRAM and seeds registers/GIF paths (paths idle); used once after a checkpoint load.
void importState(const uint8_t *vram4MiB, const RawGsState &state);
// Outcome of one scanout() call (see Counters for the accounting).
enum class ScanResult : uint8_t
{
    Submitted, // image recorded, copy submitted with a fence; the worker will publish it
    NoImage,   // tick consumed, paraLLEl-GS produced no image (display circuits off): counted, not retried
    Duplicate, // the tick (or a later one) was already scanned out: nothing done, not a loss
    NoSlot,    // fallback only: no free ring slot; the tick is NOT consumed (the caller may retry later)
    Yielded,   // fallback only: the veto said the game thread already started this tick; NOT consumed by the fallback
    Stopped,   // shutting down / not initialised
    Lost,      // device lost
};
// Scanout of one VSync tick: flush + vsync + copy into a ring slot + submit. The tick is claimed under the GS mutex
// (strictly increasing), so the game thread and the fallback can never both scan out the same tick. fallback marks a
// scanout made by the worker for a tick without GIF traffic; it never waits for a slot.
ScanResult scanout(const PrivRegs &priv, uint32_t field, uint64_t tick, bool fallback);
// The worker calls fn (without the GS mutex) to decide on a fallback scanout; installed by the runtime side. veto is
// evaluated by scanout() under the GS mutex, right before a fallback claims a tick: true = the game thread already
// started that tick (it will scan it out in stream order with its own registers), so the fallback yields.
// fn == nullptr disables the fallback.
using FallbackFn = void (*)();
using FallbackVeto = bool (*)(uint64_t tick);
void setFallback(FallbackFn fn, uint32_t periodMs, FallbackVeto veto = nullptr);
// What latestFrame() handed out.
enum class FrameStatus : uint8_t
{
    NewValid, // newer than haveSeq and of a tick >= minTick: the field the window asked for (or a later one)
    NewLate,  // newer than haveSeq but of a tick < minTick (wait timed out or not allowed): shown, counted as late
    Repeat,   // nothing newer than haveSeq: out is untouched, the caller repeats its frame
};
struct FrameQuery
{
    FrameStatus status = FrameStatus::Repeat;
    bool waited = false;   // it had to wait on the mailbox
    bool timedOut = false; // the wait ended by timeout without a frame of a tick >= minTick
};
// Copies the newest ready frame if its seq is greater than haveSeq. With waitMs > 0 it first waits (condition
// variable on the mailbox, never on the GPU or the GS mutex, bounded by waitMs, woken by shutdown) for a frame of a
// tick >= minTick, so the window shows the field it asks for instead of repeating the previous one.
FrameQuery latestFrame(uint64_t haveSeq, Frame &out, uint64_t minTick = 0, uint32_t waitMs = 0);
// Copies the GPU VRAM (waits for the GPU).
void readVram(std::vector<uint8_t> &out);
Counters counters();
Stages stages();
// GPU time per stage accumulated since init (ms), only when gpuTimestamps was enabled; returns the sum.
double gpuTimestampsMs(std::string *breakdown);
uint64_t nowUs();
} // namespace dmcpgs
