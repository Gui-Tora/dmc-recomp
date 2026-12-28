// PERF_013: see dmc_pgs_diag.h.
#include "dmc_pgs_diag.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>

#include <atomic>
#include <cstdio>

namespace dmcdiag
{
namespace
{
std::atomic<HANDLE> g_render{nullptr};

struct EnumCtx
{
    DWORD pid;
    std::string out;
};

BOOL CALLBACK enumProc(HWND h, LPARAM lp)
{
    auto *c = reinterpret_cast<EnumCtx *>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != c->pid || GetWindow(h, GW_OWNER) != nullptr)
        return TRUE;
    char title[64] = {};
    GetWindowTextA(h, title, sizeof(title));
    if (!title[0] && !IsWindowVisible(h))
        return TRUE; // hidden helper windows (IME, GLFW helper)
    RECT r{};
    GetClientRect(h, &r);
    char b[200];
    std::snprintf(b, sizeof(b), "%s[iconic=%d visible=%d foreground=%d hung=%d %ldx%ld]", c->out.empty() ? "" : " ",
                  IsIconic(h) ? 1 : 0, IsWindowVisible(h) ? 1 : 0, GetForegroundWindow() == h ? 1 : 0,
                  IsHungAppWindow(h) ? 1 : 0, long(r.right - r.left), long(r.bottom - r.top));
    c->out += b;
    return TRUE;
}
} // namespace

void setRenderThread()
{
    if (g_render.load())
        return;
    HANDLE h = nullptr;
    if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
                        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0))
    {
        HANDLE expected = nullptr;
        if (!g_render.compare_exchange_strong(expected, h))
            CloseHandle(h);
    }
}

std::string windowState()
{
    EnumCtx c{GetCurrentProcessId(), {}};
    EnumWindows(enumProc, reinterpret_cast<LPARAM>(&c));
    return c.out.empty() ? std::string("none") : c.out;
}

std::string renderThreadStack(int maxFrames)
{
    HANDLE h = g_render.load();
    if (!h || maxFrames <= 0)
        return {};
    DWORD64 pcs[64] = {};
    if (maxFrames > 64)
        maxFrames = 64;
    int n = 0;
    // Only lock-free calls while the thread is suspended (no allocation, no printing): RtlLookupFunctionEntry /
    // RtlVirtualUnwind walk the x64 unwind data of the loaded images.
    if (SuspendThread(h) == DWORD(-1))
        return {};
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(h, &ctx))
    {
        for (; n < maxFrames && ctx.Rip; ++n)
        {
            pcs[n] = ctx.Rip;
            DWORD64 base = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &base, nullptr);
            if (!fn)
            { // leaf function: return address at [rsp]
                ctx.Rip = *reinterpret_cast<DWORD64 *>(ctx.Rsp);
                ctx.Rsp += 8;
                continue;
            }
            PVOID handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ctx.Rip, fn, &ctx, &handlerData, &establisher, nullptr);
        }
    }
    ResumeThread(h);
    std::string out;
    for (int i = 0; i < n; ++i)
    {
        HMODULE mod = nullptr;
        char name[MAX_PATH] = "?";
        DWORD64 rva = pcs[i];
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(pcs[i]), &mod) &&
            mod)
        {
            GetModuleBaseNameA(GetCurrentProcess(), mod, name, sizeof(name));
            rva = pcs[i] - reinterpret_cast<DWORD64>(mod);
        }
        char b[MAX_PATH + 32];
        std::snprintf(b, sizeof(b), "%s%s+0x%llx", out.empty() ? "" : " ", name, (unsigned long long)rva);
        out += b;
    }
    return out;
}

uint64_t nowUs()
{
    static const LONGLONG freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return uint64_t(c.QuadPart / freq) * 1000000ull + uint64_t(c.QuadPart % freq) * 1000000ull / uint64_t(freq);
}
} // namespace dmcdiag

#else
namespace dmcdiag
{
void setRenderThread() {}
std::string windowState() { return "n/a"; }
std::string renderThreadStack(int) { return {}; }
uint64_t nowUs() { return 0; }
} // namespace dmcdiag
#endif
