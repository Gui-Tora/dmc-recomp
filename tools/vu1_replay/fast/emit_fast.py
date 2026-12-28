"""Block-based VU1 emitter: exact with respect to PS2Recomp's VU1Interpreter, without modelling flags per operation.

Let C = {exponent 0 (+-0 under DAZ, the same result as nrm)} U {2^-39 <= |x| < 2^62}. As an operand, a value of C is
zero or a normal number that is a multiple of 2^-62. Therefore:
  * the product of two values of C is a multiple of 2^-124 and below 2^124;
  * ACC after K products is below K * 2^124, and K <= 7 keeps it below 2^127;
  * the sum of two values of C is below 2^63.
An exact result that is a multiple of 2^-124 and below 2^127 is zero or lies in [FLT_MIN, FLT_MAX]: no underflow or
overflow flag, no flushing, no saturation, and FP32 rounding toward zero already gives the interpreter's value.
The Z and S flags only matter as sticky bits (both must be set on entry; otherwise the whole call takes the exact
path) and in the FMACs whose MAC flags can be observed (last of the program, or read by FMAND), where they are
derived from the FP32 result. The one ambiguous case (zero result from a non-zero product) counts as out of range.

Every basic block is emitted twice: F (fast) and W (exact: nrm, results in double, all flags and sticky bits). F
accumulates the test "is in C" for every definition that some path uses as an operand. If a test fails, the block is
undone (registers and stores) and its W version runs. After a W block, execution returns to F only when every lane
that is live as an operand is in C.

The scoreboard is resolved while generating (scoreboard.py): one cycle cost per control-flow edge, checked to be
unique. At most one XGKICK runs per call, in the final block and with no store after it (checked), so the packet is
copied at once. Code that breaks any of these assumptions raises gen_vu1c.Unsupported: it is never miscompiled.
"""
import collections
import struct

import gen_vu1c as G
from scoreboard import FCLIP_READERS, INITIAL_STATE, Schedule, uses_q

comps = G.comps
STORES = ('SQ', 'SQI', 'SQD', 'ISW', 'ISWR')
MINMAX = ('MAXbc', 'MINIbc', 'MAXi', 'MINIi', 'MAX', 'MINI')
MAX_FMAND = 4
CROSS_FS, CROSS_FT = '0xC9', '0xD2'  # yzx and zxy shuffles of OPMULA / OPMSUB


def need(condition, message):
    if not condition:
        raise G.Unsupported(message)


# ---------- properties of one instruction pair

def is_fmac(p):
    return p.uname in G.FMAC_NAMES and G.dest(p.up) != 0


def minmax_operand(name):
    if name.endswith('bc'):
        return 'bc'
    return 'i' if name in ('MAXi', 'MINIi') else ''


def lanes_used_as_operand(p):
    """(register, lane) the pair reads as an operand that must be in C."""
    used = []
    if is_fmac(p) or (p.uname in MINMAX and G.dest(p.up)):
        lanes, s, t = comps(G.dest(p.up)), G.fs(p.up), G.ft(p.up)
        kind = G.split_fmac(p.uname)[1] if is_fmac(p) else minmax_operand(p.uname)
        if kind == 'x':
            return [(r, c) for r in (s, t) for c in range(3) if r]
        used += [(s, c) for c in lanes]
        if kind == 'bc':
            used.append((t, p.ubc))
        elif kind == '':
            used += [(t, c) for c in lanes]
    if p.uname == 'ABS':
        used += [(G.fs(p.up), c) for c in comps(G.dest(p.up))]
    return [x for x in used if x[0]]


def acc_reads(p):
    return comps(p.uu.acc_read) if is_fmac(p) else []


def vf_defs(p):
    """[(register, lane, 'U' | 'L')] written by the upper / lower instruction."""
    defs = []
    reg, lanes = p.lu.vf_write
    if reg and not p.suppress_lower:
        defs += [(reg, c, 'L') for c in comps(lanes)]
    reg, lanes = p.uu.vf_write
    if reg:
        defs += [(reg, c, 'U') for c in comps(lanes)]
    return defs


def uses_i(p):
    return (is_fmac(p) and G.split_fmac(p.uname)[1] == 'i') or (p.uname in ('MAXi', 'MINIi') and G.dest(p.up) != 0)


def vi_def(p):
    if p.lname in ('LQI', 'LQD'):
        return G.vis(p.lo)
    if p.lname in ('SQI', 'SQD'):
        return G.vit(p.lo)
    return p.lu.vi_write[0] if p.lu.vi_write else 0


def saves_branch_vi(p):
    """Does the pair leave a backup of the old VI value for a branch right after it?"""
    return p.lu.delays_branch and p.lu.vi_write and p.lname != 'NOP'


def branch_reads(p):
    if p.lname in ('IBEQ', 'IBNE'):
        return [r for r in {G.vis(p.lo), G.vit(p.lo)} if r]
    if p.lname in G.COND_BRANCH:
        return [r for r in [G.vis(p.lo)] if r]
    return []


def norm_defs(p, before):
    """Lanes known to be normalised (zero or finite normal) after the pair."""
    after = set(before)
    for r, c, half in vf_defs(p):
        after.discard((r, c))
        if half == 'U':
            if not p.uname.startswith('FTOI'):
                after.add((r, c))
        elif p.lname == 'MOVE' and (G.fs(p.lo), c) in before:
            after.add((r, c))
        elif p.lname == 'MR32' and (G.fs(p.lo), (c + 1) & 3) in before:
            after.add((r, c))
    return frozenset(after)


# ---------- C++ fragments

