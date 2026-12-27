#!/usr/bin/env python3
"""Usage: file_times.py {save|restore} {list} {folder}...

A fresh clone gives every file the current time, so a build that continues
from the files of a previous one would compile everything again. "save" writes
the hashes and times of all files in the folders to {list}. "restore" gives the
files that are still the same their saved times back, and the current time to
all others, so that only the changed files look changed.
"""
import hashlib, json, os, sys, time
from concurrent.futures import ThreadPoolExecutor

SKIP = {'.git', 'out'}

def files(folders):
    for folder in folders:
        for path, names, found in os.walk(folder):
            names[:] = [name for name in names if name not in SKIP]
            for name in found:
                full = os.path.join(path, name)
                if not os.path.islink(full):
                    yield full.replace(os.sep, '/')

def digest(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()

def main():
    if len(sys.argv) < 4 or sys.argv[1] not in ('save', 'restore'):
        sys.exit(__doc__)
    action, listing, folders = sys.argv[1], sys.argv[2], sys.argv[3:]
    paths = sorted(files(folders))
    with ThreadPoolExecutor() as pool:
        hashes = dict(zip(paths, pool.map(digest, paths)))

    if action == 'save':
        result = {path: [value, os.stat(path).st_mtime_ns]
            for path, value in hashes.items()}
        with open(listing, 'w', encoding='utf-8') as f:
            json.dump(result, f)
        print(f'Saved the times of {len(result)} files.')
        return

    with open(listing, encoding='utf-8') as f:
        saved = json.load(f)
    now = time.time_ns()
    changed = []
    for path, value in hashes.items():
        known, modified = saved.get(path, (None, now))
        if known != value:
            changed.append(path)
            modified = now
        os.utime(path, ns=(modified, modified))
    removed = len(saved.keys() - hashes.keys())
    print(f'{len(paths)} files, {len(changed)} new or changed, {removed} removed.')
    for path in changed[:100]:
        print('  ' + path)

if __name__ == '__main__':
    main()
