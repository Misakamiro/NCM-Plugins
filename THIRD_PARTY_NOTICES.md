# Third-Party Notices

This project is distributed under GPL-3.0-or-later. It contains or derives from
the following third-party components.

## BetterNCM v2 / chromatic

- Source: https://github.com/std-microblock/chromatic (branch `v2`, archived BetterNCM code)
- Author: MicroBlock and contributors
- License: GPL-3.0-or-later
- Used for: the CEF 91 hook design and reference implementation
  (`cef_browser_host_create_browser_sync`, `cef_register_scheme_handler_factory`,
  `CefLoadHandler::on_load_start` wrapping, Detours usage).
- The plugin manager, plugin market, HTTP API, auto-update and BetterNCM UI are
  **not** included in this project.

## CEF 91 headers (BetterNCM/libcef)

- Source: https://github.com/BetterNCM/libcef (commit `615be4a613a63225aade97ba287cb3f343bff797`)
- Upstream: Chromium Embedded Framework, https://bitbucket.org/chromiumembedded/cef
- License: BSD 3-Clause (see the copyright headers in `third_party/libcef/include`)
- Used for: C API struct definitions only. The build does not link `libcef.lib`;
  all CEF calls go through Detours trampolines or vtable pointers.

## Microsoft Detours

- Source: https://github.com/microsoft/Detours
- License: MIT
- Used for: attaching the CEF export hooks at runtime.

## Apple Music-like Lyrics for BetterNCM

- Source: https://github.com/amll-dev/applemusic-like-lyrics/tree/2aec9287e96ad880812de7c21d09152496e102e6/packages/bncm
- Original authors: Steve-xmh and the AMLL contributors. Version 3.1.0.
- License at the pinned revision: GNU GPL v3, reproduced in `third_party/amll-3.1.0/LICENSE`.
- Original unmodified package: `Apple.Music-like.lyrics.plugin`, SHA-256
  `A6788460DBEA35C7910584DD0148E547D09014C279822C4A82C7D662F0982B0D`.
- Integration changes (2026-12-12): `build/pack-web.ps1` adapts startup, playback,
  cover clicks, metadata, time seeking and the TTML endpoint at build time.
  `web/plugin-ui.js` supplies host APIs and mounts the original settings view.
  The upstream plugin marketplace and standalone dependency plugins are not bundled.
- Optional per-track TTML: https://github.com/amll-dev/amll-ttml-db . No lyrics
  database or song recordings are redistributed in the release.

## Windows system DLL

`winmm_orig.dll` is copied from `%SystemRoot%\System32\WINMM.dll` by the installer
at install time. It is not redistributed in this repository or release archive.
It exists only so the local `WINMM.dll` proxy can forward the original system
WINMM exports.

## Lucide

The embedded controls use SVG paths from lucide-static 0.468.0. See web/Lucide-LICENSE.txt in the source archive or Lucide-LICENSE.txt in the release archive.

## Trademarks

NetEase Cloud Music is a product of NetEase. This project is unofficial and is
not affiliated with or endorsed by NetEase.
