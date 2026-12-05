#!/usr/bin/env python3
"""What of our code the tests run: the coverage build's counts (-DDOM_COVERAGE=ON, build-cov),
summed up by gcov after the runs (tests/game/coverage_round.sh).

  coverage_report.py BUILD [--unreached] [--file SUBSTR]
    per source file: functions run / all, lines run / all; with --unreached every function
    that never ran (file:line name), for the files matching SUBSTR if given
"""
import glob, json, os, subprocess, sys

build = sys.argv[1]
show = '--unreached' in sys.argv
only = sys.argv[sys.argv.index('--file') + 1] if '--file' in sys.argv else None
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
files = {}
for gcda in sorted(glob.glob(os.path.join(build, '**', '*.gcda'), recursive=True)):
    gcda = os.path.abspath(gcda)
    out = subprocess.run(['gcov', '--json-format', '--stdout', gcda], capture_output=True, text=True,
                         cwd=os.path.dirname(gcda)).stdout
    for line in out.splitlines():
        if not line.startswith('{'):
            continue
        for f in json.loads(line).get('files', []):
            path = os.path.relpath(os.path.abspath(os.path.join(os.path.dirname(gcda), f['file'])), root) \
                if not os.path.isabs(f['file']) else os.path.relpath(f['file'], root)
            if not path.startswith('src/') or path.startswith('src/platform') or path.startswith('src/common'):
                continue
            e = files.setdefault(path, {'fn': {}, 'lines': {}})
            for fn in f.get('functions', []):
                k = (fn['name'], fn['start_line'])
                e['fn'][k] = e['fn'].get(k, 0) + fn['execution_count']
            for ln in f.get('lines', []):
                e['lines'][ln['line_number']] = e['lines'].get(ln['line_number'], 0) + ln['count']

tf = tr = tl = tlr = 0
rows = []
for path in sorted(files):
    if only and only not in path:
        continue
    e = files[path]
    nf, nr = len(e['fn']), sum(1 for v in e['fn'].values() if v)
    nl, nlr = len(e['lines']), sum(1 for v in e['lines'].values() if v)
    tf, tr, tl, tlr = tf + nf, tr + nr, tl + nl, tlr + nlr
    rows.append((path, nr, nf, nlr, nl))
    if show:
        for (name, line), v in sorted(e['fn'].items(), key=lambda x: x[0][1]):
            if not v:
                print(f'{path}:{line} {name}')
if not show:
    for path, nr, nf, nlr, nl in rows:
        print(f'{path:40} functions {nr:4}/{nf:<4} lines {100 * nlr / max(nl, 1):5.1f}%')
print(f'all: functions {tr}/{tf} ({100 * tr / max(tf, 1):.1f}%), lines {tlr}/{tl} ({100 * tlr / max(tl, 1):.1f}%)',
      file=sys.stderr)
