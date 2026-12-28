#include "game_overrides.h"
#include "ps2_runtime.h"
#include "ps2_stubs.h"
#include "ipu/ps2_ipu.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include "p311_pad_test.inc"
#include "runtime/gs/gs_async_backend.h"
#ifdef DMC_HAVE_PGS
#include "dmc_gs_pgs.h" // PERF_012 experimental GPU GS (DMC_ENABLE_PGS=ON)
#endif

// PERF_004D (experimental, candidate patch 36): asynchronous GS raster backend, opt-in.
//   DMC_GS_ASYNC=1                  install gsasync::GSAsyncBackend before the checkpoint load; unset: the synchronous
//                                   GSCpuBackend stays (default behaviour unchanged)
//   DMC_GS_ASYNC_AFFINITY=physical  producer (game thread) and GS consumer on two different physical cores
//   DMC_GS_ASYNC_FINISH_BARRIER=1   diagnostic: Sync(Finish) waits for the consumer
//   DMC_GS_ASYNC_CAPACITY=<n>       queue slots (default 8192)
//   DMC_GS_ASYNC_UPLOAD_RETAIN=<n>  largest upload buffer a slot keeps for reuse, bytes (PERF_004E; default 65536)
//   DMC_GS_ASYNC_UPLOAD_BUDGET=<n>  upload bytes all slots may hold before buffers are released after use (PERF_004E; default 0)
//   DMC_GS_ASYNC_PENDING_BUDGET=<n> upload payload bytes that may be queued and not yet executed (PERF_004F;
//                                   default 33554432; 18446744073709551615 = no limit, the PERF_004E behaviour)
// Presentation: the presenter's request goes to a mailbox; the game thread enqueues the marker at its next GS call,
// and the presenter shows the newest complete VRAM copy with that request (one presentation of latency).
// Statistics: one "[GS:async]" line on stderr every 2 s.
static void startDmcGsAsync(PS2Runtime &runtime)
{
    const char *on = std::getenv("DMC_GS_ASYNC");
    if (!on || std::string(on) != "1")
        return;
    gsasync::Options o;
    if (const char *cap = std::getenv("DMC_GS_ASYNC_CAPACITY"))
        o.capacity = static_cast<size_t>(std::strtoull(cap, nullptr, 0));
    if (const char *v = std::getenv("DMC_GS_ASYNC_UPLOAD_RETAIN"))
        o.uploadRetainBytes = static_cast<size_t>(std::strtoull(v, nullptr, 0));
    if (const char *v = std::getenv("DMC_GS_ASYNC_UPLOAD_BUDGET"))
        o.uploadRetainBudget = static_cast<size_t>(std::strtoull(v, nullptr, 0));
    if (const char *v = std::getenv("DMC_GS_ASYNC_PENDING_BUDGET"))
        o.pendingUploadBudget = static_cast<size_t>(std::strtoull(v, nullptr, 0));
    const size_t uploadRetain = o.uploadRetainBytes, uploadBudget = o.uploadRetainBudget,
                 pendingBudget = o.pendingUploadBudget;
    const char *aff = std::getenv("DMC_GS_ASYNC_AFFINITY");
    o.affinity = (aff && std::string(aff) == "physical") ? gsasync::Affinity::PhysicalCores : gsasync::Affinity::None;
    const char *fin = std::getenv("DMC_GS_ASYNC_FINISH_BARRIER");
    o.drainOnFinish = fin && std::string(fin) == "1";
    o.statsIntervalSeconds = 2.0;
    o.tick = [&runtime] { return runtime.memory().gs().vsyncTick.load(std::memory_order_acquire); };
    // Default marker (Options::Marker::PresenterRequest): VRAM and display registers of the same instant. Two earlier
    // variants were refuted in PERF_004D: a marker at the first GS call of each tick with the registers of that
    // instant showed transient DISPFB/DISPLAY values (castle, FBP 100/84, 640x512); with the presenter's registers it
    // showed buffers whose letterbox band was not yet drawn (office, 6 of 200 images).
    auto backend = std::make_unique<gsasync::GSAsyncBackend>(std::move(o));
    std::fprintf(stderr, "[GS:async] installed: capacity %zu, slot %zu B, affinity %s (producer mask %llx, consumer mask %llx), finish barrier %d, upload retain %zu budget %zu, pending budget %zu, tsc_hz %.0f\n",
                 backend->capacity(), gsasync::GSAsyncBackend::slotBytes(), aff ? aff : "none",
                 static_cast<unsigned long long>(backend->producerCoreMask()),
                 static_cast<unsigned long long>(backend->consumerCoreMask()), fin && std::string(fin) == "1" ? 1 : 0,
                 uploadRetain, uploadBudget, pendingBudget,
                 [] {
                     const auto t0 = std::chrono::steady_clock::now();
                     const uint64_t c0 = __rdtsc();
                     std::this_thread::sleep_for(std::chrono::milliseconds(100));
                     return double(__rdtsc() - c0) / std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                 }());
    runtime.gs().setRasterBackend(std::move(backend));
}

