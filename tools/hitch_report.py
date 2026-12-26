#!/usr/bin/env python3
"""Rank what caused the hitches in a CZ_HITCH_LOG recording (runtime/cpu/hitch_recorder.h).

WHY THIS EXISTS. The frame graph says WHEN a frame was late and nothing says WHY. The log
has, for every frame, the title's own timing of each of its subsystems; this finds the late
frames, compares each with the normal frames around it, and adds up which subsystem the
extra time went to, worst first.

TWO KINDS OF LATE, counted apart because they need different fixes:

  screen   a frame stayed on screen longer than its neighbours: what a player sees.
  game     the game's own main loop took longer than usual.

A screen hitch is matched with the late game frames that overlap the few frames before it, and
put in one of three groups:
  the game            a late game frame, late for its own reasons
  behind the renderer a late game frame that was late because it stood waiting for the Draw
                      Thread or the GPU. The game is the victim there, not the cause
  after the game      no late game frame: our renderer, the GPU, the display or the system
The other way round also happens: a late game frame the frame queue absorbed, never seen.
The match is by time only, so with several hitches close together it can pick the wrong one.

HOW A GAME HITCH IS SPLIT. The main thread was either
  working   it had the CPU: more to compute, or the same work on a slower core
  waiting   it was parked in one of the title's own waits (a job, a lock object, the GPU)
  stopped   neither: a file read, a page fault, a lock in our runtime, or the system ran
            something else. Where `working` could not be measured it counts as stopped,
            and the report says so. On Windows that is decided by the log itself: it
            holds two totals of the thread's CPU time, and both must agree.
`waiting` can be negative: a frame that had more to do waited less for the frame cap.
The extra time is also charged to the scope whose SELF time (without the scopes inside it)
grew most. "outside every scope" is main-thread time the title does not time.

A frame is late at 1.4 times the median of the 60 frames around it AND 5 ms over it. Loading
screens and menus are left out unless --all: a stall there is not what this looks for. So are
the ten frames after a change of state.

The scopes overlap our own costs: a scope that got slower may have been descheduled rather
than busy. Read the split before the name.

    python3 tools/hitch_report.py LOG [--all] [--list 20]
    python3 tools/hitch_report.py --selftest
"""
import argparse
import bisect
import collections
import statistics
import sys

RATIO, FLOOR_MS = 1.4, 5.0
HALF = 30                       # frames either side for the local median
SETTLE = 10                     # frames ignored after the engine changes state
LOOKBACK_FRAMES = 5             # a frame reaches the screen within this many frame times
LOST_MS = 100.0                 # the runtime stops waiting for a frame after this long
WAIT_KIND = {0: 'one object', 1: 'several objects', 2: 'a sleep', 3: 'the GPU fence'}
PLAY = {'InGame', 'InGameTut1', 'GameShow'}
RENDERER_WAIT = 'WaitForDraw(ms)'
RENDERER_WAITS = (RENDERER_WAIT, 'cz:wait until the renderer is idle')
FENCE = 3
OUTSIDE = 'outside every scope'
GAME, BEHIND, AFTER = 'the game', 'behind the renderer', 'after the game'

Frame = collections.namedtuple('Frame', 't n ms cpu wait longest kind state scopes')


def parse(lines):
    names, frames, shown, presents, lost = {}, [], [], [], []
    check = None
    for line in lines:
        kind, _, rest = line.rstrip('\n').partition(' ')
        try:
            if kind == 'N':
                i, unit, name = rest.split(' ', 2)
                names[int(i)] = (*name.split('|', 1), unit == 's')
            elif kind == 'F':
                c = rest.split(' ')
                scopes = {}
                for item in c[8:]:
                    i, ms, own, calls = item.split(':')
                    scopes[names[int(i)]] = (float(ms), float(own), int(calls))
                frames.append(Frame(float(c[0]), int(c[1]), *map(float, c[2:6]), int(c[6]),
                                    c[7], scopes))
            elif kind == 'D':
                shown.append(tuple(map(float, rest.split())))
            elif kind == 'C':
                check = tuple(map(float, rest.split()))[1:3]
            elif kind == 'X':
                lost.append(float(rest))
            elif kind == 'P':
                t, ms, draws = rest.split()
                presents.append((float(t), float(ms), int(draws)))
        except (ValueError, IndexError, KeyError, TypeError):
            continue                       # the last line of a killed run
    if check and not cpu_agrees(*check):
        print(f'WARNING the two measures of CPU time disagree ({check[0]:.0f} and {check[1]:.0f}'
              ' ms), so neither is used')
        frames = [f._replace(cpu=-1.0) for f in frames]
    return frames, bridge(shown, lost), presents


