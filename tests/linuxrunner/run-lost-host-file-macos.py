#!/usr/bin/env python3
"""Host files without a record, as left by an app that was killed while it created them.

The guest must be able to use their names again and remove their directory, and
files that do have a record must never be removed.
usage: run-lost-host-file-macos.py --ish build/host/ish --rootfs <fakefs directory>
"""
import argparse, os, pathlib, shutil, subprocess, sys, tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--ish', required=True)
parser.add_argument('--rootfs', required=True, help='fakefs directory; the test works on a copy')
args = parser.parse_args()

def guest(root, script):
    run = subprocess.run([args.ish, '-f', str(root), '/bin/sh', '-c', script], capture_output=True, text=True, errors='replace', timeout=90)
    return [line[6:] for line in run.stdout.splitlines() if line.startswith('CHECK ')]

with tempfile.TemporaryDirectory(dir=pathlib.Path(args.rootfs).parent) as temporary:
    root = pathlib.Path(temporary) / 'root'
    subprocess.run(['cp', '-cR', args.rootfs, str(root)], check=True)
    assert guest(root, 'mkdir -p /tmp/lost/deep /tmp/lost/keep && echo real > /tmp/lost/keep/foo && echo CHECK ready') == ['ready']
    host = root / 'data/tmp/lost'
    for name in ('create', 'exclusive', 'directory', 'symlink', 'link', 'fifo', 'deep/hidden', 'keep/hidden'):
        (host / name).write_text('lost')
    (host / 'deep/hidden-directory').mkdir()
    insensitive = (host / 'keep/FOO').exists()
    results = guest(root, r'''cd /tmp/lost
check() { if eval "$2"; then echo "CHECK ok $1"; else echo "CHECK FAILED $1"; fi; }
check create '(echo new > create) && [ "$(cat create)" = new ]'
check exclusive '(set -C; echo new > exclusive) && [ "$(cat exclusive)" = new ]'
check directory 'mkdir directory && [ -d directory ]'
check symlink 'ln -s create symlink && [ "$(cat symlink)" = new ]'
check link 'ln create link && [ "$(cat link)" = new ]'
check fifo 'mkfifo fifo && [ -p fifo ]'
check remove 'rmdir deep && [ ! -e deep ]'
check nonempty '! rmdir keep 2>/dev/null && [ "$(cat keep/foo)" = real ]'
(echo other > keep/FOO) 2>/dev/null
check similar-name '[ "$(cat keep/foo)" = real ]'
check existing '! (set -C; echo x > keep/foo) 2>/dev/null && [ "$(cat keep/foo)" = real ]'
''')
    print('\n'.join(results), f'\nhost names ignore case: {insensitive}')
    hidden_kept = (host / 'keep/hidden').exists()
    print('ok' if hidden_kept else 'FAILED', 'a directory that is not empty keeps its host files')
    if len(results) != 10 or any('FAILED' in line for line in results) or not hidden_kept:
        sys.exit('FAIL')
print('PASS')