// Instrumented ret0 stand-ins for the 15 R5900/VU0 functions that are still not
// restored (SLES_503.58). History: they were stubbed when Ghidra's R6 language
// produced bogus 1-3.6MB boundaries (analysis/notes/HUGE_GENERATED_FILES.md); the
// ELF .symtab now gives correct boundaries and their native bodies generate cleanly.
// The old claim of "zero real callers" was RETRACTED: the ELF has 1544 JAL to the
// original 20 entries (analysis/notes/GAMEPLAY_001_RET0_AUDIT.md).
// Restored to their generated native bodies (no longer overridden):
//   _capVu0ecossin     @0x001A03C0 (GAMEPLAY_001L: with vf0 hardwired its body matches the model 600/600; the
//                      stand-in left vf4/vf5 stale and produced NaN character matrices)
//   Get_light_str      @0x0016D8E0 (GAMEPLAY_001L: 600/600 EXACT against an independent model of its MIPS/VU0
//                      code; the stand-in left $f0 stale, ~1e-7, so point lights were scaled to almost nothing)
//   capVu0MulMatrix2   @0x001A0080 (RET0_FIRSTCALL, matches ORIGINAL oracle)
//   capVu0AddVectorXYZ @0x0019FBB0, capVu0SubVectorXYZ @0x0019FBD0 (GAMEPLAY_001I)
// Status and restoration order: analysis/notes/GAMEPLAY_001_RET0_RESTORATION_STATUS.md.
// Keep recomp/symtabfirst.toml ret0@ entries and this list in sync.

namespace
{
    struct StubCallCounter
    {
        const char *name;
        uint32_t address;
        unsigned callCount = 0;

