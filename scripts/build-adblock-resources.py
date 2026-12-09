#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Builds the ad blocker resources (ADR 9) from a uBlock Origin source folder.

The scriptlets used by `##+js(...)` rules and the files used by `$redirect=`
rules are written as a JSON list in the format adblock-rust reads
(`Vec<Resource>`). uBlock's sources are only read as text, never run: the
scriptlet functions are cut out of src/js/resources/*.js, where uBlock
registers them with registerScriptlet(fn, {name, dependencies, ...}).

uBlock Origin is GPL-3.0: the output is a separate data file shipped next to
Elvind with uBlock's license, as Brave ships it.

Usage: build-adblock-resources.py <uBlock folder> <output.json>
"""

import base64
import json
import os
import re
import sys

IDENT = r'[A-Za-z_$][\w$]*'
# Characters after which a "/" starts a regular expression, not a division.
REGEX_PREFIX = set('(,=:[!&|?{};+-*%<>~^')


def skip_string(src, i):
    quote = src[i]
    i += 1
    while i < len(src):
        c = src[i]
        if c == '\\':
            i += 2
            continue
        if quote == '`' and src.startswith('${', i):
            i = match_brace(src, i + 1) + 1
            continue
        if c == quote:
            return i + 1
        i += 1
    raise ValueError('unterminated string')


def skip_regex(src, i):
    i += 1
    in_class = False
    while i < len(src):
        c = src[i]
        if c == '\\':
            i += 2
            continue
        if c == '[':
            in_class = True
        elif c == ']':
            in_class = False
        elif c == '/' and not in_class:
            i += 1
            while i < len(src) and (src[i].isalnum()):
                i += 1
            return i
        elif c == '\n':
            raise ValueError('unterminated regex')
        i += 1
    raise ValueError('unterminated regex')


def prev_significant(src, i):
    j = i - 1
    while j >= 0 and src[j] in ' \t\r\n':
        j -= 1
    if j < 0:
        return '', ''
    m = re.search(r'[\w$]+$', src[:j + 1])
    return src[j], (m.group(0) if m else '')


def match_brace(src, i):
    """Index of the bracket closing the one at src[i] ({, ( or [)."""
    pairs = {'{': '}', '(': ')', '[': ']'}
    stack = [pairs[src[i]]]
    i += 1
    while i < len(src):
        c = src[i]
        if src.startswith('//', i):
            i = src.index('\n', i)
            continue
        if src.startswith('/*', i):
            i = src.index('*/', i) + 2
            continue
        if c in '\'"`':
            i = skip_string(src, i)
            continue
        if c == '/':
            ch, word = prev_significant(src, i)
            if ch in REGEX_PREFIX or word in ('return', 'typeof', 'case', 'in',
                                              'of', 'void', 'delete', 'throw'):
                i = skip_regex(src, i)
                continue
        if c in pairs:
            stack.append(pairs[c])
        elif c in ')]}':
            if c != stack.pop():
                raise ValueError(f'unbalanced {c} at {i}')
            if not stack:
                return i
        i += 1
    raise ValueError('unbalanced brackets')


def find_declarations(sources):
    """Name -> source text of top-level `function X(` and `class X {`."""
    decls = {}
    pattern = re.compile(
        rf'^(?:export\s+)?((?:async\s+)?function\s*\*?\s*({IDENT})\s*\(|class\s+({IDENT})\b)',
        re.M)
    for src in sources:
        for m in pattern.finditer(src):
            name = m.group(2) or m.group(3)
            start = m.start(1)
            if m.group(2):
                params_end = match_brace(src, src.index('(', m.end(1) - 1))
                body = src.index('{', params_end)
            else:
                body = src.index('{', m.end(1))
            end = match_brace(src, body)
            decls[name] = src[start:end + 1]
    return decls


def parse_details(text):
    """The details object of a registration, from its source text."""
    def strings(field):
        m = re.search(rf'\b{field}\s*:\s*\[(.*?)\]', text, re.S)
        if not m:
            m1 = re.search(rf'\b{field}\s*:\s*(\'[^\']*\'|"[^"]*")', text)
            return [m1.group(1)[1:-1]] if m1 else []
        return [s[1:-1] for s in re.findall(r"'[^']*'|\"[^\"]*\"", m.group(1))]

    def idents(field):
        m = re.search(rf'\b{field}\s*:\s*\[(.*?)\]', text, re.S)
        if not m:
            return []
        items = []
        for item in m.group(1).split(','):
            item = item.strip()
            if item:
                items.append(item)
        return items

    name = re.search(r"\bname\s*:\s*'([^']+)'", text).group(1)
    fn = re.search(rf'\bfn\s*:\s*({IDENT})', text)
    return {
        'name': name,
        'aliases': strings('aliases'),
        'dependencies': idents('dependencies'),
        'requiresTrust': bool(re.search(r'\brequiresTrust\s*:\s*true', text)),
        'fn': fn.group(1) if fn else None,
    }


