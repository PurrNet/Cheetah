"""Cold purr unity on exported test inputs. Python 3 + psutil, no Unity launch."""
import argparse
import csv
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

import psutil


def stage(project, dest):
    for name in ('Assets', 'ProjectSettings', 'Packages', 'Library/Purr/csharp',
                 'Library/Purr/meshes', 'Library/Purr/animators', 'Library/Purr/models'):
        if (project / name).is_dir():
            shutil.copytree(project / name, dest / name, ignore=shutil.ignore_patterns('.purr'))
    (dest / 'Library/Purr').mkdir(exist_ok=True, parents=True)


def measure(args):
    args.work.mkdir(exist_ok=True, parents=True)
    dest = Path(tempfile.mkdtemp(dir=args.work, prefix='cold-'))
    stage(args.project, dest)
    command = [args.purr.resolve(), 'unity', 'Assets', '-o', 'Library/Purr', '--assets', 'Assets',
               '--dev', '--batch']
    env = dict(os.environ, PURR_HIDDEN='1', PURR_EXTERNAL_DIRS='')
    if args.jobs:
        env['PURR_JOBS'] = str(args.jobs)
    rows = []
    names = {}
    samples = []
    with (dest / 'build.log').open('wb') as log:
        start = time.perf_counter()
        with subprocess.Popen(command, cwd=dest, env=env, stdout=log, stderr=log,
                              creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)) as build:
            root = psutil.Process(build.pid)
            names[root.pid] = 'driver'
            while build.poll() is None:
                now = time.perf_counter()
                ms = round(1000 * (now - start))
                count = working = unique = commit = 0
                try:
                    children = root.children(recursive=True)
                except psutil.Error:
                    break
                for process in [root] + children:
                    try:
                        pid = process.pid
                        if pid not in names:
                            names[pid] = next((Path(a).name for a in process.cmdline()
                                               if a.endswith(('.c', '.cpp', '.h'))), process.name())
                        info = process.memory_full_info()
                    except (psutil.Error, PermissionError):
                        continue
                    private = getattr(info, 'private', None)
                    working += info.rss
                    unique += info.uss
                    commit += private or 0
                    count += 1
                    rows.append((ms, pid, names[pid], info.rss, info.uss, private))
                samples.append((ms, count, working, unique, commit))
                time.sleep(max(0, args.interval / 1000 - (time.perf_counter() - now)))
            build.wait()
        elapsed = time.perf_counter() - start
    if build.returncode:
        raise SystemExit((dest / 'build.log').read_text(errors='replace')[-1600:])
    with (dest / 'processes.csv').open('w', newline='') as f:
        csv.writer(f).writerows([('ms', 'pid', 'file', 'rss', 'uss', 'privateCommit'), *rows])
    if not samples:
        raise SystemExit('Build finished before a memory sample was available')
    metrics = ['RSS', 'unique']
    if os.name == 'nt':
        metrics.append('commit')
    peaks = [max(samples, key=lambda s: s[i]) for i in range(2, 2 + len(metrics))]
    print(f'{dest}  {elapsed:.3f}s  {len(samples)} samples  {len(names)-1} children  '
          + '  '.join(f'{name} {s[i]/2**20:.1f} MiB at {s[0]}ms ({s[1]} processes)'
                      for i, (name, s) in enumerate(zip(metrics, peaks), 2)), flush=True)
    for name in ('game-hash', 'schema.json', 'unity.json', 'schedule.json', 'objects.json'):
        file = Path('Library/Purr') / name
        if (args.project / file).is_file() and (args.project / file).read_bytes() != (dest / file).read_bytes():
            print(f'  changed {name} {hashlib.sha256((dest / file).read_bytes()).hexdigest()}')
    if args.detail:
        for ms in sorted({s[0] for s in peaks[:2]}):
            print(f'  at {ms}ms, {" / ".join(metrics)} (MiB)')
            for row in sorted((r for r in rows if r[0] == ms), key=lambda r: -r[4]):
                print('  %-28s' % row[2], *(f'{x/2**20:7.1f}' for x in row[3:3+len(metrics)]))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--purr', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--jobs', type=int)
    parser.add_argument('--interval', type=int, default=25)
    parser.add_argument('--detail', action='store_true')
    options = parser.parse_args()
    if options.interval < 1 or (options.jobs is not None and options.jobs < 1):
        parser.error('--jobs and --interval must be positive')
    measure(options)
