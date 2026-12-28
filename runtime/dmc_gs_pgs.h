// PERF_012 (experimental, opt-in): paraLLEl-GS (Vulkan) as the GS of DMC-Recomp. Compiled only with
// DMC_ENABLE_PGS=ON; selected at run time with DMC_GS_BACKEND=pgs. Unset: nothing is installed and the software GS
// path is unchanged.
#pragma once
class PS2Runtime;
// Installs the GPU GS (own GIF arbiter + presentation backend) if DMC_GS_BACKEND=pgs; on any initialisation failure it
// installs nothing (the software GS keeps working) and reports why. Returns true when installed.
bool dmcStartPgsBackend(PS2Runtime &runtime);
