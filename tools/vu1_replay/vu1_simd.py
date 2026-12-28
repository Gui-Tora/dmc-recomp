"""Packed SSE4.1 emission of the VU1 FMAC instructions (make_vu1c.py --simd; off by default).

Every ADD/SUB/MUL/MADD/MSUB (plain, bc, q, i; to VF or ACC) computes its four lanes at once:
  * operands: vu1c::nrm of the whole rows; broadcast by shuffle;
  * result: the same IEEE float operation per lane as the scalar code, under the program's rounding mode
    (toward zero); no FMA contraction, no FTZ/DAZ;
  * MAC/status/sticky: the exact value of each lane in double, then vu1c::exactFlags / vu1c::productSticky
    branch-free on the four lanes, masked to the destination lanes;
  * the lanes go to the unchanged pair code as u0..u3, so writes, scoreboard, cycles, Q, clip and XGKICK
    are generated exactly as without the option.
Needs the /d2OptimizeHugeFunctions Release build of CMakeLists.txt: without it MSVC does not optimise the function.
"""
import gen_vu1c as G

PRELUDE = r'''#include <immintrin.h>
// SIMD FMAC helpers (make_vu1c.py --simd). SSE4.1.
namespace vu1s
{
    static const uint8_t kRev4[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15}; // movmskps -> VU lane bits
    static __forceinline __m128 nrm(__m128 v) // vu1c::nrm on four lanes
    {
        const __m128i b = _mm_castps_si128(v);
        const __m128i e = _mm_and_si128(b, _mm_set1_epi32(0x7F800000));
        const __m128i sg = _mm_and_si128(b, _mm_set1_epi32((int)0x80000000u));
        const __m128i z = _mm_cmpeq_epi32(e, _mm_setzero_si128());
        const __m128i inf = _mm_cmpeq_epi32(e, _mm_set1_epi32(0x7F800000));
        const __m128i repl = _mm_or_si128(sg, _mm_and_si128(inf, _mm_set1_epi32(0x7F7FFFFF)));
        return _mm_blendv_ps(v, _mm_castsi128_ps(repl), _mm_castsi128_ps(_mm_or_si128(z, inf)));
    }
    // vu1c::exactFlags on four lanes from the exact value in double (lo = lanes 0,1; hi = lanes 2,3)
    static __forceinline void exact(__m128 &u, __m128d elo, __m128d ehi, int act, uint32_t &mac, uint32_t &cur)
    {
        const __m128d absm = _mm_castsi128_pd(_mm_set1_epi64x(0x7FFFFFFFFFFFFFFFll));
        const __m128d alo = _mm_and_pd(elo, absm), ahi = _mm_and_pd(ehi, absm);
        const __m128d fmax = _mm_set1_pd(3.4028234663852886e+38), fmin = _mm_set1_pd(1.1754943508222875e-38);
        const __m128 zero = _mm_shuffle_ps(_mm_castpd_ps(_mm_cmpeq_pd(alo, _mm_setzero_pd())), _mm_castpd_ps(_mm_cmpeq_pd(ahi, _mm_setzero_pd())), _MM_SHUFFLE(2, 0, 2, 0));
        const __m128 over = _mm_shuffle_ps(_mm_castpd_ps(_mm_cmpgt_pd(alo, fmax)), _mm_castpd_ps(_mm_cmpgt_pd(ahi, fmax)), _MM_SHUFFLE(2, 0, 2, 0));
        const __m128 under = _mm_shuffle_ps(_mm_castpd_ps(_mm_cmplt_pd(alo, fmin)), _mm_castpd_ps(_mm_cmplt_pd(ahi, fmin)), _MM_SHUFFLE(2, 0, 2, 0));
        const __m128 hi32 = _mm_shuffle_ps(_mm_castpd_ps(elo), _mm_castpd_ps(ehi), _MM_SHUFFLE(3, 1, 3, 1));
        const __m128i sgnbits = _mm_and_si128(_mm_castps_si128(hi32), _mm_set1_epi32((int)0x80000000u));
        const __m128i repl = _mm_or_si128(sgnbits, _mm_and_si128(_mm_castps_si128(over), _mm_set1_epi32(0x7F7FFFFF)));
        u = _mm_blendv_ps(u, _mm_castsi128_ps(repl), _mm_or_ps(under, over));
        const int mZ = _mm_movemask_ps(under) & act, mS = _mm_movemask_ps(hi32) & act;
        const int mU = _mm_movemask_ps(_mm_andnot_ps(zero, under)) & act, mO = _mm_movemask_ps(over) & act;
        mac = (uint32_t)kRev4[mZ] | ((uint32_t)kRev4[mS] << 4) | ((uint32_t)kRev4[mU] << 8) | ((uint32_t)kRev4[mO] << 12);
        cur = (mZ ? 1u : 0u) | (mS ? 2u : 0u) | (mU ? 4u : 0u) | (mO ? 8u : 0u);
    }
    // vu1c::productSticky on four lanes from the exact product in double: OR over the active lanes
    static __forceinline uint32_t sticky(__m128d plo, __m128d phi, int act)
    {
        const __m128d absm = _mm_castsi128_pd(_mm_set1_epi64x(0x7FFFFFFFFFFFFFFFll));
        const __m128d alo = _mm_and_pd(plo, absm), ahi = _mm_and_pd(phi, absm);
        const __m128d fmax = _mm_set1_pd(3.4028234663852886e+38), fmin = _mm_set1_pd(1.1754943508222875e-38);
        const __m128 zero = _mm_shuffle_ps(_mm_castpd_ps(_mm_cmpeq_pd(alo, _mm_setzero_pd())), _mm_castpd_ps(_mm_cmpeq_pd(ahi, _mm_setzero_pd())), _MM_SHUFFLE(2, 0, 2, 0));
        const __m128 over = _mm_shuffle_ps(_mm_castpd_ps(_mm_cmpgt_pd(alo, fmax)), _mm_castpd_ps(_mm_cmpgt_pd(ahi, fmax)), _MM_SHUFFLE(2, 0, 2, 0));
        const __m128 under = _mm_shuffle_ps(_mm_castpd_ps(_mm_cmplt_pd(alo, fmin)), _mm_castpd_ps(_mm_cmplt_pd(ahi, fmin)), _MM_SHUFFLE(2, 0, 2, 0));
        const __m128 hi32 = _mm_shuffle_ps(_mm_castpd_ps(plo), _mm_castpd_ps(phi), _MM_SHUFFLE(3, 1, 3, 1));
        const int mZ = _mm_movemask_ps(under) & act, mS = _mm_movemask_ps(hi32) & act;
        const int mU = _mm_movemask_ps(_mm_andnot_ps(zero, under)) & act, mO = _mm_movemask_ps(over) & act;
        return (mZ ? 1u : 0u) | (mS ? 2u : 0u) | (mU ? 4u : 0u) | (mO ? 8u : 0u);
    }
}
'''