def build_scriptlets(ubo):
    res_dir = os.path.join(ubo, 'src', 'js', 'resources')
    files = sorted(f for f in os.listdir(res_dir) if f.endswith('.js'))
    sources = {}
    for f in files:
        with open(os.path.join(res_dir, f), encoding='utf-8') as fh:
            sources[f] = fh.read()
    # Code shared with uBlock's main code, imported from src/js.
    extra = []
    shared = sorted({m for src in sources.values()
                     for m in re.findall(r"from\s+'\.\./([\w.-]+\.js)'", src)})
    for rel in shared:
        with open(os.path.join(ubo, 'src', 'js', rel), encoding='utf-8') as fh:
            extra.append(fh.read())
    decls = find_declarations(list(sources.values()) + extra)

    registrations = []  # (function identifier, details)
    for src in sources.values():
        for m in re.finditer(rf'\bregisterScriptlet\(\s*({IDENT})\s*,\s*\{{', src):
            end = match_brace(src, m.end() - 1)
            registrations.append((m.group(1), parse_details(src[m.end() - 1:end + 1])))
        for m in re.finditer(r'\bbuiltinScriptlets\.push\(\s*\{', src):
            end = match_brace(src, m.end() - 1)
            details = parse_details(src[m.end() - 1:end + 1])
            registrations.append((details['fn'], details))

    by_ident = {ident: d['name'] for ident, d in registrations}
    resources = []
    for ident, d in registrations:
        if ident not in decls:
            raise SystemExit(f'{d["name"]}: no declaration for {ident}')
        code = decls[ident]
        deps = []
        for dep in d['dependencies']:
            if dep[0] in '\'"':
                deps.append(dep[1:-1])
            elif dep in by_ident:
                deps.append(by_ident[dep])
            else:
                raise SystemExit(f'{d["name"]}: unknown dependency {dep}')
        resource = {
            'name': d['name'],
            'aliases': d['aliases'],
            # adblock-rust injects only application/javascript resources;
            # fn/javascript is for the functions they depend on (*.fn).
            'kind': {'mime': 'fn/javascript' if d['name'].endswith('.fn')
                     else 'application/javascript'},
            'content': base64.b64encode(code.encode('utf-8')).decode('ascii'),
            'dependencies': deps,
        }
        if d['requiresTrust']:
            # Trusted scriptlets: only rules given this permission may use them.
            resource['permission'] = 1
        resources.append(resource)
    return resources


MIMES = {
    '.css': 'text/css', '.gif': 'image/gif', '.html': 'text/html',
    '.js': 'application/javascript', '.json': 'application/json',
    '.mp3': 'audio/mp3', '.mp4': 'video/mp4', '.png': 'image/png',
    '.txt': 'text/plain', '.xml': 'text/xml',
}


def build_redirects(ubo):
    with open(os.path.join(ubo, 'src', 'js', 'redirect-resources.js'),
              encoding='utf-8') as fh:
        src = fh.read()
    war = os.path.join(ubo, 'src', 'web_accessible_resources')
    resources = []
    for m in re.finditer(r"\[\s*'([^']+)'\s*,\s*\{", src):
        end = match_brace(src, m.end() - 1)
        props = src[m.end() - 1:end + 1]
        name = m.group(1)
        path = os.path.join(war, name)
        if not os.path.isfile(path):
            continue
        alias = re.search(r"\balias\s*:\s*(\[.*?\]|'[^']*')", props, re.S)
        aliases = re.findall(r"'([^']*)'", alias.group(1)) if alias else []
        with open(path, 'rb') as fh:
            content = fh.read()
        resources.append({
            'name': name,
            'aliases': aliases,
            'kind': {'mime': MIMES.get(os.path.splitext(name)[1],
                                       'application/octet-stream')},
            'content': base64.b64encode(content).decode('ascii'),
        })
    return resources


def main_with(ubo, out):
    resources = build_scriptlets(ubo) + build_redirects(ubo)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'w', encoding='utf-8', newline='\n') as fh:
        json.dump(resources, fh, separators=(',', ':'))
    print(f'{len(resources)} resources -> {out}')


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    main_with(*sys.argv[1:])


if __name__ == '__main__':
    main()
