"""Abstract model of the VU1 pipeline scoreboard, resolved while generating code.

The state on entry to an instruction pair is relative to the current cycle:
  regs  ((resource, cycles left), ...) for the VF lanes and VI registers still in flight
  fdiv  None, or the cycles left until the pending Q result is ready
  clip  cycles left of every CLIP result not yet committed
  pend  cycles left until every write issued so far has finished
ACC has latency 1, so it is never in flight when the next pair starts.
"""
import collections

import gen_vu1c as G

FCLIP_READERS = ('FCAND', 'FCEQ', 'FCOR', 'FCGET')
INITIAL_STATE = ((), None, (), 0)
MAX_STATES = 400000


def reads(p):
    """Resources the pair waits for: ('f', register, lane), ('i', register), ('a', lane)."""
    terms = []
    for usage in (p.uu, p.lu):
        for reg, lanes in usage.vf_read:
            if reg:
                terms += [('f', reg, c) for c in G.comps(lanes)]
        terms += [('i', reg) for reg in sorted(usage.vi_read)]
        terms += [('a', c) for c in G.comps(usage.acc_read)]
    return list(dict.fromkeys(terms))


def writes(p):
    """Latency of every resource the pair writes."""
    lat = {}
    reg, lanes = p.lu.vf_write
    if reg and not p.suppress_lower:
        for c in G.comps(lanes):
            lat[('f', reg, c)] = p.lu.vf_latency or p.lu.latency
    reg, lanes = p.uu.vf_write
    if reg:
        for c in G.comps(lanes):
            lat[('f', reg, c)] = G.FMAC_LATENCY
    for reg in p.lu.vi_write:
        lat[('i', reg)] = p.lu.vi_latency or p.lu.latency
    for c in G.comps(p.uu.acc_write):
        lat[('a', c)] = 1
    return lat


def pending_latency(p):
    lat = [0]
    if (p.uname in G.FMAC_NAMES and G.dest(p.up)) or p.uname == 'CLIP':
        lat.append(G.FMAC_LATENCY)
    if p.lname == 'DIV':
        lat.append(7)
    if p.lname in ('SQ', 'SQI', 'SQD', 'ISW', 'ISWR'):
        lat.append(1)
    lat += writes(p).values()
    return max(lat)


def uses_q(p):
    return p.uname in G.FMAC_NAMES and G.split_fmac(p.uname)[1] == 'q' and G.dest(p.up) != 0


class Schedule:
    """Reachable pairs of `entries` [(kind, pc)] in `image`, and every scoreboard state they can see."""

    def __init__(self, image, entries):
        self.entries = entries
        self.pairs = {}
        for _, pc in entries:
            self.pairs.update(G.reachable(image, pc))
        self.branch_of_delay = {pc + 8: pc for pc, p in self.pairs.items() if p.is_branch}
        self.end_delay = {pc + 8 for pc, p in self.pairs.items() if p.ebit}
        self._reads = {pc: reads(p) for pc, p in self.pairs.items()}
        self._writes = {pc: writes(p) for pc, p in self.pairs.items()}
        self._pending = {pc: pending_latency(p) for pc, p in self.pairs.items()}

    def step(self, pc, state):
        """((stall cycles, *decisions), next state) of the pair at pc.

        Decisions, in order: does a Q reader commit the pending Q; does DIV commit a previous Q; how many CLIP
        results a clip-flag reader commits; ('end', pending cycles, Q pending, CLIP results pending)."""
        p = self.pairs[pc]
        regs, fdiv, clip, pend = state
        ready = dict(regs)
        stall = max([ready.get(t, 0) for t in self._reads[pc]] + [0])
        if p.lu.pipeline == 'fdiv' and fdiv is not None:
            stall = max(stall, fdiv)
        left = lambda x: x - stall if x > stall else 0
        ready = {k: left(v) for k, v in regs}
        clip = tuple(left(x) for x in clip)
        pend = left(pend)
        if fdiv is not None:
            fdiv = left(fdiv)
        out = [stall]
        if uses_q(p):
            commit = fdiv == 0
            out.append(commit)
            if commit:
                fdiv = None
        if p.uname == 'CLIP':
            clip = clip + (G.FMAC_LATENCY,)
        if p.lname == 'DIV':
            out.append(fdiv is not None)
            fdiv = 7
        if p.lname in FCLIP_READERS:
            out.append(sum(1 for x in clip if x == 0))
            clip = tuple(x for x in clip if x)
        ready.update(self._writes[pc])
        pend = max(pend, self._pending[pc])
        tick = lambda x: x - 1 if x > 0 else 0
        if pc in self.end_delay:
            out.append(('end', tick(pend), fdiv is not None, len(clip)))
        regs = tuple(sorted((k, v - 1) for k, v in ready.items() if v > 1))
        return tuple(out), (regs, None if fdiv is None else tick(fdiv), tuple(tick(x) for x in clip), tick(pend))

    def succs(self, pc):
        if pc in self.end_delay:
            return []
        if pc in self.branch_of_delay:
            b = self.pairs[self.branch_of_delay[pc]]
            return [b.target] if b.lname == 'B' else [b.target, pc + 8]
        return [pc + 8]

    def explore(self):
        """pc -> {state: ((stall, *decisions), next state)} for every state reachable from the entries."""
        states = collections.defaultdict(dict)
        work = [(pc, INITIAL_STATE) for _, pc in self.entries]
        total = 0
        while work:
            pc, state = work.pop()
            if state in states[pc]:
                continue
            states[pc][state] = self.step(pc, state)
            total += 1
            if total > MAX_STATES:
                raise G.Unsupported('too many scoreboard states')
            for t in self.succs(pc):
                work.append((t, states[pc][state][1]))
        return states
