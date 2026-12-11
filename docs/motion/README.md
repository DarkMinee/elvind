# Motion previews

`preview.html` is the interactive page David used to choose Elvind's
animations (ADR 10). Open it in any browser; it needs no server and loads
nothing from the network.

- The list on the right is in four parts: **Approvate** (the chosen
  animation of each component, the reference for the implementation),
  **Da decidere** (empty when this was saved), **Lasciate standard** and
  **Altre prove** (rejected ideas, kept only for comparison).
- Click an entry to play it. **Rallentatore ×4** plays everything four
  times slower.
- Each entry's id (for example `nt-fuoco`) is the one ADR 10 cites. For
  permission requests, `perm-completa` is the reference: its description
  lists every rule.

The page is a mock-up in HTML and the Web Animations API, not Elvind's
code: timings and curves carry over through the tokens in ADR 10, the
drawing does not.