def cpu_agrees(cycles, coarse):
    """Within 10%, or within two steps of the coarse clock on a short run."""
    return abs(cycles - coarse) <= max(32.0, 0.1 * coarse)


def bridge(shown, lost):
    """Put back the stalls that left no D line. When the display takes over 100 ms the runtime
    gives up on that frame and measures the next interval from a later one, so the longest
    stalls would be the ones missing. The gap between the two known frames is their length."""
    out = list(shown)
    ends = [t for t, _ in shown]
    for i in {bisect.bisect_left(ends, t) for t in lost}:
        if 0 < i < len(shown):
            t, ms = shown[i]
            gap = t - ms - ends[i - 1]
            if gap >= LOST_MS:
                out.append((t - ms, gap))
    return sorted(out)


def medians(values):
    return [statistics.median(values[max(0, i - HALF):i + HALF + 1])
            for i in range(len(values))]


def late(ms, mid):
    return ms > mid * RATIO and ms > mid + FLOOR_MS


def is_scope(key):
    return key[2]


def stopped(f):
    return max(0.0, f.ms - max(0.0, f.cpu) - f.wait)


def behind_renderer(f, split, grew):
    """Was this frame late because the game stood waiting for the Draw Thread or the GPU?"""
    return split['waiting'] > max(split['working'], split['stopped']) and (
        grew[0][0] in RENDERER_WAITS or f.kind == FENCE)


def playing(frames, everything):
    """Indices worth judging: in play, and settled since the last change of state."""
    out, since = set(), 0
    for i, f in enumerate(frames):
        since = 0 if i and f.state != frames[i - 1].state else since + 1
        if everything or (f.state in PLAY and since > SETTLE):
            out.add(i)
    return out


def explain(frames, i, main):
    """The extra time of late frame i, against the median of the on-time frames around it."""
    f = frames[i]
    mid = statistics.median(g.ms for g in frames[max(0, i - HALF):i + HALF + 1])
    around = [g for g in frames[max(0, i - HALF):i + HALF + 1]
              if g is not f and not late(g.ms, mid)]
    med = lambda get: statistics.median(map(get, around)) if around else 0.0
    extra = f.ms - med(lambda g: g.ms)
    split = {'working': max(0.0, f.cpu - med(lambda g: g.cpu)) if f.cpu >= 0 else 0.0,
             'waiting': f.wait - med(lambda g: g.wait),
             'stopped': max(0.0, stopped(f) - med(stopped))}

    def outside(g):
        return g.ms - sum(v[1] for k, v in g.scopes.items() if k[0] == main and is_scope(k))

    grew = {OUTSIDE: outside(f) - med(outside)}
    for k, v in f.scopes.items():
        if k[0] == main and is_scope(k):
            grew[k[1]] = v[1] - med(lambda g: g.scopes.get(k, (0, 0, 0))[1])
    return extra, split, sorted(grew.items(), key=lambda kv: -kv[1])


def analyse(frames, shown, presents, everything=False):
    # The Main Thread is the one that times the game's update.
    main = next((k[0] for f in frames for k in f.scopes if k[1] == 'Update(ms)'), None)
    if not frames or main is None:
        sys.exit('no game frames with the title\'s timings in this log')
    ok = playing(frames, everything)
    mids = medians([f.ms for f in frames])
    game = [i for i, f in enumerate(frames) if i in ok and late(f.ms, mids[i])]
    found = [(i, *explain(frames, i, main)) for i in game]

    source = 'display'
    if len(shown) < len(frames) // 4:       # no present_wait: the present calls stand in
        source, shown = 'present calls', [(t, ms) for t, ms, _ in presents if ms >= 0]
    starts = [f.t - f.ms for f in frames]
    where = lambda t: max(0, bisect.bisect_right(starts, t) - 1)
    smid = medians([ms for _, ms in shown])
    screen = []
    for (t, ms), mid in zip(shown, smid):
        if where(t) in ok and late(ms, mid):
            near = [x for x in found if starts[x[0]] < t
                    and frames[x[0]].t > t - ms - LOOKBACK_FRAMES * mid]
            if not near:
                side = AFTER
            else:
                i, _, split, grew = max(near, key=lambda x: x[1])
                side = BEHIND if behind_renderer(frames[i], split, grew) else GAME
            screen.append((t, ms, ms - mid, side))
    return dict(main=main, ok=ok, frames=frames, found=found, screen=screen, source=source,
                shown=[ms for t, ms in shown if where(t) in ok])


