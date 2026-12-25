#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Makes the patches with the texts of Elvind's settings (ADR 17).

browser/settings/strings.txt holds one text per line, in English and in the
five translations. From it and from a Chromium tree with the other patches
already applied, which is only read, this writes:
  - patches/elvind/settings-page-strings.patch and one -<language>.patch each;
  - browser/settings/settings_page_strings.inc, the list for the C++ code.
A text that Chromium already has, word for word in every language, is reused.
The others have a meaning of their own, because the same English word can need
different translations ("Blocked": Bloccato, Bloccati).

Usage: make-settings-strings.py <chromium/src> [another copy of the text files]
"""
import difflib
import html
import os
import re
import sys

LANGUAGES = ['it', 'es', 'fr', 'de', 'pt-BR']
GRDP = 'chrome/app/settings_strings.grdp'
XTB = 'chrome/app/resources/generated_resources_%s.xtb'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(path):
    with open(path, encoding='utf-8', newline='') as f:
        return f.read()


def write(path, text):
    with open(os.path.join(ROOT, path), 'w', encoding='utf-8',
              newline='\n') as f:
        f.write(text)


def write_patch(name, why, path, old, new):
    diff = difflib.unified_diff(
        old.splitlines(True), new.splitlines(True), 'a/' + path, 'b/' + path)
    write('patches/elvind/%s.patch' % name,
          '%s\n\ndiff --git a/%s b/%s\n%s' % (why, path, path, ''.join(diff)))


def load_table():
    rows = []
    for line in read(os.path.join(
            ROOT, 'browser', 'settings', 'strings.txt')).splitlines():
        if not line or line.startswith('#'):
            continue
        name, *texts = line.split('|')
        assert len(texts) == 6 and all(texts), line
        # A French quotation mark never stays alone at the end of a line.
        texts[3] = re.sub(r'« ', '«\u00a0', re.sub(r' ([»:%])', '\u00a0\\1',
                                                   texts[3]))
        rows.append((name, texts))
    names = [name for name, _ in rows]
    assert len(set(names)) == len(names), 'the same name twice'
    return rows


def constant(name):
    return 'IDS_ELVIND_SET_' + re.sub(
        r'(?<=[a-z0-9])(?=[A-Z])', '_', name).upper()


def main():
    src = sys.argv[1]
    # Where the texts are read, if not there: another copy of the same files.
    texts = sys.argv[2] if len(sys.argv) > 2 else src
    sys.dont_write_bytecode = True
    sys.path.insert(0, os.path.join(src, 'tools', 'grit'))
    from grit.extern import tclib

    grdp = read(os.path.join(texts, GRDP))
    assert 'IDS_ELVIND_' in grdp and 'IDS_ELVIND_SET_' not in grdp, (
        'the texts need all the patches before these, and not these')
    xtb = {l: read(os.path.join(texts, XTB % l)) for l in LANGUAGES}
    existing = {l: dict(re.findall(
        r'<translation id="(\d+)">(.*?)</translation>', xtb[l], re.S))
        for l in LANGUAGES}

    # What Chromium has already, outside the parts of one platform.
    plain = re.sub(r'<if .*?</if>', '', grdp, flags=re.S)
    known = {}
    for ids, attributes, text in re.findall(
            r'<message name="(IDS_\w+)"([^>]*)>(.*?)</message>', plain, re.S):
        text = html.unescape(text.strip())
        if 'meaning=' not in attributes and '<' not in text:
            known.setdefault(text, ids)

    messages, translations, listed = [], {l: [] for l in LANGUAGES}, []
    for name, (english, *others) in load_table():
        reused = known.get(english)
        key = tclib.GenerateMessageId(english)
        if reused and all(html.unescape(existing[l].get(key, '')) == text
                          for l, text in zip(LANGUAGES, others)):
            listed.append((name, reused))
            continue
        ids = constant(name)
        words = re.sub(r'(?<!^)(?=[A-Z])', ' ', name)
        meaning = 'Elvind settings: ' + words
        listed.append((name, ids))
        escaped = html.escape(english, quote=False)
        shown = escaped.replace(
            '$1', '<ph name="COUNT">$1<ex>2</ex></ph>')
        messages.append(
            '    <message name="%s" desc="Settings of Elvind: %s" '
            'meaning="%s">\n      %s\n    </message>\n' %
            (ids, words, meaning, shown))
        key = tclib.GenerateMessageId(english.replace('$1', 'COUNT'), meaning)
        for language, text in zip(LANGUAGES, others):
            translations[language].append(
                '<translation id="%s">%s</translation>\n' % (
                    key, html.escape(text, quote=False).replace(
                        '$1', '<ph name="COUNT" />')))

    opening = re.search(r'<grit-part>\r?\n', grdp).end()
    write_patch(
        'settings-page-strings',
        'Elvind (ADR 17): texts of the new settings. Made by\n'
        'scripts/make-settings-strings.py from browser/settings/strings.txt.',
        GRDP, grdp, grdp[:opening] +
        '    <!-- Elvind: the settings, arranged again (ADR 17). -->\n' +
        ''.join(messages) + grdp[opening:])
    for language in LANGUAGES:
        old = xtb[language]
        start = re.search(r'<translationbundle[^>]*>\n', old).end()
        write_patch(
            'settings-page-strings-' + language,
            'Elvind (ADR 17): translations (%s) of the new settings. Made by\n'
            'scripts/make-settings-strings.py from '
            'browser/settings/strings.txt.' % language, XTB % language, old,
            old[:start] + ''.join(translations[language]) + old[start:])
    write('browser/settings/settings_page_strings.inc',
          '// Made by scripts/make-settings-strings.py: do not edit.\n' +
          ''.join('{"elvindSet%s", %s},\n' % pair for pair in listed))
    print('%d texts, %d of them already in Chromium' %
          (len(listed), len(listed) - len(messages)))


if __name__ == '__main__':
    main()