def emit_fmac_simd(e, p):
    n, w = p.uname, p.up
    d, s, t, dd = G.dest(w), G.fs(w), G.ft(w), G.fd(w)
    root, suffix, to_acc = G.split_fmac(n)
    lanes = G.comps(d)
    if not lanes:
        return None  # dest 0: result and flags discarded, as in the scalar generator
    act = sum(1 << c for c in lanes)  # movmskps mask (x = bit 0)
    if suffix == 'q':
        G.q_operand(e)
        e('        const __m128 sx_o = vu1s::nrm(_mm_set1_ps(s_q));')
    elif suffix == 'i':
        e('        const __m128 sx_o = vu1s::nrm(_mm_set1_ps(s_i));')
    elif suffix == 'bc':
        bc = p.ubc
        e(f'        const __m128 sx_t = vu1s::nrm(_mm_loadu_ps(vf[{t}])); const __m128 sx_o = _mm_shuffle_ps(sx_t, sx_t, _MM_SHUFFLE({bc}, {bc}, {bc}, {bc}));')
    else:
        e(f'        const __m128 sx_o = vu1s::nrm(_mm_loadu_ps(vf[{t}]));')
    e(f'        const __m128 sx_vs = vu1s::nrm(_mm_loadu_ps(vf[{s}]));')
    cvt = lambda x: (f'_mm_cvtps_pd({x})', f'_mm_cvtps_pd(_mm_movehl_ps({x}, {x}))')
    vl, vh = cvt('sx_vs')
    ol, oh = cvt('sx_o')
    if root in ('ADD', 'SUB', 'MUL'):
        op = {'ADD': 'add', 'SUB': 'sub', 'MUL': 'mul'}[root]
        e(f'        __m128 sx_u = _mm_{op}_ps(sx_vs, sx_o);')
        e(f'        const __m128d sx_elo = _mm_{op}_pd({vl}, {ol}), sx_ehi = _mm_{op}_pd({vh}, {oh});')
        e(f'        uint32_t sx_mac, sx_cur; vu1s::exact(sx_u, sx_elo, sx_ehi, 0x{act:x}, sx_mac, sx_cur);')
        e('        const uint32_t sx_extra = 0;')
    else:
        op = 'add' if root == 'MADD' else 'sub'
        e('        const __m128 sx_ac = vu1s::nrm(_mm_loadu_ps(acc));')
        al, ah = cvt('sx_ac')
        e(f'        __m128 sx_u = _mm_{op}_ps(sx_ac, _mm_mul_ps(sx_vs, sx_o));')
        e(f'        const __m128d sx_plo = _mm_mul_pd({vl}, {ol}), sx_phi = _mm_mul_pd({vh}, {oh});')
        e(f'        const __m128d sx_elo = _mm_{op}_pd({al}, sx_plo), sx_ehi = _mm_{op}_pd({ah}, sx_phi);')
        e(f'        uint32_t sx_mac, sx_cur; vu1s::exact(sx_u, sx_elo, sx_ehi, 0x{act:x}, sx_mac, sx_cur);')
        e(f'        const uint32_t sx_extra = vu1s::sticky(sx_plo, sx_phi, 0x{act:x});')
    # FmacFlags::issue, inline (same three assignments)
    e('        fl.lastMac = sx_mac; fl.lastCur = sx_cur; fl.sticky |= sx_cur | sx_extra; fl.any = true;')
    e(f'        if (cyc + {G.FMAC_LATENCY} > pend) pend = cyc + {G.FMAC_LATENCY};')
    e('        alignas(16) float sx_uq[4]; _mm_store_ps(sx_uq, sx_u);')
    for c in lanes:
        e(f'        float u{c} = sx_uq[{c}];')
    return ('acc', None, d) if to_acc else ('vf', dd, d)