        void hit(R5900Context *ctx)
        {
            ++callCount;
            // Calls 1, 2, 4, 8, ...: logging every 50th call wrote ~10^6 lines (149 MB) in one castle run (katVu0Clip_ld).
            if ((callCount & (callCount - 1u)) == 0u)
            {
                std::fprintf(stderr,
                    "[dmc-stub-instrumentation] %s@0x%08X call #%u a0=0x%08X a1=0x%08X a2=0x%08X a3=0x%08X ra=0x%08X\n",
                    name, address, callCount,
                    getRegU32(ctx, 4), getRegU32(ctx, 5), getRegU32(ctx, 6), getRegU32(ctx, 7),
                    getRegU32(ctx, 31));
            }
        }
    };

#define DMC_INSTRUMENTED_RET0(FN_NAME, ADDR_U32)                                        \
    void FN_NAME(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)                \
    {                                                                                    \
        static StubCallCounter counter{#FN_NAME, ADDR_U32};                             \
        counter.hit(ctx);                                                               \
        ps2_stubs::ret0(rdram, ctx, runtime);                                           \
    }

    DMC_INSTRUMENTED_RET0(dmcStub_Calc_md, 0x0016B8E0u)
    DMC_INSTRUMENTED_RET0(dmcStub_capVu0MulMatrix_r, 0x001A0180u)
    DMC_INSTRUMENTED_RET0(dmcStub_Calc_scr_light, 0x0016D920u)
    DMC_INSTRUMENTED_RET0(dmcStub_katVu0ViewVolumeClip, 0x00132D20u)
    DMC_INSTRUMENTED_RET0(dmcStub_katVu0Setmat4_shw, 0x001DA7B0u)
    DMC_INSTRUMENTED_RET0(dmcStub_InterpNode, 0x00132DD0u)
    DMC_INSTRUMENTED_RET0(dmcStub_ClipCheck2, 0x00132EC0u)
    DMC_INSTRUMENTED_RET0(dmcStub_katVu0RotTransPersQ, 0x00132EF0u)
    DMC_INSTRUMENTED_RET0(dmcStub_katVu0Clip_ld, 0x00132DA0u)
    DMC_INSTRUMENTED_RET0(dmcStub_katVu0RotTransPers_shw, 0x001DA8E0u)
    DMC_INSTRUMENTED_RET0(dmcStub_sceVu0SetRotTransPers, 0x001D5E40u)
    DMC_INSTRUMENTED_RET0(dmcStub_katVu0SetClip, 0x00132D70u)
    DMC_INSTRUMENTED_RET0(dmcStub_capCopyMatrix, 0x001A01F0u)
    DMC_INSTRUMENTED_RET0(dmcStub_capVu0ScaleVectorXYZ2, 0x0019FC40u)
    DMC_INSTRUMENTED_RET0(dmcStub_capVu0Compare, 0x001A0300u)

#undef DMC_INSTRUMENTED_RET0

    // Diagnostic switch (GAMEPLAY_001L): DMC_RET0_NATIVE=name[,name...] leaves the listed ret0 stand-ins
    // unregistered so their native bodies run instead. Only meaningful with a generated tree whose TOML omits those
    // ret0@ entries (see analysis/notes/GAMEPLAY_001L_SCEDMARECVI_MOVIE_TEXTURE.md, sections 14-16). Unset (default):
    // all 15 stand-ins are registered, so the default behaviour does not depend on it.
    bool dmcRet0NativeRequested(const char *name)
    {
        const char *list = std::getenv("DMC_RET0_NATIVE");
        if (!list || !*list)
            return false;
        const std::string all = std::string(",") + list + ",";
        return all.find(std::string(",") + name + ",") != std::string::npos;
    }

    void registerRet0(PS2Runtime &runtime, uint32_t address, const char *name, PS2Runtime::RecompiledFunction fn)
    {
        if (dmcRet0NativeRequested(name))
        {
            std::fprintf(stderr, "[dmc-ret0-native] %s@0x%08X runs its native body (DMC_RET0_NATIVE)\n", name, address);
            return;
        }
        runtime.registerFunction(address, fn);
    }

    void applyHugeFunctionInstrumentation(PS2Runtime &runtime)
    {
        startP311PadTest();
        startDmcGsAsync(runtime); // PERF_004D (opt-in: DMC_GS_ASYNC=1)
#ifdef DMC_HAVE_PGS
        dmcStartPgsBackend(runtime); // PERF_012 (opt-in: DMC_GS_BACKEND=pgs)
#endif
        registerRet0(runtime, 0x0016B8E0u, "Calc_md", dmcStub_Calc_md);
        registerRet0(runtime, 0x001A0180u, "capVu0MulMatrix_r", dmcStub_capVu0MulMatrix_r);
        registerRet0(runtime, 0x0016D920u, "Calc_scr_light", dmcStub_Calc_scr_light);
        registerRet0(runtime, 0x00132D20u, "katVu0ViewVolumeClip", dmcStub_katVu0ViewVolumeClip);
        registerRet0(runtime, 0x001DA7B0u, "katVu0Setmat4_shw", dmcStub_katVu0Setmat4_shw);
        registerRet0(runtime, 0x00132DD0u, "InterpNode", dmcStub_InterpNode);
        registerRet0(runtime, 0x00132EC0u, "ClipCheck2", dmcStub_ClipCheck2);
        registerRet0(runtime, 0x00132EF0u, "katVu0RotTransPersQ", dmcStub_katVu0RotTransPersQ);
        registerRet0(runtime, 0x00132DA0u, "katVu0Clip_ld", dmcStub_katVu0Clip_ld);
        registerRet0(runtime, 0x001DA8E0u, "katVu0RotTransPers_shw", dmcStub_katVu0RotTransPers_shw);
        registerRet0(runtime, 0x001D5E40u, "sceVu0SetRotTransPers", dmcStub_sceVu0SetRotTransPers);
        registerRet0(runtime, 0x00132D70u, "katVu0SetClip", dmcStub_katVu0SetClip);
        registerRet0(runtime, 0x001A01F0u, "capCopyMatrix", dmcStub_capCopyMatrix);
        registerRet0(runtime, 0x0019FC40u, "capVu0ScaleVectorXYZ2", dmcStub_capVu0ScaleVectorXYZ2);
        registerRet0(runtime, 0x001A0300u, "capVu0Compare", dmcStub_capVu0Compare);
    }
}

PS2_REGISTER_GAME_OVERRIDE(
    "dmc-sles-503.58-huge-fn-instrumentation",
    "SLES_503.58",
    0x00100008u,
    0x77654AD2u,
    applyHugeFunctionInstrumentation);

// GAMEPLAY_001L: guest layout of libipu for the sceIpuInit HLE (SLES_503.58, SHA-256 d0753a6b...bab4,
// entry 0x00100008, CRC32 77654AD2). From the ELF: sceIpuInit@0x0010B868 calls setD4_CHCR@0x0010B800 with
// a0=1, writes 8 qwords from 0x004FC860 to the IPU input FIFO (+0x00..+0x30, then +0x40 four times: default
// intra matrix in zigzag order and a flat non-intra matrix) and 2 qwords from 0x004FC8B0 (VQCLUT). The stub's
// built-in addresses fall inside Homing2 (code) in this ELF.
namespace
{
    void applyLibIpuInitLayout(PS2Runtime &)
    {
        ps2_ipu::LibIpuInitLayout layout;
        layout.setD4ChcrEntry = 0x0010B800u;
        layout.iqTable = 0x004FC860u;
        layout.vqTable = 0x004FC8B0u;
        ps2_ipu::setLibIpuInitLayout(layout);
    }
}

PS2_REGISTER_GAME_OVERRIDE(
    "dmc-sles-503.58-libipu-init-layout",
    "SLES_503.58",
    0x00100008u,
    0x77654AD2u,
    applyLibIpuInitLayout);
