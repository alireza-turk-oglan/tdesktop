#!/usr/bin/env python3
"""Usage: resolve_conflicts.py {tree} {file}...

Resolves the simple conflicts in {file}s of {tree}, a result of "git merge-tree"
with diff3 markers, and prints the new tree. Only lists are combined: #include
lines and names of source files in CMake. If any other conflict is left, prints
the files that have it and fails.
"""
import os
import re
import subprocess
import sys
import tempfile

CONFLICT = re.compile(
    rb'^<{7} [^\n]*\n(.*?)^\|{7}[^\n]*\n(.*?)^={7}\r?\n(.*?)^>{7} [^\n]*\n',
    re.M | re.S)
MARKER = re.compile(rb'^(<{7}|>{7}) ', re.M)
INCLUDE = re.compile(rb'\s*#include\s+["<][^">]+[">]\s*')
SOURCE = re.compile(rb'\s+[\w./-]+\.(cpp|h|mm|c|style)\s*')


def git(*args, data=None, env=None):
    return subprocess.run(
        ['git', *args], input=data, env=env, check=True,
        stdout=subprocess.PIPE).stdout


def combine(line, match):
    ours, base, theirs = (part.splitlines(True) for part in match.groups())
    if not all(line.fullmatch(entry) or not entry.strip()
               for entry in ours + base + theirs):
        return match.group(0)
    kept = [entry for entry in theirs if entry in ours or entry not in base]
    added = [entry for entry in ours
             if entry.strip() and entry not in base and entry not in theirs]
    return b''.join(kept + added)


def resolve(tree, path):
    cmake = path.endswith(('CMakeLists.txt', '.cmake'))
    line = SOURCE if cmake else INCLUDE
    try:
        content = git('cat-file', 'blob', f'{tree}:{path}')
    except subprocess.CalledProcessError:
        return None
    result, count = CONFLICT.subn(lambda m: combine(line, m), content)
    return result if count and not MARKER.search(result) else None


def main():
    tree, paths = sys.argv[1], sys.argv[2:]
    resolved = {path: resolve(tree, path) for path in paths}
    failed = [path for path in paths if resolved[path] is None]
    if failed or not paths:
        print('\n'.join(failed))
        return 1
    with tempfile.TemporaryDirectory() as folder:
        env = dict(os.environ, GIT_INDEX_FILE=os.path.join(folder, 'index'))
        git('read-tree', tree, env=env)
        for path, content in resolved.items():
            blob = git('hash-object', '-w', '--stdin', data=content)
            mode = git('ls-tree', tree, '--', path).split()[0].decode()
            info = f'{mode},{blob.decode().strip()},{path}'
            git('update-index', '--cacheinfo', info, env=env)
        print(git('write-tree', env=env).decode().strip())
    return 0


sys.exit(main())
