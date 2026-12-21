# Katsuji (活字)

**Katsuji** (*movable type*) is a lean, native Qt6 C++ word processor for Linux—positioned between minimalist distraction-free editors and heavy office suites.

It ships as a single fast binary or portable AppImage that runs straight out of a synced folder (such as Dropbox), keeping a portable `Docs/` directory beside the executable.

## Features (v0.2)

- **WYSIWYG Typography First:** Live-rendered font picker (each family drawn in its own typeface), pinned favorites & recent fonts, real style/weight/italic variant selector, exact point-size control, line leading, paragraph spacing before/after, letter spacing, kerning/ligatures toggle, and 1:1 font embedding on PDF export.
- **Paginated Ink-on-Paper Canvas:** Crisp white page sheets on a refined press studio desk (**Katsuji Dark**, **Katsuji Light**, and **Monastery Parchment** themes), US Letter / A4 / 6×9 / 5×8 presets, custom margins, explicit page breaks, running headers & footers with `{page}` / `{pages}` numbering, and footnotes.
- **Structure & Rich Elements:** Named paragraph & character styles (`Body`, `Title`, `Heading 1–3`, `Blockquote`, `Code`), collapsible Heading Outline sidebar, one-click Table of Contents insertion, native tables (insert, add/delete rows & columns, merge, borders, cell shading), inline images with clean width scaling, and single-pass Replace All.
- **Autosave & Crash Recovery:** Debounced silent atomic autosave (Dropbox-safe temp-write + `fsync` + rename), untitled crash-recovery snapshots with startup restore prompt, and `File → Autosave` toggle.
- **Live Spellcheck:** Native Hunspell `en_US` spellcheck (bundled inside the AppImage) with non-destructive crimson wavy underlines, right-click spelling suggestions, and portable custom dictionary (`Docs/.katsuji-dict.txt`).
- **Interactive Horizontal Ruler:** Theme-aware 1:1 page ruler with draggable first-line, left/hanging, and right indent markers plus click-to-add / drag-to-move / drag-off-to-remove tab stops.
- **Clean Interop:** Open & Save `.katsuji`/`.html`, `.md` (Markdown), `.odt` (OpenDocument), `.docx` (native C++ OOXML zip reader/writer), and print-ready `.pdf`.

## Building on Linux

Requires Qt6 (`Core`, `Gui`, `Widgets`, `PrintSupport`, `Xml`), `zlib`, `libhunspell-dev`, CMake 3.16+, and a C++17 compiler.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
QT_QPA_PLATFORM=offscreen ./build/katsuji --self-test
```

## Packaging as AppImage

```bash
./packaging/build-appimage.sh
QT_QPA_PLATFORM=offscreen ./Katsuji.AppImage --appimage-extract-and-run --self-test
```

## License

MIT License — see [LICENSE](LICENSE).
