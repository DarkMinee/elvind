#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Checks that the motion tokens (ADR 10) are the same in C++ and in the pages
of the browser: browser/motion/motion_tokens.h and the elvind_motion.ts that
patches/elvind/motion-webui-tokens.patch adds to Chromium. Run by the CI."""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / 'browser' / 'motion' / 'motion_tokens.h'
PATCH = ROOT / 'patches' / 'elvind' / 'motion-webui-tokens.patch'


def header_tokens(text):
    tokens = {}
    for name, ms in re.findall(
            r'constexpr base::TimeDelta (k\w+) = base::Milliseconds\((\d+)\)',
            text):
        tokens[name] = float(ms)
    for name, values in re.findall(r'constexpr Curve (k\w+) = \{([^}]*)\}',
                                   text):
        tokens[name] = tuple(float(v) for v in values.split(','))
    for name, argb in re.findall(r'constexpr uint32_t (k\w+) = 0x([0-9A-Fa-f]{8})',
                                 text):
        tokens[name] = argb[2:].upper()
    return tokens


def webui_tokens(text):
    added = '\n'.join(line[1:] for line in text.splitlines()
                      if line.startswith('+') and not line.startswith('+++'))
    tokens = {}
    for name, value in re.findall(
            r'export const (k\w+): number = ([\d.]+);', added):
        tokens[name] = float(value)
    for name, value in re.findall(
            r"export const (k\w+): string = '([^']*)';", added):
        curve = re.fullmatch(r'cubic-bezier\(([^)]*)\)', value)
        if curve:
            tokens[name] = tuple(float(v) for v in curve.group(1).split(','))
        elif value.startswith('#'):
            tokens[name] = value[1:].upper()
    return tokens


def main():
    native = header_tokens(HEADER.read_text(encoding='utf-8'))
    web = webui_tokens(PATCH.read_text(encoding='utf-8'))
    errors = []
    for name, value in sorted(native.items()):
        if name not in web:
            errors.append(f'{name} is in motion_tokens.h but not in '
                          'elvind_motion.ts')
        elif web[name] != value:
            errors.append(f'{name}: {value} in motion_tokens.h, {web[name]} '
                          'in elvind_motion.ts')
    if not native or not web:
        errors.append('no tokens found: has the format changed?')
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        return 1
    print(f'{len(native)} motion tokens agree.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
