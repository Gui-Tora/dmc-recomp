// PERF_013 (experimental GPU GS only): Win32 diagnostics for the presentation watchdog, kept out of the files that see
// raylib (windows.h and raylib clash). Read-only: nothing here changes the behaviour of the runtime.
#pragma once
#include <cstdint>
#include <string>

namespace dmcdiag
{
// Remembers the calling thread as the render (window) thread. Call from that thread (first Present()).
void setRenderThread();
// "iconic=I visible=V foreground=F hung=H wxh" for the top-level windows of this process ("none" if none).
std::string windowState();
// Return addresses of the render thread (suspended for the capture), as "module+0xRVA" separated by spaces. Empty if
// the render thread is unknown or the capture failed.
std::string renderThreadStack(int maxFrames = 24);
// Monotonic microseconds (QueryPerformanceCounter).
uint64_t nowUs();
} // namespace dmcdiag