def report(r, listing):
    frames, ok = r['frames'], r['ok']
    if not ok:
        print('no settled gameplay frames in this log (--all includes menus and loading)')
        return
    ms = sorted(frames[i].ms for i in ok)
    pct = lambda v, p: v[min(len(v) - 1, int(p * len(v)))]
    print(f'{len(ok)} gameplay frames, {sum(ms) / 1000:.0f} s')
    print(f'  game loop    median {pct(ms, .5):.1f}  p99 {pct(ms, .99):.1f}  worst {ms[-1]:.1f} ms')
    if r['shown']:
        s = sorted(r['shown'])
        print(f'  on screen    median {pct(s, .5):.1f}  p99 {pct(s, .99):.1f}  worst {s[-1]:.1f}'
              f' ms  ({r["source"]})')
    side = collections.Counter(x[3] for x in r['screen'])
    print(f'\nscreen hitches: {len(r["screen"])}   '
          + ', '.join(f'{k}: {side[k]}' for k in (GAME, BEHIND, AFTER)))
    print(f'game hitches:   {len(r["found"])}')
    if all(f.cpu < 0 for f in frames):
        print('  CPU time was not measured here: `work` is counted under `stop`')
    if r['found']:
        total = collections.defaultdict(lambda: [0, 0.0, 0.0, collections.Counter()])
        for _, extra, split, grew in r['found']:
            row = total[grew[0][0]]
            row[0] += 1
            row[1] += extra
            row[2] = max(row[2], extra)
            row[3].update({k: max(0.0, v) for k, v in split.items()})
        print('\n  count  extra ms  worst   work  wait  stop   the scope that grew most')
        for name, (n, extra, worst, split) in sorted(total.items(), key=lambda kv: -kv[1][1]):
            s = sum(split.values()) or 1
            print(f'  {n:5d} {extra:9.1f} {worst:6.1f}  ' + ' '.join(
                f'{100 * split[k] / s:4.0f}%' for k in ('working', 'waiting', 'stopped')) +
                f'   {name}')
    if listing and r['found']:
        print(f'\nworst {min(listing, len(r["found"]))}, in time order (seconds into the log)')
        for i, extra, split, grew in sorted(sorted(r['found'], key=lambda x: -x[1])[:listing]):
            f = frames[i]
            top = ', '.join(f'{n} +{v:.1f}' for n, v in grew[:3] if v > 0.5)
            wait = f'; longest wait {f.longest:.1f} on {WAIT_KIND.get(f.kind, "?")}' \
                if split['waiting'] > 1 else ''
            print(f'  {f.t / 1000:7.1f}s {f.ms:6.1f} ms  +{extra:.1f}  '
                  + ' '.join(f'{k} {v:+.1f}' for k, v in split.items() if abs(v) > 0.5)
                  + f'  |  {top}{wait}')
        if r['screen']:
            other = [x for x in r['screen'] if x[3] == AFTER]
            print('\nscreen hitches from after the game: ' + (', '.join(
                f'{t / 1000:.1f}s +{e:.0f}' for t, _, e, _ in other[:listing]) or 'none'))


def long_waits(lines, frames, ok):
    """{(what, callers): [ms, ...]} for the long waits inside the frames judged. A W line is
    written inside its frame, and a frame's time is its end."""
    ends, out = [f.t for f in frames], collections.defaultdict(list)
    for line in lines:
        if line.startswith('W ') and '|' in line:
            t, ms, rest = line[2:].rstrip('\n').split(' ', 2)
            if bisect.bisect_left(ends, float(t)) in ok:
                callers, name = rest.split('|', 1)
                out[name, callers].append(float(ms))
    return out


def report_waits(waits):
    if waits:
        print('\nwho asked for the long waits (innermost caller first)')
        for (name, callers), ms in sorted(waits.items(), key=lambda kv: -sum(kv[1])):
            print(f'  {len(ms):3d} x {statistics.median(ms):6.1f} ms  {name}\n        {callers}')


