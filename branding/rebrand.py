#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Renames the product in Chromium's string files: "Chromium" and "Chrome"
-> "Elvind".

Usage: rebrand.py <chromium/src> [<list of changed files to write>]

Chromium's user-visible product name lives in chrome/app/chromium_strings.grd,
components/components_chromium_strings.grd and components/components_strings.grd
(English, with the .grdp parts it includes) and in one .xtb file per language. A plain search-and-replace is not
enough: each translation is matched to its English message by an id computed
from the English text, so changing the text changes the id and every
translation would be lost. This script changes the text, computes the old and
new ids with Chromium's own grit tool, and rewrites the ids in the .xtb files.

Kept as they are: "Chromium OS" / "ChromiumOS" (another product),
"The Chromium Authors" (copyright holder) and the link to the Chromium project
in the About page ("made possible by the Chromium open source project").

"Chrome" is renamed only in the texts people read (not in descriptions,
comments or examples for translators), and not where it names something of
Google's that is not Elvind: "Google Chrome" (the other browser, e.g. when
importing), the Chrome Web Store, ChromeOS, Chromebooks, Chromecast, Chrome
Enterprise, Chrome Remote Desktop, the Chrome Root Store and "Chrome for
Testing", "Chrome for iOS/Android".

Run it on an unmodified checkout: scripts/apply-patches.ps1 restores the files
before running it.
"""

import os
import re
import sys

GRDS = [
    'chrome/app/chromium_strings.grd',
    'chrome/app/generated_resources.grd',
    'components/components_chromium_strings.grd',
    # Shared with Chrome, but with "Chromium" in the texts of other builds: the
    # incognito page, the password and payment messages, the security warnings.
    'components/components_strings.grd',
    'extensions/strings/extensions_strings.grd',
    'ui/strings/ui_strings.grd',
]

NEW_NAME = 'Elvind'
# Whole word "Chromium", but not "Chromium OS", "ChromiumOS",
# "Chromium Authors", nor inside identifiers or paths.
# Also not the link to the Chromium project in the About page.
PATTERN = re.compile(r'(?<![\w/.\\-])(?<!source )Chromium'
                     r'(?![\w/-]| OS\b| Authors\b| open[ -]source)')
END_LINK_CHROMIUM = '<ph name="END_LINK_CHROMIUM"'
# Whole word "Chrome" in message texts, except Google's other products.
CHROME_PATTERN = re.compile(
    r'(?<![\w/.\\-])(?<!Google )Chrome'
    r'(?![\w/\'-]| ?OS\b| [Ww]eb [Ss]tore| Enterprise| Remote| Root'
    r'| for (?:Testing|iOS|Android)| per (?:iOS|Android)|book|cast)')
# Tags and comments: their text (attributes, descriptions) is left alone.
TAG = re.compile(r'(<!--.*?-->|<[^>]*>)', re.S)


def rename(text):
  """Renames the product in the text outside tags and comments."""
  out = []
  count = 0
  in_ex = False
  pieces = TAG.split(text)
  for i, piece in enumerate(pieces):
    if i % 2:
      if piece.startswith('<ex>'):
        in_ex = True
      elif piece.startswith('</ex>'):
        in_ex = False
      out.append(piece)
      continue
    if in_ex:
      out.append(piece)
      continue
    # The link text in "made possible by the <a>Chromium</a> open source
    # project" stays.
    kept = ''
    if (i + 1 < len(pieces) and pieces[i + 1].startswith(END_LINK_CHROMIUM)
        and piece.endswith('Chromium')):
      piece, kept = piece[:-len('Chromium')], 'Chromium'
    piece, n = PATTERN.subn(NEW_NAME, piece)
    count += n
    piece, n = CHROME_PATTERN.subn(NEW_NAME, piece)
    count += n
    out.append(piece + kept)
  return ''.join(out), count


def message_ids(grd_path):
  from grit import grd_reader
  from grit.node import message, misc
  # We read every message, whatever its <if> condition, so the build
  # variables those conditions use are not needed.
  misc.GritNode.ValidateUniqueIds = lambda self: None
  root = grd_reader.Parse(grd_path, dir=os.path.dirname(grd_path))
  return [
      node.GetCliques()[0].GetMessage().GetId()
      for node in root.Preorder()
      if isinstance(node, message.MessageNode)
  ]


def read(path):
  with open(path, encoding='utf-8', newline='') as f:
    return f.read()


def write(path, text):
  with open(path, 'w', encoding='utf-8', newline='') as f:
    f.write(text)


TRANSLATION = re.compile(r'[ \t]*<translation id="(\d+)"([^>]*)>.*?</translation>\r?\n?',
                         re.S)


def drop_duplicate_translations(text):
  """Keeps one translation per id: after renaming, two English messages that
  differed only by "Chrome" / "Chromium" can become the same message, and
  grit refuses two translations of one message."""
  seen = set()

  def keep_first(m):
    key = (m.group(1), m.group(2))
    if key in seen:
      return ''
    seen.add(key)
    return m.group(0)

  return TRANSLATION.sub(keep_first, text)


def rebrand_grd(src, grd_rel):
  grd = os.path.join(src, grd_rel)
  old_ids = message_ids(grd)
  # The .grd and the .grdp parts it includes.
  parts = re.findall(r'<part file="([^"]+)"', read(grd))
  files = [grd] + [os.path.join(os.path.dirname(grd), p) for p in parts]
  count = 0
  for path in files:
    new_text, n = rename(read(path))
    if n:
      write(path, new_text)
      count += n
  if count == 0:
    print(f'{grd_rel}: nothing to rename (already done?)')
    return []
  new_ids = message_ids(grd)
  if len(old_ids) != len(new_ids):
    raise SystemExit(f'{grd_rel}: message count changed, aborting')
  id_map = {o: n for o, n in zip(old_ids, new_ids) if o != n}
  print(f'{grd_rel}: {count} names, {len(id_map)} message ids changed')

  xtbs = [
      os.path.join(os.path.dirname(grd), p)
      for p in re.findall(r'<file path="([^"]+\.xtb)"', read(grd))
  ]
  id_re = re.compile(r'<translation id="(\d+)"')
  for xtb in xtbs:
    text = read(xtb)
    text = id_re.sub(
        lambda m: f'<translation id="{id_map.get(m.group(1), m.group(1))}"',
        text)
    text, _ = rename(text)
    text = drop_duplicate_translations(text)
    write(xtb, text)
  print(f'{grd_rel}: {len(xtbs)} translation files updated')
  return files + xtbs


def main():
  if len(sys.argv) not in (2, 3):
    raise SystemExit(__doc__)
  src = os.path.abspath(sys.argv[1])
  sys.path.insert(0, os.path.join(src, 'tools', 'grit'))
  changed = []
  for grd in GRDS:
    changed += rebrand_grd(src, grd)
  if len(sys.argv) == 3:
    with open(sys.argv[2], 'w', encoding='utf-8') as f:
      for path in changed:
        f.write(os.path.relpath(path, src).replace(os.sep, '/') + '\n')


if __name__ == '__main__':
  main()
