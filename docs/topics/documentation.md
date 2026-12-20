# Documentation

These docs are built with Doxygen from Markdown pages and the code's own
comments, with every warning an error, and published to GitHub Pages by the
`Docs` workflow on every push to `main`.

```console
python3 vmxdeck.py --run docs        # build/docs/html/index.html
```

## Where Pages Live

- **Topics** are in `docs/topics/`.
- **Targets** are the `README.md` beside each one's code (`src/<target>/`,
  `apps/<app>/`, `tests/`), so GitHub shows them when browsing the folder.
- [`docs/navigation.dox`](../navigation.dox) puts both in the site's
  navigation, by page name: `topic_<file>` for a topic, `target_<folder>` for
  a target (`target_src_server`). A new page is added there too.
- **API reference** comes from the Doxygen comments in each library's public
  headers, grouped with `@defgroup` per library.
- The site's main page is [`docs/index.md`](../index.md); the
  [README](../../README.md) is for GitHub only.

Pages are plain GitHub Markdown, with links and image paths relative to the
page, so they read the same on GitHub and on the site. Tabs use
doxygen-awesome's tabs extension (`docs/theme/doxygen-awesome-tabs.js`): a
`<div class="tabbed"><ul>` whose `<li>` items each start with
`<b class="tab-title">`. Write the tabs' bodies in HTML (`<p>`, `<code>`,
`<img>` with a page-relative `src`, `<table>`), since Doxygen ends a
Markdown list item at an image or table; GitHub shows the tabs as a list of
titled sections (see [Hardware](hardware.md#wiring)). The documentation pipeline builds on
Embr's `embr.docs` tooling:

- [`tools/docs/md_filter.py`](../../tools/docs/md_filter.py) wraps Embr's
  `embr.docs.md_filter` to adapt Markdown for Doxygen (reducing image paths to
  filenames found in `IMAGE_PATH`, turning links outside the docs into GitHub
  links, and naming each page). Diagrams are Mermaid or Graphviz `@dot`.
- [`tools/docs/embr_tag.py`](../../tools/docs/embr_tag.py) generates
  `build/docs/embr.tag` from the pinned Embr checkout so Doxygen's `TAGFILES`
  cross-links Embr symbols directly to <https://kohsh.github.io/embr/>.
- [`tools/docs/generate_build_graph.py`](../../tools/docs/generate_build_graph.py)
  drives Embr's `embr.docs.build_graph` engine to render and overlap-check
  `docs/build_dependency_graph.svg`.
- [`tools/docs/generate_wiring.py`](../../tools/docs/generate_wiring.py)
  renders every board's wiring schematic (`docs/wiring_*.svg`) from the pins
  in its board package (the family's `board_config.c` and the board's
  `board_params.h`, read by `tools/board/board_pins.py`); rerun it when a
  board's pins change (`--check`, and `Tools.Boards`, fail on a stale SVG).
- [`tools/docs/check_site.py`](../../tools/docs/check_site.py) verifies that
  every expected topic, target, and API group HTML page was produced (run
  automatically by `vmxdeck.py --run docs` and CI).

## Demo Media

The README's GIFs are recorded from the real programs by the scripts in
[`tools/media/`](../../tools/media/README.md) and tracked in
`docs/.media-manifest.json`. The `Docs` workflow warns, without failing,
when code they show has changed since they were recorded.

```console
python3 vmxdeck.py --run check-media                         # are the GIFs stale?
python3 vmxdeck.py --run refresh-media                       # re-record them all
python3 tools/media/refresh_media.py --ack <demo|workbench|emulator>   # a change they don't show
```

The app screenshots are rendered by the apps themselves: `--snapshot <png>`
for the macOS and Windows apps, and `node tools/web/page_screenshot.mjs` for
the web mixer.
