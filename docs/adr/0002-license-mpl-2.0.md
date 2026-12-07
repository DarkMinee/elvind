# 2. License Elvind under MPL-2.0 and keep the repository public

- Status: accepted
- Date: 2026-12-07

## Decision

Elvind's own code is licensed under the Mozilla Public License 2.0, the same
license as Brave and Firefox. The repository is public from day one.

## Why

- A browser sees passwords, history and payments: open code lets anyone verify
  what it does, which builds trust in a new browser.
- MPL-2.0 requires that changes to our files stay open, while still allowing
  the code to be combined with code under other licenses.
- Public repositories get free GitHub Actions minutes on standard runners.

## Consequences

- Code can be reused from ungoogled-chromium (BSD-3-Clause) and Brave (MPL-2.0).
- Helium browser is GPL-3.0: we take ideas from it, not code, or Elvind would
  have to become GPL-3.0.
- Signing keys, API keys and credentials never enter the repository; they live
  in GitHub Secrets.
