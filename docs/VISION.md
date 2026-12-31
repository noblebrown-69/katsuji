# Katsuji — Vision

**Katsuji** (活字, *movable type*) is a lean, native Qt6 C++17 word processor for Linux. It sits between Monastery (minimal) and LibreOffice Writer (heavy): a real paginated word processor with typographic care, in one portable AppImage that runs straight from a synced folder on any Linux machine.

## Goal
Make writing on a page feel calm, fast and beautiful. You open Katsuji, see a clean sheet of paper, and write. Formatting is WYSIWYG and predictable, and your words are never lost.

## Audience
Noble first: journals, essays, books and notes, often kept in a synced folder. Then anyone on Linux who wants a word processor lighter than LibreOffice and richer than a plain-text editor. Since 2026-12-31, the `katsuji_core` library is also the native editor engine inside **Shoin**, Noble's journal app. So Katsuji must be a good embeddable editor as well as a standalone app, and it must read and write Shoin's semantic HTML and Keep-style checklists without losing anything.

## Principles
1. **Lean.** Native Qt6 only: no WebEngine, no Electron. Fast startup, low memory, small binary.
2. **Beautiful by default.** A natural page view: white sheets on a quiet desk, light grey corner margin marks, 0.5-inch default margins, pretty B/I/U and alignment/justification buttons, a sculpted app icon. Katsuji Dark, Katsuji Light and Monastery Parchment themes.
3. **Typography first.** A WYSIWYG font picker, named styles, line and paragraph spacing, and PDF output that matches the page.
4. **Never lose data.** Atomic autosave, crash recovery, faithful round-trips through .html/.md/.odt/.docx, and lossless Shoin HTML (headings h1–h6, checklists, ledger attributes, links, images, tables, nbsp).
5. **Intuitive.** Standard shortcuts, discoverable menus, keyboard flow that never surprises. Google Docs, Pages and Google Keep are the feel benchmarks.
6. **Offline and portable.** Bundled Hunspell spellcheck, a portable Docs/ folder, and no network.

## Features in scope
WYSIWYG font picker; paginated layout and page setup; named styles and outline; tables; images; checklists; interactive ruler with indents and tab stops; find and replace; spellcheck; autosave and recovery; interop with .html/.md/.odt/.docx/.pdf; the embeddable `katsuji_core` editor widget.

## Non-goals
Real-time collaboration, cloud accounts, macros or scripting, mail merge, tracked changes, a plugin system, full Microsoft Word fidelity, mobile ports (for now), and feature parity with LibreOffice.

## Done for v1
- Every listed feature works and is discoverable, and the self-test and the Shoin round-trip harness pass.
- No known data-loss path in any supported format or in Shoin HTML.
- Startup under about 1 s, modest RSS, and typing that stays responsive in multi-megabyte documents.
- The look matches Noble's taste in every theme: page, margins, corner marks, toolbar icons, dialogs.
- Keyboard and mouse flows feel at least as smooth as Google Docs for everyday writing, and checklists feel like Google Keep.
- Packaged as one AppImage that runs on a clean Linux box.