PRELUDE = r'''#include <immintrin.h>
namespace @NS@
{
    static uint64_t g_calls, g_guard, g_blkF, g_blkW, g_bad;
    alignas(16) static const uint8_t kRev4[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};
    static __forceinline __m128 nrm(__m128 v)
    {
        const __m128i b = _mm_castps_si128(v), s = _mm_and_si128(b, _mm_set1_epi32((int)0x80000000u));
        __m128i a = _mm_min_epi32(_mm_andnot_si128(_mm_set1_epi32((int)0x80000000u), b), _mm_set1_epi32(0x7F7FFFFF));
        a = _mm_and_si128(a, _mm_cmpgt_epi32(a, _mm_set1_epi32(0x007FFFFF)));
        return _mm_castsi128_ps(_mm_or_si128(a, s));
    }
    // accumulates the test "is in C": biased exponent 0, or in [88,189)
    #define CHK(v) do { const __m128i t_ = _mm_slli_epi32(_mm_castps_si128(v), 1); hi = _mm_max_epu32(hi, t_); lo = _mm_min_epu32(lo, _mm_sub_epi32(t_, _mm_set1_epi32(0x01000000))); } while (0)
    #define CHK0() __m128i lo = _mm_set1_epi32(-1), hi = _mm_setzero_si128()
    #define BAD() _mm_movemask_epi8(_mm_or_si128(_mm_cmpeq_epi32(_mm_max_epu32(hi, _mm_set1_epi32((int)0xBD000000u)), hi), _mm_cmpeq_epi32(_mm_min_epu32(lo, _mm_set1_epi32(0x56FFFFFF)), lo)))
    static __forceinline __m128i ftoi(__m128 x, float k)
    {
        const __m128 y = _mm_mul_ps(x, _mm_set1_ps(k));
        return _mm_xor_si128(_mm_cvttps_epi32(y), _mm_castps_si128(_mm_cmpge_ps(y, _mm_set1_ps(2147483648.0f))));
    }
    // ---- exact path (same rules as vu1c::exactFlags/productSticky, four lanes)
    struct Fl { uint32_t mac, cur, st; uint32_t vis0 = 0, vis1 = 0, vis2 = 0, vis3 = 0; };
    static __forceinline __m128 pick(__m128d a, __m128d b) { return _mm_shuffle_ps(_mm_castpd_ps(a), _mm_castpd_ps(b), 0x88); }
    static __forceinline uint32_t classify(__m128 &u, __m128d lo, __m128d hi, int act, uint32_t *mac)
    {
        const __m128d am = _mm_castsi128_pd(_mm_set1_epi64x(0x7FFFFFFFFFFFFFFFll)), al = _mm_and_pd(lo, am), ah = _mm_and_pd(hi, am);
        const __m128d mx = _mm_set1_pd(3.4028234663852886e+38), mn = _mm_set1_pd(1.1754943508222875e-38), z0 = _mm_setzero_pd();
        const __m128 zero = pick(_mm_cmpeq_pd(al, z0), _mm_cmpeq_pd(ah, z0)), over = pick(_mm_cmpgt_pd(al, mx), _mm_cmpgt_pd(ah, mx)), under = pick(_mm_cmplt_pd(al, mn), _mm_cmplt_pd(ah, mn));
        const __m128 top = _mm_shuffle_ps(_mm_castpd_ps(lo), _mm_castpd_ps(hi), 0xDD);
        const __m128i rep = _mm_or_si128(_mm_and_si128(_mm_castps_si128(top), _mm_set1_epi32((int)0x80000000u)), _mm_and_si128(_mm_castps_si128(over), _mm_set1_epi32(0x7F7FFFFF)));
        u = _mm_blendv_ps(u, _mm_castsi128_ps(rep), _mm_or_ps(under, over));
        const int z = _mm_movemask_ps(under) & act, s = _mm_movemask_ps(top) & act, f = _mm_movemask_ps(_mm_andnot_ps(zero, under)) & act, o = _mm_movemask_ps(over) & act;
        if (mac) *mac = (uint32_t)kRev4[z] | ((uint32_t)kRev4[s] << 4) | ((uint32_t)kRev4[f] << 8) | ((uint32_t)kRev4[o] << 12);
        return (z ? 1u : 0u) | (s ? 2u : 0u) | (f ? 4u : 0u) | (o ? 8u : 0u);
    }
    #define DLO(x) _mm_cvtps_pd(x)
    #define DHI(x) _mm_cvtps_pd(_mm_movehl_ps(x, x))
    enum { ADD, SUB, MUL, MADD, MSUB };
    template <int OP> static __declspec(noinline) __m128 __vectorcall wide(__m128 a, __m128 b, __m128 ac, int act, Fl &fl)
    {
        a = nrm(a); b = nrm(b); __m128 u; __m128d l, h; uint32_t ex = 0;
        if constexpr (OP == ADD) { u = _mm_add_ps(a, b); l = _mm_add_pd(DLO(a), DLO(b)); h = _mm_add_pd(DHI(a), DHI(b)); }
        else if constexpr (OP == SUB) { u = _mm_sub_ps(a, b); l = _mm_sub_pd(DLO(a), DLO(b)); h = _mm_sub_pd(DHI(a), DHI(b)); }
        else
        {
            l = _mm_mul_pd(DLO(a), DLO(b)); h = _mm_mul_pd(DHI(a), DHI(b)); u = _mm_mul_ps(a, b);
            if constexpr (OP != MUL)
            {
                __m128 t = u; ex = classify(t, l, h, act, nullptr); ac = nrm(ac);
                if constexpr (OP == MADD) { u = _mm_add_ps(ac, u); l = _mm_add_pd(DLO(ac), l); h = _mm_add_pd(DHI(ac), h); }
                else { u = _mm_sub_ps(ac, u); l = _mm_sub_pd(DLO(ac), l); h = _mm_sub_pd(DHI(ac), h); }
            }
        }
        fl.cur = classify(u, l, h, act, &fl.mac); fl.st |= fl.cur | ex; return u;
    }
}
'''

# Copy of the final XGKICK packet, then the write-back shared by every unit.
KICK = '''        if (cyc > c.maxCycles) return vu1c::Budget;
        if (kick)
        {
            const uint32_t src = (kickAt * 16u) & dmask; uint32_t at = 0; bool eop = false;
            do {
                if (at > 0x10000u - 16u) return vu1c::Fault;
                uint64_t tag; std::memcpy(&tag, data + ((src + at) & dmask), 8);
                const uint32_t nloop = (uint32_t)(tag & 0x7FFFu), fmt = (uint32_t)(tag >> 58) & 3u; uint32_t nreg = (uint32_t)(tag >> 60) & 15u; if (!nreg) nreg = 16u;
                if (fmt == 3u) return vu1c::Fault;
                const uint64_t bytes = 16u + (fmt == 0u ? (uint64_t)nloop * nreg * 16u : fmt == 1u ? (((uint64_t)nloop * nreg + 1u) & ~1ull) * 8u : (uint64_t)nloop * 16u);
                if (bytes > 0x10000u - at) return vu1c::Fault;
                at += (uint32_t)bytes; eop = ((tag >> 15) & 1u) != 0u;
            } while (!eop);
            const uint8_t *pk = data + src;
            if (src + at > c.dataSize) { for (uint32_t k = 0; k < at; ) { const uint32_t o = (src + k) & dmask, m = (std::min)(at - k, c.dataSize - o); std::memcpy(c.packet + k, data + o, m); k += m; } pk = c.packet; }
            if (c.sink) c.sink(c.sinkUser, pk, at);
            const uint64_t f = kickCyc + 1u + 2u * (uint64_t)(at / 16u - 1u); if (f > end) end = f;
        }
        st.vf[0][0] = 0.0f; st.vf[0][1] = 0.0f; st.vf[0][2] = 0.0f; st.vf[0][3] = 1.0f; st.vi[0] = 0;
        st.top = c.top; st.itop = c.itop; st.stoppedByD = false; st.stoppedByT = false;'''


def lane(v, c):
    return f'_mm_shuffle_ps({v}, {v}, 0x{(c or 0) * 0x55:02x})'


def act_mask(dest):
    """VU dest field -> movemask / blend mask."""
    return sum(1 << c for c in comps(dest))


