"""Runs hostrun for several cases at once and puts their screenshots in one picture.

  runs.py OUTDIR  name|script|ENV=value ENV=value ...   (one argument for each case)

Each case gets OUTDIR/name with its log and shots; OUTDIR/name.png shows the shots, 3 in a row at half size.
Prints the log lines that matter. KEEP=1 plays on with the case's own save; CLEAN=1: no player."""
import os, sys, subprocess, re, glob, time, shutil

here = os.path.dirname(os.path.abspath(__file__))
out = sys.argv[1]
jobs = []
for case in sys.argv[2:]:
    name, script, env = (case.split('|') + ['', ''])[:3]
    d = os.path.join(out, name)
    os.makedirs(d, exist_ok=True)
    for f in glob.glob(d + '/shot_*.bmp'): os.remove(f)
    e = dict(os.environ, CF6_DATA=os.path.join(here, '../../Data'), CF6_SAVE_DIR=d, CF6_SEED='1')
    e.update(x.split('=', 1) for x in env.split())
    if not e.get('KEEP'):
        # a fresh player as sign-in made it (the case "base", run first), or none
        for f in os.listdir(d):
            if f != 'log': os.remove(os.path.join(d, f))
        base = os.path.join(out, 'base')
        if not e.get('CLEAN') and name != 'base' and os.path.isdir(base):
            for f in os.listdir(base):
                if f != 'log' and not f.startswith('shot_'): shutil.copy(os.path.join(base, f), d)
    jobs.append((name, d, script, e))
running, todo = [], list(jobs)
while todo or running:
    while todo and len(running) < 6:
        name, d, script, e = todo.pop(0)
        log = open(d + '/log', 'w')
        running.append((name, d, time.time(), subprocess.Popen([here + '/hostrun'] + ([script] if script else []), cwd=d, env=e, stdout=log, stderr=subprocess.STDOUT)))
    for r in list(running):
        name, d, t0, p = r
        if p.poll() is None and time.time() - t0 < 35: time.sleep(0.02); continue
        late = p.poll() is None
        if late: p.kill(); p.wait()
        running.remove(r)
        text = open(d + '/log', errors='replace').read()
        skip = re.compile(r'audio frames|work per frame|wrote shot|natives: \d+ archives|main thread|: \d+ instructions|mixer:|soundbank:|pictures, decoding')
        lines = [l for l in text.split('\n') if l.strip() and not skip.search(l)]
        seen = []
        for l in lines:
            if l not in seen: seen.append(l)
        print('== %s: %s, %.0f s' % (name, 'TOO SLOW' if late else 'exit %d' % p.returncode, time.time() - t0))
        print('\n'.join(x[:200] for x in seen[:int(os.environ.get('LINES', '25'))]))
        shots = sorted(glob.glob(d + '/shot_*.bmp'), key=lambda p: int(re.sub(r'\D', '', os.path.basename(p))))
        if shots: subprocess.run([sys.executable, here + '/sheet.py', os.path.join(out, name + '.png'), '3', '2'] + shots)
