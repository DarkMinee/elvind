# Copyright The Elvind Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Domain substitution, as in ungoogled-chromium (utils/domain_substitution.py).

Rewrites the Google (and other tracking) domains in the Chromium sources, for
example google.com -> 9oo91e.qjz9zk: code that would still contact them then
asks for a name that does not exist, and block-trk-and-subdomains.patch stops
such requests before they leave. Web pages are not affected, only the
browser's own code.

Files listed in patches/domain-substitution-keep.list are left alone: they hold
the Google addresses Elvind keeps on purpose (Google search as a choice,
Chrome Web Store and extension updates, Widevine and the other component
updates, Safe Browsing).

The substitution is not idempotent (goo.gl -> goo.gl.qjz9zk matches again),
so the state file lists the files already substituted; only the others, and
those the caller restored from git in this run, are substituted.

Usage: substitute-domains.py SRC PATCHES_DIR STATE_FILE RESTORED_LIST
  RESTORED_LIST: file with the paths (relative to SRC) restored in this run.
  --revert SRC STATE_FILE: restore the substituted files and remove the state.
"""

import hashlib
import os
import re
import subprocess
import sys

ENCODINGS = ('UTF-8', 'ISO-8859-1')


def read_lines(path):
    # utf-8-sig: PowerShell 5 writes a byte order mark.
    with open(path, encoding='utf-8-sig') as f:
        return [l.strip() for l in f if l.strip() and not l.startswith('#')]


def git_checkout(src, paths):
    # Files of the main repository in batches; the others belong to
    # repositories nested in src (third_party/...), one by one.
    paths = sorted(paths)
    main = set()
    for i in range(0, len(paths), 100):
        out = subprocess.run(['git', '-C', src, 'ls-files', '--'] +
                             paths[i:i + 100],
                             check=True, capture_output=True, text=True)
        main.update(out.stdout.split('\n'))
    main_paths = [p for p in paths if p in main]
    for i in range(0, len(main_paths), 100):
        subprocess.run(['git', '-C', src, 'checkout', '--'] +
                       main_paths[i:i + 100], check=True)
    for p in paths:
        if p not in main:
            full = os.path.join(src, p)
            subprocess.run(['git', '-C', os.path.dirname(full), 'checkout', '--',
                            os.path.basename(full)], check=True)


def read_state(state_file):
    if not os.path.exists(state_file):
        return None, set()
    with open(state_file, encoding='utf-8') as f:
        lines = [l.rstrip('\n') for l in f]
    digest = lines[0][2:] if lines and lines[0].startswith('# ') else ''
    return digest, set(l for l in lines[1:] if l)


def write_state(state_file, digest, files):
    with open(state_file, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# ' + digest + '\n')
        for p in sorted(files):
            f.write(p + '\n')


def substitute(path, pairs):
    with open(path, 'rb') as f:
        raw = f.read()
    if not raw:
        return False
    for encoding in ENCODINGS:
        try:
            content = raw.decode(encoding)
            break
        except UnicodeDecodeError:
            continue
    else:
        raise UnicodeDecodeError(f'cannot decode {path}')
    count = 0
    for pattern, replacement in pairs:
        content, n = pattern.subn(replacement, content)
        count += n
    if not count:
        return False
    with open(path, 'wb') as f:
        f.write(content.encode(encoding))
    return True


def revert(src, state_file):
    _, files = read_state(state_file)
    existing = [p for p in files if os.path.exists(os.path.join(src, p))]
    if existing:
        print(f'Restoring {len(existing)} domain-substituted files...')
        git_checkout(src, existing)
    if os.path.exists(state_file):
        os.remove(state_file)


def main(argv):
    if argv[1:2] == ['--revert']:
        revert(argv[2], argv[3])
        return 0
    src, patches_dir, state_file, restored_list = argv[1:5]
    regex_file = os.path.join(patches_dir, 'ungoogled-chromium',
                              'domain_regex.list')
    list_file = os.path.join(patches_dir, 'ungoogled-chromium',
                             'domain_substitution.list')
    keep_file = os.path.join(patches_dir, 'domain-substitution-keep.list')

    # The keep list is not in the digest: files added to it are restored
    # below, one by one, instead of starting again (17,000 files to rebuild).
    digest = hashlib.sha256()
    for p in (regex_file, list_file):
        with open(p, 'rb') as f:
            # The same list with other line ends is not a new list.
            digest.update(f.read().replace(b'\r\n', b'\n'))
    digest = digest.hexdigest()

    old_digest, done = read_state(state_file)
    if old_digest is not None and old_digest != digest:
        # Rules or lists changed: start again from the original files.
        revert(src, state_file)
        done = set()
    restored = set(read_lines(restored_list)) if os.path.exists(
        restored_list) else set()
    done -= restored

    pairs = []
    for line in read_lines(regex_file):
        pattern, replacement = line.split('#', 1)
        pairs.append((re.compile(pattern), replacement))
    keep = set(read_lines(keep_file))
    newly_kept = sorted(done & keep)
    if newly_kept:
        print(f'Restoring {len(newly_kept)} files added to the keep list...')
        git_checkout(src, newly_kept)
        done -= keep

    changed = 0
    for rel in read_lines(list_file):
        if rel in keep or rel in done:
            continue
        path = os.path.join(src, rel)
        if not os.path.isfile(path):
            continue
        if substitute(path, pairs):
            done.add(rel)
            changed += 1
    write_state(state_file, digest, done)
    print(f'Domain substitution: {changed} files rewritten, '
          f'{len(done)} substituted in all, {len(keep)} kept.')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