def vi(r):
    return '0' if r == 0 else f'i{r}'


def merge(old, new, mask):
    return new if mask == 15 else f'_mm_blend_ps({old}, {new}, {mask})'


def ctype(x):
    if x[0] == 'v' or x == 'ac':
        return '__m128'
    if x in ('s_i', 'pq', 's_q'):
        return 'float'
    if x == 'taken':
        return 'bool'
    return 'int32_t' if x[0] == 'i' or x == 'bk' else 'uint32_t'


def saved(x):
    return 's_' + x.replace('.', '_')


def emit_chk(e, v, lanes):
    if not lanes:
        return
    mask = sum(1 << c for c in lanes)
    if mask == 15:
        e(f'    CHK({v});')
    elif len(lanes) == 1:
        e(f'    CHK({lane(v, lanes[0])});')
    else:
        e(f'    CHK(_mm_blend_ps(_mm_setzero_ps(), {v}, {mask}));')


class FastUnit:
    """One translation unit: the entries [(kind, pc)] of one micro-memory image.

    `suffix` tells apart several units of the same image; every symbol of the unit carries `tag`, because the
    helper types differ between units and must not be merged by the linker."""

    def __init__(self, image, entries, suffix=''):
        self.hash = G.fnv1a64(image)
        self.name = f'vu1c_{self.hash:016x}{suffix}'
        self.tag = f'{self.hash:016x}'[:8] + suffix
        self.ns = f'vf_{self.tag}'
        self.file_name = f'{self.name}_fast.cpp'
        self.entries = entries
        self.entry_pcs = {pc for _, pc in entries}
        self.schedule = Schedule(image, entries)
        self.pairs = self.schedule.pairs
        self.states = self.schedule.explore()
        self.live = sorted(self.states)
        self.preds = collections.defaultdict(list)
        for pc in self.live:
            for t in self.succs(pc):
                self.preds[t].append(pc)
        self._find_blocks()
        self._time_blocks()
        self._check_kicks()
        self._find_operands()
        self._bound_acc()
        self._check_i_register()
        self._check_patterns()
        self._find_observable_macs()
        self._find_normalised()
        self._find_branch_backups()

    def succs(self, pc):
        return self.schedule.succs(pc)

    def summary(self):
        return (f'image {self.hash:016x}, entries {[(k, hex(pc)) for k, pc in self.entries]}, {len(self.live)} pairs, '
                f'{len(self.blocks)} blocks')

    # ---------- analysis

    def _find_blocks(self):
        def starts_block(pc):
            if pc in self.entry_pcs or len(self.preds[pc]) != 1:
                return True
            prev = self.preds[pc][0]
            return prev != pc - 8 or len(self.succs(prev)) != 1
        leaders = {pc for pc in self.live if starts_block(pc)}
        self.blocks = {}
        for leader in sorted(leaders):
            block = [leader]
            while True:
                s = self.succs(block[-1])
                if len(s) == 1 and s[0] == block[-1] + 8 and s[0] not in leaders:
                    block.append(s[0])
                else:
                    break
            self.blocks[leader] = block
        need(sum(map(len, self.blocks.values())) == len(self.live), 'the basic blocks do not cover the program')

    def decisions(self, pc):
        """Timing decisions of the pair; they must not depend on the path taken."""
        found = {out[1:] for out, _ in self.states[pc].values()}
        need(len(found) == 1, f'{pc:x}: timing decision depends on the path')
        return found.pop()

    def _walk(self, leader, state):
        """(cycles of the block, cycle of its XGKICK or None, state after it)"""
        t, kick = 0, None
        for pc in self.blocks[leader]:
            out, state = self.states[pc][state]
            t += out[0]
            if self.pairs[pc].lname == 'XGKICK':
                kick = t
            t += 1
        return t, kick, state

    def _time_blocks(self):
        self.edge_cost = {}  # (last pc of the predecessor | ('in', pc), leader) -> cycles of the block
        self.kick_tail = {}  # leader -> cycles from its XGKICK to the end of the block

        def note(origin, leader, state):
            t, kick, _ = self._walk(leader, state)
            need(self.edge_cost.setdefault((origin, leader), t) == t, f'{leader:x}: edge with two costs')
            if kick is not None:
                need(self.kick_tail.setdefault(leader, t - kick) == t - kick, f'{leader:x}: XGKICK with two timings')
        for pc in sorted(self.entry_pcs):
            note(('in', pc), pc, INITIAL_STATE)
        for leader, block in self.blocks.items():
            for state in self.states[leader]:
                after = self._walk(leader, state)[2]
                for t in self.succs(block[-1]):
                    note(block[-1], t, after)

    def _check_kicks(self):
        for leader, block in self.blocks.items():
            for k in block:
                if self.pairs[k].lname != 'XGKICK':
                    continue
                need(block[-1] in self.schedule.end_delay, f'{k:x}: XGKICK outside a final block')
                seen, work = set(), self.succs(k)
                while work:
                    x = work.pop()
                    if x not in seen:
                        seen.add(x)
                        work += self.succs(x)
                need(not any(self.pairs[x].lname in STORES + ('XGKICK',) for x in seen),
                     f'{k:x}: store or XGKICK after an XGKICK')

    def _backward(self, transfer, empty):
        """Fixed point of a backward may-analysis: pc -> transfer(pc, union of the successors)."""
        val = {pc: empty for pc in self.live}
        changed = True
        while changed:
            changed = False
            for pc in reversed(self.live):
                out = empty
                for t in self.succs(pc):
                    out = out | val[t]
                new = transfer(pc, out)
                if new != val[pc]:
                    val[pc] = new
                    changed = True
        return val

    def _find_operands(self):
        P = self.pairs
        # lanes that some path uses as an operand in C before writing them again
        self.need_vf = self._backward(
            lambda pc, out: (out - {(r, c) for r, c, _ in vf_defs(P[pc])}) | frozenset(lanes_used_as_operand(P[pc])),
            frozenset())
        self.need_acc = self._backward(
            lambda pc, out: (out - set(comps(P[pc].uu.acc_write) if is_fmac(P[pc]) else ())) | frozenset(acc_reads(P[pc])),
            frozenset())
        self.need_i = self._backward(lambda pc, out: uses_i(P[pc]) or (not P[pc].ibit and out), False)

    def need_out(self, pc):
        return frozenset().union(*[self.need_vf[t] for t in self.succs(pc)])

    def _bound_acc(self):
        """Bound K of every ACC lane, in units of 2^124. ADDA and a lane checked on entry count as 0.01."""
        def after(p, k):
            if not (is_fmac(p) and p.uu.acc_write):
                return k
            fresh = {'MUL': 1.0, 'ADD': .01, 'SUB': .01}.get(G.split_fmac(p.uname)[0])
            k = list(k)
            for c in comps(G.dest(p.up)):
                k[c] = fresh if fresh is not None else k[c] + 1.0
            return tuple(k)
        bound = {}
        work = [(pc, (.01,) * 4) for pc in self.entry_pcs]
        while work:
            pc, k = work.pop()
            old = bound.get(pc)
            new = k if old is None else tuple(max(a, b) for a, b in zip(old, k))
            if new == old:
                continue
            bound[pc] = new
            out = after(self.pairs[pc], new)
            need(max(out) < 1000, f'{pc:x}: ACC chain without a bound')
            work += [(t, out) for t in self.succs(pc)]
        for pc in self.live:
            p = self.pairs[pc]
            if is_fmac(p) and G.split_fmac(p.uname)[0] in ('MADD', 'MSUB'):
                need(all(bound[pc][c] + 1 <= 7 for c in comps(G.dest(p.up))), f'{pc:x}: ACC chain too long')

    def _check_i_register(self):
        for pc in self.live:
            p = self.pairs[pc]
            if p.ibit and any(self.need_i[t] for t in self.succs(pc)):
                x = abs(struct.unpack('<f', p.lo.to_bytes(4, 'little'))[0])
                need(x == 0 or 2.0 ** -39 <= x < 2.0 ** 62, f'{pc:x}: I={x} is outside C')

    def _i_loaded_before(self, pc):
        """Does every path to pc load I inside the program?"""
        seen, work = set(), [pc]
        while work:
            x = work.pop()
            if x in self.entry_pcs:
                return False
            for y in self.preds[x]:
                if y not in seen and not self.pairs[y].ibit:
                    seen.add(y)
                    work.append(y)
        return True

    def _check_patterns(self):
        """Patterns this emitter does not handle."""
        for pc in self.live:
            p = self.pairs[pc]
            need(not (p.lname == 'MTIR' and G.fs(p.lo) and G.fs(p.lo) == p.uu.vf_write[0]),
                 f'{pc:x}: MTIR reads the VF written by its own pair')
            if p.lname in FCLIP_READERS:
                for state, (out, _) in self.states[pc].items():
                    need(out[1:][1 if uses_q(p) else 0] in (0, len(state[2])),
                         f'{pc:x}: {p.lname} with part of the CLIP results in flight')
            need(p.uname not in ('MAXi', 'MINIi') or self._i_loaded_before(pc), f'{pc:x}: {p.uname} with the I of the caller')

    def _may_be_last_fmac(self, pc):
        seen, work = set(), self.succs(pc)
        if not work:
            return True
        while work:
            x = work.pop()
            if x in seen:
                continue
            seen.add(x)
            if is_fmac(self.pairs[x]):
                continue
            if not self.succs(x):
                return True
            work += self.succs(x)
        return False

    def _find_observable_macs(self):
        self.fmands = [pc for pc in self.live if self.pairs[pc].lname == 'FMAND']
        need(len(self.fmands) <= MAX_FMAND, f'more than {MAX_FMAND} FMAND')
        feeders = self._mac_feeders()
        need(self._mac_feeders(feeders) == feeders, 'the MAC seen by an FMAND depends on the path')
        self.mac_copies = collections.defaultdict(list)  # FMAC -> fl.visK copies it must update
        for k, reader in enumerate(self.fmands):
            for pc in feeders[reader]:
                self.mac_copies[pc].append(k)
        self.observable = {pc for pc in self.live if is_fmac(self.pairs[pc]) and self._may_be_last_fmac(pc)}
        self.observable |= set(self.mac_copies)

    def _mac_feeders(self, previous=None):
        """FMAND -> FMACs whose MAC it may see (the last committed one, latency 4). Each of them stores it in the
        copy of that FMAND. Second pass (`previous` given): on every path and state, the last FMAC of that set to
        run must be exactly the visible one."""
        found = collections.defaultdict(set)
        seen = set()
        work = [((pc, INITIAL_STATE), None, (), (None,) * len(self.fmands)) for pc in self.entry_pcs]
        while work:
            x = work.pop()
            if x in seen:
                continue
            seen.add(x)
            (pc, state), visible, queue, last = x
            out, after = self.states[pc][state]
            queue = tuple((f, left - out[0]) for f, left in queue)
            for f, left in queue:
                if left <= 0:
                    visible = f
            queue = tuple((f, left) for f, left in queue if left > 0)
            if pc in self.fmands:
                need(visible is not None, f'{pc:x}: FMAND reads the MAC of the caller')
                found[pc].add(visible)
                if previous:
                    need(last[self.fmands.index(pc)] == visible, f'{pc:x}: FMAND with an ambiguous MAC')
            if is_fmac(self.pairs[pc]):
                queue += ((pc, G.FMAC_LATENCY),)
                if previous:
                    last = tuple(pc if pc in previous[m] else u for m, u in zip(self.fmands, last))
            for t in self.succs(pc):
                work.append(((t, after), visible, tuple((f, left - 1) for f, left in queue), last))
        return found

    def _find_normalised(self):
        """Lanes that are normalised on every path (used by FTOI, MAX and MINI)."""
        self.norm = {}
        work = [(pc, frozenset((0, c) for c in range(4))) for pc in self.entry_pcs]
        while work:
            pc, n = work.pop()
            old = self.norm.get(pc)
            new = n if old is None else old & n
            if new == old:
                continue
            self.norm[pc] = new
            after = norm_defs(self.pairs[pc], new)
            work += [(t, after) for t in self.succs(pc)]

    def _find_branch_backups(self):
        P = self.pairs

        def reads_backup(pc, r):
            backed = {bool(saves_branch_vi(P[q]) and vi_def(P[q]) == r) for q in self.preds[pc]}
            if pc in self.entry_pcs:
                need(True not in backed, f'{pc:x}: ambiguous branch-VI backup at an entry')
                return False
            need(len(backed) == 1, f'{pc:x}: ambiguous branch-VI backup')
            return backed.pop()
        self.backup_reads = {pc: {r for r in branch_reads(P[pc]) if reads_backup(pc, r)} for pc in self.live}
        self.backup_writers = {q for pc in self.live if self.backup_reads[pc] for q in self.preds[pc]}

    # ---------- emission: every function appends lines through e()

    def _upper(self, e, pc, exact):
        """Leave the upper result in `u`. Returns ('acc' | 'vf', register, dest) or None."""
        p = self.pairs[pc]
        n, w = p.uname, p.up
        d, s, t = G.dest(w), G.fs(w), G.ft(w)
        fs, ft, norm = f'v{s}', f'v{t}', self.norm[pc]
        if n == 'NOP' or (n != 'CLIP' and d == 0):
            return None
        vf_out = ('vf', p.uu.vf_write[0], d)
        if n in MINMAX:
            kind, op = minmax_operand(n), 'max' if n.startswith('MAX') else 'min'
            nrm = lambda r, lanes, x: x if all((r, c) in norm for c in lanes) else f'{self.ns}::nrm({x})'
            b = 'vI' if kind == 'i' else nrm(t, [p.ubc], lane(ft, p.ubc)) if kind == 'bc' else nrm(t, comps(d), ft)
            e(f'    const __m128 u = _mm_{op}_ps({nrm(s, comps(d), fs)}, {b});')
            return vf_out
        if is_fmac(p):
            root, kind, to_acc = G.split_fmac(n)
            if kind == 'q' and self.decisions(pc)[0]:
                e('    COMMITQ();')
            a = f'_mm_shuffle_ps({fs}, {fs}, {CROSS_FS})' if kind == 'x' else fs
            b = {'bc': lane(ft, p.ubc), 'q': 'vq', 'i': 'vI', '': ft, 'x': f'_mm_shuffle_ps({ft}, {ft}, {CROSS_FT})'}[kind]
            out = ('acc', None, d) if to_acc else vf_out
            if exact:
                e(f'    const __m128 u = {self.ns}::wide<{self.ns}::{root}>({a}, {b}, ac, {act_mask(d)}, fl);')
                return out
            if kind == 'q':
                e('    CHK(vq);')
            product_sum, observable = root in ('MADD', 'MSUB'), pc in self.observable
            if product_sum:
                op = 'add' if root == 'MADD' else 'sub'
                if observable:
                    e(f'    const __m128 up = _mm_mul_ps({a}, {b}); const __m128 u = _mm_{op}_ps(ac, up);')
                else:
                    e(f'    const __m128 u = _mm_{op}_ps(ac, _mm_mul_ps({a}, {b}));')
            else:
                e(f'    const __m128 u = _mm_{root.lower()}_ps({a}, {b});')
            if observable:
                m = act_mask(d)
                e(f'    {{ const __m128 z = _mm_cmpeq_ps(u, _mm_setzero_ps()); const int mz = _mm_movemask_ps(z) & {m}, ms = _mm_movemask_ps(u) & {m};')
                e(f'      fl.mac = (uint32_t){self.ns}::kRev4[mz] | ((uint32_t){self.ns}::kRev4[ms] << 4); fl.cur = (mz ? 1u : 0u) | (ms ? 2u : 0u);')
                if product_sum:
                    e(f'      rare |= _mm_movemask_ps(_mm_and_ps(z, _mm_cmpneq_ps(up, _mm_setzero_ps()))) & {m};')
                e('    }')
            return out
        if n.startswith('ITOF'):
            k = {'ITOF0': None, 'ITOF4': '0.0625f', 'ITOF12': '0.000244140625f', 'ITOF15': '0.000030517578125f'}[n]
            x = f'_mm_cvtepi32_ps(_mm_castps_si128({fs}))'
            e(f'    const __m128 u = {x if k is None else f"_mm_mul_ps({x}, _mm_set1_ps({k}))"};')
            return vf_out
        if n.startswith('FTOI'):
            k = {'FTOI0': '1.0f', 'FTOI4': '16.0f', 'FTOI12': '4096.0f', 'FTOI15': '32768.0f'}[n]
            src = fs if all((s, c) in norm for c in comps(d)) else f'{self.ns}::nrm({fs})'
            e(f'    const __m128 u = _mm_castsi128_ps({self.ns}::ftoi({src}, {k}));')
            return vf_out
        if n == 'ABS':
            e(f'    const __m128 u = _mm_and_ps({self.ns}::nrm({fs}), _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF)));')
            return vf_out
        if n == 'CLIP':
            e(f'    {{ const uint32_t wb = (uint32_t)_mm_extract_epi32(_mm_castps_si128({ft}), 3);')
            e('      const __m128i lim = _mm_set1_epi32((wb & 0x7F800000u) != 0u ? (int)(wb & 0x7FFFFFFFu) : 0x007FFFFF);')
            e(f'      const __m128i b = _mm_castps_si128({fs});')
            e('      const __m128i cp = _mm_cmpgt_epi32(b, lim), cn = _mm_cmpgt_epi32(_mm_xor_si128(b, _mm_set1_epi32((int)0x80000000u)), lim);')
            e('      const uint32_t cf = (uint32_t)_mm_movemask_ps(_mm_castsi128_ps(_mm_unpacklo_epi32(cp, cn))) | (((uint32_t)_mm_movemask_ps(_mm_castsi128_ps(_mm_unpackhi_epi32(cp, cn))) & 3u) << 4);')
            e('      wclip = ((wclip << 6) | cf) & 0xFFFFFFu; }')
            return None
        raise G.Unsupported(n)

    def _lower(self, e, pc):
        """Emit the reads of the lower instruction. Returns its writes: 'vf' (value in lv), 'store' (value in sv,
        address in sa), 'vi' (register, expression), 'kick' (address expression)."""
        p = self.pairs[pc]
        n, w = p.lname, p.lo
        out = {}
        t, s, it, is_, id_, d = G.ft(w), G.fs(w), G.vit(w), G.vis(w), G.vid(w), G.dest(w)
        imm = G.imm11(w)
        addr = lambda x: f'((uint32_t)({x}) * 16u) & dmask'
        if n in ('NOP', 'WAITQ', 'B'):
            return out
        if n in ('LQ', 'LQI', 'LQD'):
            base = {'LQ': f'{vi(is_)} + ({imm})', 'LQI': vi(is_), 'LQD': f'{vi(is_)} - 1' if is_ else '0'}[n]
            if n != 'LQ' and is_:
                out['vi'] = (is_, f'{vi(is_)} {"+" if n == "LQI" else "-"} 1')
            if t and d and not p.suppress_lower:
                e(f'    const __m128 lv = _mm_loadu_ps((const float *)(data + ({addr(base)})));')
            out['vf'] = (t, d)
        elif n in STORES:
            base = {'SQ': f'{vi(it)} + ({imm})', 'SQI': vi(it), 'SQD': f'{vi(it)} - 1' if it else '0',
                    'ISW': f'{vi(is_)} + ({imm})', 'ISWR': vi(is_)}[n]
            if n in ('SQI', 'SQD') and it:
                out['vi'] = (it, f'{vi(it)} {"+" if n == "SQI" else "-"} 1')
            e(f'    const uint32_t sa = {addr(base)};')
            value = f'_mm_castsi128_ps(_mm_set1_epi32({vi(it)} & 0xFFFF))' if n in ('ISW', 'ISWR') else f'v{s}'
            e(f'    const __m128 sv = {value};')
            out['store'] = d
        elif n in ('ILW', 'ILWR'):
            c = 0 if d & 8 else 1 if d & 4 else 2 if d & 2 else 3
            base = f'{vi(is_)} + ({imm})' if n == 'ILW' else vi(is_)
            if it:
                out['vi'] = (it, f'*(const int16_t *)(data + ({addr(base)}) + {c * 4})')
        elif n in ('IADDIU', 'ISUBIU'):
            imm15 = (w & 0x7FF) | ((w >> 10) & 0x7800)
            if it:
                out['vi'] = (it, f'{vi(is_)} {"+" if n == "IADDIU" else "-"} {imm15}')
        elif n in ('IADD', 'ISUB', 'IAND', 'IOR'):
            op = {'IADD': '+', 'ISUB': '-', 'IAND': '&', 'IOR': '|'}[n]
            if id_:
                out['vi'] = (id_, f'{vi(is_)} {op} {vi(it)}')
        elif n == 'IADDI':
            imm5 = (w >> 6) & 0x1F
            imm5 = imm5 - 32 if imm5 & 0x10 else imm5
            if it:
                out['vi'] = (it, f'{vi(is_)} + ({imm5})')
        elif n == 'MOVE':
            e(f'    const __m128 lv = v{s};')
            out['vf'] = (t, d)
        elif n == 'MR32':
            e(f'    const __m128 lv = _mm_shuffle_ps(v{s}, v{s}, 0x39);')
            out['vf'] = (t, d)
        elif n == 'MFIR':
            e(f'    const __m128 lv = _mm_castsi128_ps(_mm_set1_epi32({vi(is_)}));')
            out['vf'] = (t, d)
        elif n == 'MTIR':
            if it:
                out['vi'] = (it, f'_mm_extract_epi32(_mm_castps_si128(v{s}), {(w >> 21) & 3})')
        elif n == 'DIV':
            if self.decisions(pc)[1 if uses_q(p) else 0]:
                e('    COMMITQ();')
            scalar = lambda r, c: f'_mm_cvtss_f32({f"v{r}" if c == 0 else lane(f"v{r}", c)})'
            e(f'    {{ const float num = vu1c::nrm({scalar(s, (w >> 21) & 3)}), den = vu1c::nrm({scalar(t, (w >> 23) & 3)});')
            e('      uint32_t di = 0; float r;')
            e('      if (den == 0.0f) { di = num == 0.0f ? 0x10u : 0x20u; r = std::signbit(num) != std::signbit(den) ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max(); }')
            e('      else r = num / den;')
            e('      pq = vu1c::nrmResult(r); pdi = di; }')
        elif n in FCLIP_READERS:
            imm24 = w & 0xFFFFFF
            if self.decisions(pc)[1 if uses_q(p) else 0]:
                e('    s_clip = wclip;')
            if n == 'FCAND':
                out['vi'] = (1, f'((s_clip & 0x{imm24:06x}u) != 0u) ? 1 : 0')
            elif n == 'FCEQ':
                out['vi'] = (1, f'((s_clip & 0xFFFFFFu) == 0x{imm24:06x}u) ? 1 : 0')
            elif n == 'FCOR':
                out['vi'] = (1, f'((s_clip | 0x{imm24:06x}u) == 0xFFFFFFu) ? 1 : 0')
            elif it:
                out['vi'] = (it, '(int32_t)(s_clip & 0x0FFFu)')
        elif n == 'FMAND':
            if it:
                out['vi'] = (it, f'(int32_t)(fl.vis{self.fmands.index(pc)} & (uint32_t)(uint16_t){vi(is_)})')
        elif n in ('XTOP', 'XITOP'):
            if it:
                out['vi'] = (it, f'(int32_t)(c.{"top" if n == "XTOP" else "itop"} & 0x3FFu)')
        elif n == 'XGKICK':
            out['kick'] = f'(uint32_t)(uint16_t){vi(is_)}'
        elif n in G.COND_BRANCH:
            reg = lambda r: '0' if r == 0 else 'bk' if r in self.backup_reads[pc] else f'i{r}'
            cond = {'IBEQ': f'== {reg(it)}', 'IBNE': f'!= {reg(it)}', 'IBLTZ': '< 0', 'IBGTZ': '> 0', 'IBLEZ': '<= 0',
                    'IBGEZ': '>= 0'}[n]
            e(f'    taken = {reg(is_)} {cond};')
        else:
            raise G.Unsupported(n)
        return out

    def _body(self, e, leader, exact):
        """Body of a block. The fast version tests its definitions and logs its stores (un, ua) so that they can be
        undone. Returns the number of logged stores."""
        stores = 0
        for pc in self.blocks[leader]:
            p = self.pairs[pc]
            e(f'    {{ // {pc:04x} {p.uname}{"xyzw"[p.ubc] if p.ubc is not None else ""} | {p.lname}')
            up = self._upper(e, pc, exact)
            for k in self.mac_copies.get(pc, ()):
                e(f'    fl.vis{k} = fl.mac;')
            low = self._lower(e, pc)
            if p.ibit:
                e(f'    s_i = vu1c::nrm({G.f32(struct.unpack("<f", p.lo.to_bytes(4, "little"))[0])}); vI = _mm_set1_ps(s_i);')
            needed = self.need_out(pc)
            tested = lambda half: [c for r, c, h in vf_defs(p) if h == half and (r, c) in needed]
            if 'vf' in low:
                r, m = low['vf'][0], act_mask(low['vf'][1])
                if r and m and not p.suppress_lower:
                    e(f'    v{r} = {merge(f"v{r}", "lv", m)};')
                    if not exact and not (p.lname == 'MOVE' and G.fs(p.lo) == 0):
                        emit_chk(e, f'v{r}', tested('L'))
            if 'store' in low:
                m = act_mask(low['store'])
                if m:
                    e('    float *const at = (float *)(data + sa);')
                    if not exact:
                        e(f'    const __m128 old = _mm_loadu_ps(at); un[{stores}] = old; ua[{stores}] = sa;')
                        stores += 1
                    e(f'    _mm_storeu_ps(at, {merge("_mm_loadu_ps(at)", "sv", m)});')
            if 'kick' in low:
                e(f'    kickAt = {low["kick"]}; kick = true; kickCyc = cyc - {self.kick_tail[leader]};')
            if up:
                target, r, m = up[0], up[1], act_mask(up[2])
                if target == 'acc':
                    e(f'    ac = {merge("ac", "u", m)};')
                elif r:
                    e(f'    v{r} = {merge(f"v{r}", "u", m)};')
                    if not exact and (is_fmac(p) or p.uname.startswith('FTOI')):
                        emit_chk(e, f'v{r}', tested('U'))
            if 'vi' in low:
                r, x = low['vi']
                if pc in self.backup_writers:
                    e(f'    bk = i{r};')
                e(f'    i{r} = (int16_t)({x});')
            e('    }')
        return stores

    def _written(self, leader):
        """Variables the block changes and its exact repetition could read."""
        v = set()
        for pc in self.blocks[leader]:
            p = self.pairs[pc]
            v |= {f'v{r}' for r, _, _ in vf_defs(p)}
            if is_fmac(p) and p.uu.acc_write:
                v.add('ac')
            if vi_def(p):
                v.add(f'i{vi_def(p)}')
            if pc in self.backup_writers:
                v.add('bk')
            if p.ibit:
                v |= {'s_i', 'vI'}
            if p.lname == 'DIV':
                v |= {'pq', 'pdi'}
            if p.lname == 'DIV' or uses_q(p):
                v |= {'s_q', 'vq', 's_status'}
            if p.lname in FCLIP_READERS:
                v.add('s_clip')
            if p.uname == 'CLIP':
                v.add('wclip')
            if p.lname in G.COND_BRANCH:
                v.add('taken')
            if pc in self.observable:
                v |= {'fl.mac', 'fl.cur'}
            v |= {f'fl.vis{k}' for k in self.mac_copies.get(pc, ())}
        return v

    def _overwritten_first(self, leader, x):
        """Is x written completely before the block reads it? Then it needs no saved copy."""
        if x[0] != 'v' or not x[1:].isdigit():
            return x == 'taken'
        reg, left = int(x[1:]), {0, 1, 2, 3}
        for pc in self.blocks[leader]:
            p = self.pairs[pc]
            read = {(r, c) for usage in (p.uu, p.lu) for r, lanes in usage.vf_read for c in comps(lanes)}
            read |= set(lanes_used_as_operand(p))
            if p.uname == 'CLIP':
                read |= {(G.fs(p.up), c) for c in range(4)} | {(G.ft(p.up), 3)}
            if p.lname in ('SQ', 'SQI', 'SQD', 'MOVE', 'MR32', 'MTIR', 'DIV'):
                read |= {(G.fs(p.lo), c) for c in range(4)}
            if p.lname == 'DIV':
                read |= {(G.ft(p.lo), c) for c in range(4)}
            if any(r == reg and c in left for r, c in read):
                return False
            left -= {c for r, c, _ in vf_defs(p) if r == reg}
            if not left:
                return True
        return False

    def _chk_live(self, e, pc):
        by_reg = collections.defaultdict(list)
        for r, c in sorted(self.need_vf[pc]):
            by_reg[r].append(c)
        for r, lanes in by_reg.items():
            emit_chk(e, f'v{r}', lanes)
        emit_chk(e, 'ac', sorted(self.need_acc[pc]))

    def _leave(self, e, leader, exact):
        """Control flow at the end of a block."""
        last = self.blocks[leader][-1]
        if last in self.schedule.end_delay:
            _, pend, q_pending, _ = self.decisions(last)[-1]
            commit = 'COMMITQ(); ' if q_pending else ''
            e(f'    end = cyc + {pend}; endPc = 0x{(last + 8) & 0x3FFF:04x}u; {commit}{"return kEnd" if exact else "goto L_END"};')
            return

        def go(target, taken):
            e('    {')
            if taken:
                e(f'    btgt = 0x{target:04x}u; bdel = 0u;')
            e(f'    cyc += {self.edge_cost[(last, target)]};')
            if target <= last:
                e(f'    if (cyc >= c.maxCycles) return {"kBudget" if exact else "vu1c::Budget"};')
            if not exact:
                e(f'    goto F_{target:04x}; }}')
                return
            e('    if (!force) { CHK0();')
            self._chk_live(e, target)
            if self.need_i[target]:
                e('    CHK(vI);')
            e(f'    if (!BAD()) return kFast | 0x{target:04x}u; }}')
            e(f'    return 0x{target:04x}u; }}')
        if last not in self.schedule.branch_of_delay:
            go(last + 8, False)
            return
        branch = self.pairs[self.schedule.branch_of_delay[last]]
        if branch.lname != 'B':
            e('    if (taken)')
        go(branch.target, True)
        if branch.lname != 'B':
            go(last + 8, False)

    def _emit_exact(self, e, state, vi_regs):
        """W versions: one function per block, over a copy of the state in memory."""
        e('struct Exact // W blocks: one function per block over the state in memory')
        e('{')
        e('    __m128 ' + ', '.join(x for x in state if x[0] == 'v' or x == 'ac') + ';')
        e('    int32_t ' + ', '.join([f'i{x}' for x in vi_regs] + ['bk']) + '; float s_q, pq, s_i; uint32_t pdi, s_status, s_clip, wclip, btgt, bdel, endPc, kickAt;')
        e(f'    uint64_t cyc, end, kickCyc; bool taken, kick, force; {self.ns}::Fl fl; uint8_t *data; uint32_t dmask;')
        e('    __m128 v0;')
        for leader in self.blocks:
            e(f'    uint32_t W_{leader:04x}(vu1c::Ctx &c);')
        e('    uint32_t run(vu1c::Ctx &c, uint32_t pc);')
        e('};')
        for leader in self.blocks:
            e(f'uint32_t Exact::W_{leader:04x}(vu1c::Ctx &c)')
            e('{')
            e(f'    (void)c; CNT({self.ns}::g_blkW); CNT(g_cW[{leader // 8}]);')
            self._body(e, leader, True)
            self._leave(e, leader, True)
            e('}')
        e('uint32_t Exact::run(vu1c::Ctx &c, uint32_t pc)')
        e('{')
        e('    do { switch (pc) {')
        for leader in self.blocks:
            e(f'    case 0x{leader:04x}u: pc = W_{leader:04x}(c); break;')
        e('    default: return kBudget; } } while (pc < kFast);')
        e('    return pc;')
        e('}')

    def _emit_fast_block(self, e, leader):
        e(f'F_{leader:04x}: {{ CNT({self.ns}::g_blkF); CNT(g_cF[{leader // 8}]);')
        body = G.Emitter()
        stores = self._body(body, leader, False)
        keep = sorted(x for x in self._written(leader) if not self._overwritten_first(leader, x))
        can_fail = any('CHK(' in x or 'rare |=' in x for x in body.lines)
        if can_fail:
            e('    CHK0(); int rare = 0; (void)rare;')
            for x in keep:
                e(f'    const {ctype(x)} {saved(x)} = {x};')
            if stores:
                e(f'    __m128 un[{stores}]; uint32_t ua[{stores}];')
        for x in body.lines:
            if can_fail or 'un[' not in x:  # a block that cannot fail needs no store log
                e(x)
        if can_fail:
            e(f'    if (BAD() | rare) {{ CNT({self.ns}::g_bad); CNT(g_cB[{leader // 8}]);')
            for i in reversed(range(stores)):
                e(f'        _mm_storeu_ps((float *)(data + ua[{i}]), un[{i}]);')
            for x in keep:
                e(f'        {x} = {saved(x)};')
            e(f'        next = 0x{leader:04x}u; goto L_EXACT; }}')
        self._leave(e, leader, False)
        e('    }')

    def generate(self):
        """Text of the translation unit."""
        e = G.Emitter()
        P, ns, name = self.pairs, self.ns, self.name
        vf_regs = {r for pc in self.live for u in (P[pc].uu, P[pc].lu) for r in [x[0] for x in u.vf_read] + [u.vf_write[0]]}
        vf_regs = sorted((vf_regs | {G.fs(P[pc].up) for pc in self.live if P[pc].uname == 'CLIP'}) - {0})
        vi_regs = {r for pc in self.live for r in [*P[pc].lu.vi_read, *P[pc].lu.vi_write, vi_def(P[pc])]}
        vi_regs = sorted(vi_regs - {0})
        # program state: locals in the fast code, members of Exact in the exact code
        state = [f'v{x}' for x in vf_regs] + ['ac', 'vq', 'vI'] + [f'i{x}' for x in vi_regs] + [
            'bk', 's_q', 'pq', 's_i', 'pdi', 's_status', 's_clip', 'wclip', 'btgt', 'bdel', 'endPc', 'kickAt', 'cyc',
            'end', 'kickCyc', 'taken', 'kick', 'fl']
        e('// Generated by tools/vu1_replay/fast/make_vu1_fast.py from game microcode. Do not commit.')
        e('#include "vu/ps2_vu1_native.h"')
        e('#include <cstdio>')
        # CNT marks the block counters, disabled: the report at exit only fills "calls" and "guard".
        # FORCE_W=1 sends every call through the exact path (testing).
        e('#define CNT(x) ((void)0)')
        e('#ifndef FORCE_W')
        e('#define FORCE_W 0')
        e('#endif')
        for line in PRELUDE.replace('@NS@', ns).splitlines():
            e(line)
        e('#define COMMITQ() do { s_q = pq; vq = _mm_set1_ps(pq); s_status = (s_status & 0xFCFu) | pdi | (pdi << 6); } while (0)')
        e('namespace {')
        e('enum : uint32_t { kFast = 0x10000u, kEnd = 0x20000u, kBudget = 0x40000u };')
        self._emit_exact(e, state, vi_regs)
        e('}')
        e(f'static int {name}_fast(vu1c::Ctx &c)')
        e('{')
        e('    VU1State &st = *c.st;')
        e('    const uint32_t entry = c.kind == 0 ? (c.startPC & 0x3FFFu) : st.pc;')
        e('    if (c.kind != 0 && (st.ebit || st.haltAfterDelaySlot || st.branchPending)) return vu1c::Precondition;')
        e(f'    const bool force = FORCE_W || (st.status & 0xC0u) != 0xC0u; ++{ns}::g_calls; {ns}::g_guard += force;')
        e('    const unsigned csr = _mm_getcsr(), csrW = (csr & ~0xE040u) | 0x6000u, csrF = csrW | 0x40u; // RTZ; F adds DAZ; never FTZ')
        e('    struct Restore { unsigned v; ~Restore() { _mm_setcsr(v); } } restore{csr};')
        e('    uint8_t *const data = c.data; const uint32_t dmask = c.dataSize - 1u;')
        e('    const __m128 v0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); (void)v0;')
        for r in vf_regs:
            e(f'    __m128 v{r} = _mm_loadu_ps(st.vf[{r}]);')
        for r in vi_regs:
            e(f'    int32_t i{r} = st.vi[{r}];')
        e('    __m128 ac = _mm_loadu_ps(st.acc); float s_q = st.q, pq = 0.0f, s_i = st.i; uint32_t pdi = 0, s_status = st.status;')
        e('    __m128 vq = _mm_set1_ps(s_q), vI = _mm_set1_ps(s_i); (void)vI;')
        e(f'    {ns}::Fl fl{{st.mac, st.status & 0xFu, 0u}};')
        e('    uint32_t s_clip = st.clip, wclip = st.clip, btgt = c.kind == 0 ? 0u : st.branchTarget, bdel = c.kind == 0 ? 0u : st.branchDelay, endPc = 0, kickAt = 0; int32_t bk = 0; (void)bk;')
        e('    uint64_t cyc = 0, end = 0, kickCyc = 0; bool taken = false, kick = false; (void)taken;')
        e('    uint32_t next = 0; Exact z;')
        e('    switch (entry)')
        e('    {')
        for _, pc in self.entries:
            e(f'    case 0x{pc:04x}u: {{ cyc = {self.edge_cost[(("in", pc), pc)]}; CHK0();')
            self._chk_live(e, pc)
            if self.need_i[pc]:
                e('        CHK(vI);')
            e(f'        if (force || BAD()) {{ next = 0x{pc:04x}u; goto L_EXACT; }} _mm_setcsr(csrF); goto F_{pc:04x}; }}')
        e('    default: return vu1c::UnsupportedEntry;')
        e('    }')
        for leader in self.blocks:
            self._emit_fast_block(e, leader)
        e('L_EXACT:')
        e('    {')
        e('        z.force = force; z.data = data; z.dmask = dmask; z.v0 = v0;')
        for x in state:
            e(f'        z.{x} = {x};')
        e('        _mm_setcsr(csrW); next = z.run(c, next); if (next == kBudget) return vu1c::Budget;')
        for x in state:
            e(f'        {x} = z.{x};')
        e('        if (next == kEnd) goto L_END;')
        e('        _mm_setcsr(csrF); switch (next & 0xFFFFu) {')
        for leader in self.blocks:
            e(f'        case 0x{leader:04x}u: goto F_{leader:04x};')
        e('        default: return vu1c::Budget; }')
        e('    }')
        e('L_END:')
        e('    {')
        for line in KICK.splitlines():
            e(line)
        for r in sorted({r for pc in self.live for r, _, _ in vf_defs(P[pc])}):
            e(f'        _mm_storeu_ps(st.vf[{r}], v{r});')
        for r in sorted({vi_def(P[pc]) for pc in self.live} - {0}):
            e(f'        st.vi[{r}] = i{r};')
        e('        _mm_storeu_ps(st.acc, ac); st.q = s_q; st.i = s_i; st.clip = wclip;')
        e('        st.mac = fl.mac; st.status = (s_status & 0xFF0u) | fl.cur | ((fl.st & 0xFu) << 6);')
        e('        st.branchTarget = btgt; st.branchDelay = bdel; st.branchPending = false; st.pc = endPc; st.ebit = false; st.haltAfterDelaySlot = false;')
        e('        st.cycles += end; return vu1c::Ok;')
        e('    }')
        e('}')
        e('')
        e(f'static const vu1c::Program {name}_programs[] = {{')
        for kind, pc in self.entries:
            e(f'    {{0x{self.hash:016x}ull, {kind}u, 0x{pc:04x}u, &{name}_fast}},')
        e('};')
        e(f'static const vu1c::Registrar {name}_registrar({name}_programs, {len(self.entries)});')
        report = ', '.join(f'(unsigned long long){ns}::{x}' for x in ('g_calls', 'g_guard', 'g_blkF', 'g_blkW', 'g_bad'))
        e(f'static struct VfReport_{self.tag} {{ ~VfReport_{self.tag}() {{ std::fprintf(stderr, "[VU1:fast {self.tag}] '
          f'calls=%llu guard=%llu F=%llu W=%llu bad=%llu\\n", {report}); }} }} g_vf_report;')
        return '\n'.join(e.lines) + '\n'
