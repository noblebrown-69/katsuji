# Katsuji v0.2 Architecture

Katsuji is designed around three principles: **native Qt6 speed** (no WebEngine, no Electron), **WYSIWYG typographic fidelity** (what you compose on the page is what embeds into PDF), and **zero-bloat interop** (native C++17 + zlib).

## Module Layout

| Module | Responsibility |
|---|---|
| `src/theme.*` | Press studio themes: Katsuji Dark (obsidian + warm brass), Katsuji Light, Monastery Parchment. |
| `src/page_layout.*` | `PageLayout` value type: paper size presets (US Letter, A4, 6×9, 5×8), margins in inches/pt, running header/footer templates (`{page}`, `{pages}`), and Page Setup dialog. |
| `src/font_picker.*` | `FontPicker` toolbar widget: `QFontDatabase`-backed family combo with custom `QStyledItemDelegate` rendering every family in its own typeface, pinned favorites, recent families, style/weight/italic selector, exact point-size control, and a typography popover for line leading, paragraph spacing before/after, letter spacing, and kerning/ligatures. |
| `src/style_manager.*` | Named paragraph/character styles (`Body`, `Title`, `Heading 1–3`, `Blockquote`, `Code`), heading outline extraction, and one-click Table of Contents generation. |
| `src/outline_panel.*` | Collapsible Heading Outline dock widget with click-to-jump and Insert TOC button. |
| `src/table_ops.*` | Insert Table dialog (rows × cols, header shading, border width) and table editing operations (add/delete row/col, merge selected cells, border/shading). |
| `src/find_replace.*` | Fast incremental Find and single-pass Replace All bar (wrapped in a single `QTextCursor::beginEditBlock()` so one Undo reverts the entire Replace All). |
| `src/autosave.*` | Atomic document writes (`fsync` + `rename`) and debounced/periodic autosave + untitled crash-recovery snapshots. |
| `src/spell_checker.*` | Native Hunspell C-API spellchecker with bundled `en_US` dictionary lookup, portable user dictionary, and non-destructive span scanning. |
| `src/ruler_widget.*` | Theme-aware 1:1 horizontal ruler with draggable first-line/left/right indent markers and interactive tab stops. |
| `src/document_view.*` | Paginated ink-on-paper `QTextEdit` canvas with live page-break painting, running header/footer preview, footnote insertion, inline image insertion with width scaling, and live word/char/page metrics. |
| `src/zip_min.*` | Minimal zlib-backed ZIP archive reader and writer (Store + Deflate) used by OOXML `.docx` import/export without external libzip dependencies. |
| `src/doc_io.*` | Document interop for `.katsuji`/`.html`, `.md`, `.odt` (`QTextDocumentWriter` + XML reader), `.docx` (native OOXML), and ink-on-paper `.pdf` (`QPdfWriter` with 1:1 font embedding and painted headers/footers/page numbers). |
| `src/main_window.*` | Top-level `QMainWindow` coordinating menus, toolbars, portable `Docs/` directory discovery, and status bar. |
| `src/self_test.*` | Headless `--self-test` verification suite validating layout, typography, styles, outline, tables, single-pass Replace All, undo/redo, and round-trip `.odt`/`.docx`/`.md`/`.pdf` exports. |
