// PERF_012 (experimental, opt-in): thin, raylib-free wrapper around paraLLEl-GS (Arntzen-Software/parallel-gs,
// LGPL-3.0+) for the DMC-Recomp GPU GS prototype. Only plain C++ types cross this header, so the runtime side
// (dmc_gs_pgs.cpp, which sees raylib through the runtime headers) never includes Vulkan/Granite/windows.h.
// All entry points serialise on one internal mutex (GSInterface has a single-threaded entry).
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

struct PresentTimes
{
    double lockWaitMs = 0, flushMs = 0, vsyncMs = 0, readbackMs = 0;
};

struct SignalCallbacks
{
    void *user = nullptr;
    void (*onSignal)(void *user, uint64_t payload) = nullptr;
    void (*onFinish)(void *user, uint64_t payload) = nullptr;
    void (*onLabel)(void *user, uint64_t payload) = nullptr;
};

// deviceIndex < 0: Granite's default choice (prefers a discrete GPU); the chosen device is reported in gpuName.
bool init(int deviceIndex, bool gpuTimestamps, const SignalCallbacks &signals, std::string &gpuName, std::string &error);
bool ready();
// One raw GIF transfer on paraLLEl-GS path index (0..3). size must be a multiple of 16. Returns the time spent inside
// GSInterface::gif_transfer (ms) and the time spent waiting for the lock (ms).
void gifTransfer(uint32_t pathIndex, const void *data, size_t size, double &workMs, double &lockWaitMs);
// Uploads 4 MiB of guest VRAM and seeds registers/GIF paths (paths idle); used once after a checkpoint load.
void importState(const uint8_t *vram4MiB, const RawGsState &state);
// flush + vsync + synchronous readback of the scanout image as RGBA8 (alpha forced to 255).
bool present(const PrivRegs &priv, uint32_t field, std::vector<uint8_t> &rgba, uint32_t &width, uint32_t &height,
             PresentTimes &times);
// Copies the GPU VRAM (waits for the GPU). Used for SnapshotVram and the save/restore test.
void readVram(std::vector<uint8_t> &out);
// GPU time per stage accumulated since init (ms), only when gpuTimestamps was enabled; returns the sum.
double gpuTimestampsMs(std::string *breakdown);
// Diagnostics: current stage of present() (0 idle, 1 lock, 2 flush, 3 vsync, 4 readback record/submit, 5 fence wait,
// 6 copy-out) and ms since it began; and whether a gifTransfer currently holds the lock (with ms since it began).
int presentStage(double &sinceMs);
int gifInFlight(double &sinceMs);
} // namespace dmcpgs
