#!/usr/bin/env python3
"""Check pspoke-patches/ before a PR: every patch must apply after the ones before it.

Catches, without the pspoke tree (no network, a second):
  - a file created by two patches (git am stops with "already exists in index", as 51aaceb's 0346 did with 0345's files)
  - a patch that changes or deletes a file no earlier patch created (only for files under scripts/ss3ds_hooks.d/, which the
    port's patches add themselves; other files come from pspoke)
  - a patch file left at the top of the tree by a patch (a stray git format-patch output swept into a commit)
Run: python3 tools/check_patches.py   (exit 1 and one line per problem)
For the real thing, apply them all: bash scripts/bootstrap.sh with SS3DS_PSPOKE_DIR pointing at a scratch clone.
"""
import glob
import os
import re
import sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
patches = sorted(glob.glob(os.path.join(root, 'pspoke-patches', '*.patch')))
created = {}
problems = []
for p in patches:
    name = os.path.basename(p)
    lines = open(p, encoding='utf-8', errors='replace').read().split('\n')
    i = 0
    while i < len(lines):
        m = re.match(r'^diff --git a/(\S+) b/(\S+)$', lines[i])
        if not m:
            i += 1
            continue
        path = m.group(2)
        hdr = []
        j = i + 1
        while j < len(lines) and not lines[j].startswith(('--- ', 'diff --git', 'GIT binary patch', 'Binary files')):
            hdr.append(lines[j])
            j += 1
        new = any(h.startswith('new file mode') for h in hdr)
        gone = any(h.startswith('deleted file mode') for h in hdr)
        if new:
            if path in created:
                problems.append('%s: creates %s, which %s already created (git am would stop: already exists in index)' % (name, path, created[path]))
            else:
                created[path] = name
        elif gone:
            created.pop(path, None)
        elif path.startswith('scripts/ss3ds_hooks.d/') and path not in created:
            problems.append('%s: changes %s, which no earlier patch created' % (name, path))
        i = j
for path, name in sorted(created.items()):
    if path.endswith('.patch') and '/' not in path:
        problems.append('%s: adds a patch file %s at the top of the tree that no later patch removes (a stray format-patch output?)' % (name, path))
for line in problems:
    print(line)
print('%d patches checked, %d problem(s)' % (len(patches), len(problems)))
sys.exit(1 if problems else 0)