def selftest():
    """Synthetic 30 fps play with a planted hitch of every kind. Each has to be found, named
    and put on the right side. The last four are mistakes an earlier version made."""
    lines = ['N 0 s Main|Update(ms)', 'N 1 s Main|cAIManager::Update(ms)',
             'N 2 s Main|WaitForDraw(ms)', 'N 3 c Main|Zombie Count(num)',
             'N 4 s Main|BuildZombieUpdateList']
    t = 0.0
    for n in range(900):
        ms, cpu, wait, kind, state = 33.3, 10.0, 23.3, 0, 'InGame'
        upd, ai, draw, build = 3.0, 2.0, 23.3, 0.5
        shown, lag, lost = None, 60, False
        if n == 100:
            ms, cpu, ai = 73.3, 50.0, 42.0             # the AI had 40 ms more to compute
        if n == 200:
            ms, wait = 63.3, 53.3                      # waited, in no scope
        if n == 300:
            ms, upd = 58.3, 28.0                       # stopped inside Update
        if n == 350:
            shown = 66.6                               # only the screen was late
        if n == 450:
            ms, wait, draw = 113.3, 103.3, 103.3       # stood behind an 80 ms GPU stall
        if n == 550:
            ms, cpu, wait, draw, build = 55.0, 25.0, 0.0, 0.0, 45.5   # +15 CPU, 30 stopped
        if n == 650:
            ms, cpu, upd, lag = 93.3, 70.0, 63.0, -0.5     # shown just before the frame ended
        if n == 750:
            shown, lost = 180.0, True                  # over 100 ms: X and no D
        if n > 880:
            state, ms = 'Loading', 33.3 if n != 890 else 900.0
        t += ms
        lines.append(f'F {t:.3f} {n} {ms} {cpu} {wait} {wait} {kind} {state} '
                     f'0:{upd + ai + build}:{upd}:1 1:{ai}:{ai}:1 2:{draw}:{draw}:1 '
                     f'3:900:900:1 4:{build}:{build}:1')
        if lost:
            lines.append(f'X {t + lag + 50:.3f}')   # one thread waits, so in order
        else:
            lines.append(f'D {t + lag:.3f} {33.3 if n == 751 else shown or ms}')
        if lost:
            t += 180.0 - 33.3                          # the game itself is not timed here
    r = analyse(*parse(lines + ['F 12 torn']))
    got = [(r['frames'][i].n, grew[0][0], max(split, key=split.get))
           for i, _, split, grew in r['found']]
    want = [(100, 'cAIManager::Update(ms)', 'working'), (200, OUTSIDE, 'waiting'),
            (300, 'Update(ms)', 'stopped'), (450, RENDERER_WAIT, 'waiting'),
            (550, 'BuildZombieUpdateList', 'stopped'), (650, 'Update(ms)', 'working')]
    sides = [x[3] for x in r['screen']]
    want_sides = [GAME, GAME, GAME, AFTER, BEHIND, GAME, GAME, AFTER]
    bad = []
    if [cpu_agrees(9000, 9400), cpu_agrees(20, 0), cpu_agrees(9000, 4500)] != [True, True, False]:
        bad.append('the CPU cross-check')
    if any(f.cpu >= 0 for f in parse(lines + ['C 1 9000 4500'])[0]):
        bad.append('CPU figures kept although the cross-check failed')
    if got != want:
        bad.append(f'causes: got {got}, want {want}')
    w = long_waits(['W 66.5 20.0 AAAAAAAA<BBBBBBBB|cz:x', 'W 9999999 5 C|cz:x'], r['frames'],
                   set(range(5)))
    if w != {('cz:x', 'AAAAAAAA<BBBBBBBB'): [20.0]}:
        bad.append(f'long waits: got {dict(w)}')
    if sides != want_sides:
        bad.append(f'screen hitches: got {sides}, want {want_sides}')
    print('selftest: ' + ('; '.join(bad) or 'ok'))
    sys.exit(bool(bad))


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('log', nargs='?')
    ap.add_argument('--all', action='store_true', help='menus and loading too')
    ap.add_argument('--list', type=int, default=15, help='how many hitches to print one by one')
    ap.add_argument('--selftest', action='store_true')
    args = ap.parse_args()
    if args.selftest:
        selftest()
    if not args.log:
        ap.error('a log file is needed')
    with open(args.log, encoding='utf-8', errors='replace') as fh:
        lines = fh.readlines()
    result = analyse(*parse(lines), args.all)
    report(result, args.list)
    report_waits(long_waits(lines, result['frames'], set(result['ok'])))


if __name__ == '__main__':
    main()
