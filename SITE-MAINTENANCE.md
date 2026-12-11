# YAFX website maintenance

The website is served from the existing `docs/` directory and published to the separate `gh-pages` branch with the firmware packages. Product pages are static HTML; shared styling is in `yafx.css`. The original USB installer is now at `install.html`, with its protocol modules and firmware manifest path unchanged. Existing firmware identifiers, preset formats and update mechanisms are unaffected.

The guides use the local vendored Showdown renderer to display canonical Markdown at `guide.html?doc=FILENAME#heading`. Keep Markdown as the single source of truth. No CDN is required. For GitHub links use repository Markdown paths; for public site navigation use the formatted guide URL. Check anchors when editing headings. The renderer disallows active HTML elements and unsafe URL protocols.

## Release and publish

The homepage reads the deployed manifest; the comparison and catalogue have a labelled baseline (the current version; `tests/test_version_sync.mjs` checks it). Review them for new releases. Do not change firmware version or tag solely for a site update.

Preview locally with `python3 -m http.server 8765 --directory docs` and open http://localhost:8765/. The actual USB installer requires packages from `make package` and Chrome/Edge. `make serve` continues to open the installer directly.

The existing Windows publishing script copies the docs tree and generated firmware packages onto gh-pages. For a website-only update, prefer copying the approved source docs onto a checkout of gh-pages while retaining its existing firmware directory, reviewing the diff and publishing a normal commit. Never overwrite existing binaries with a website-only update.

Before deploying: check desktop and mobile layouts, formatted guide tables and anchors, all navigation, the manifest/downloads and simulated installer regression tests. Run `make test` for the established suite. No audio demo files are bundled by this rebrand; add real, level-matched dry/wet examples once recorded.
