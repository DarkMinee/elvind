# patches/

Minimal changes to Chromium files, one patch per Chromium file, grouped by
origin (for example `elvind/`, `ungoogled-chromium/`). Each patch must explain
why it exists. Fewer and smaller patches mean less work every time Chromium
releases a new version (about every four weeks).

How it works:

- `series` lists the patches in the order they are applied.
- Each patch starts with a few lines saying why it exists, then the
  `git diff` of one Chromium file. `git apply` ignores the text before the
  diff.
- `scripts/apply-patches.ps1` applies them to `chromium/src`, together with
  the icons (`branding/chromium-files.txt`) and the product name in the
  string files (`branding/rebrand.py`).

To change a patch: run `apply-patches.ps1`, edit the file in `chromium/src`,
then save its diff over the patch (`git -C <src> diff -- <file>`), keeping the
explanation at the top.
