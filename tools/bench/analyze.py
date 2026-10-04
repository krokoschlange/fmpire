import subprocess, sys, collections, re
exe, path = sys.argv[1], sys.argv[2]
top = int(sys.argv[3]) if len(sys.argv) > 3 else 25
samples = [[int(x, 16) for x in l.split()] for l in open(path) if l.strip()]
addrs = set()
for s in samples:
    for i, a in enumerate(s):
        addrs.add(a if i == 0 else a - 1)
addrs = sorted(addrs)
res = {}
# addr2line -i prints, per address, pairs of (function, file:line) innermost first; separate with a marker
proc = subprocess.run(['addr2line', '-f', '-i', '-C', '-p', '-e', exe] + [hex(a) for a in addrs],
                      capture_output=True, text=True)
# -p output: "func at file:line" ; inlined frames on following lines starting with " (inlined by)"
cur = None
out = proc.stdout.splitlines()
idx = -1
for line in out:
    if line.startswith(' (inlined by) '):
        res[addrs[idx]].append(line[len(' (inlined by) '):])
    else:
        idx += 1
        res[addrs[idx]] = [line]
def split(frame):
    m = re.match(r'(.*) at (.*?):(\d+)(?: \(discriminator \d+\))?$', frame)
    if m:
        return m.group(1), m.group(2).split('/')[-1], int(m.group(3))
    m = re.match(r'(.*) at (.*)$', frame)
    if m: return m.group(1), m.group(2), 0
    return frame, '?', 0
def short(name):
    name = name.replace('(anonymous namespace)::', 'anon::')
    name = re.sub(r'\(.*$', '', name)
    name = name.replace('fmpire::', '')
    return name[:70]
total = len(samples)
self_inl = collections.Counter(); self_real = collections.Counter(); self_line = collections.Counter()
incl = collections.Counter()
for s in samples:
    fr = [split(f) for f in res[s[0]]]
    self_inl[short(fr[0][0])] += 1
    self_real[short(fr[-1][0])] += 1
    self_line[f'{short(fr[0][0])} @ {fr[0][1]}:{fr[0][2]}'] += 1
    seen = set()
    for i, a in enumerate(s):
        key = a if i == 0 else a - 1
        for f in res[key]:
            n = short(split(f)[0])
            if n not in seen:
                seen.add(n); incl[n] += 1
def show(title, c, n=top):
    print(f'\n== {title} (of {total} samples)')
    for k, v in c.most_common(n):
        print(f'{100.0*v/total:6.2f}%  {k}')
show('self time by innermost (inlined) function', self_inl)
show('self time by real (outermost) function', self_real, 15)
show('self time by source line', self_line, 30)
show('inclusive (any frame in the stack)', incl, 30)
