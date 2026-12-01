# LibrePad

Ultra-lightweight, zero-bloat plain-text and Markdown editor built with **Rust** (`librepad-core`) and **Qt6 Widgets** (`librepad-qt` via `cxx`).

## Philosophy
- **Zero Bloat:** No telemetry, no cloud sync, no accounts, no embedded web engine.
- **Fast & Light:** Native `QPlainTextEdit` viewport rendering + Rust `BufReader`/`BufWriter` I/O + `regex-lite` search engine.
- **Cross-Platform:** Native builds for Linux and Windows.

## MVP Features
- **Multi-Tab Interface:** Closable, draggable tabs, middle-click close, unsaved `*` indicators, save confirmation prompts (`Ctrl+T`/`Ctrl+N`, `Ctrl+W`, `Ctrl+Tab` / `Ctrl+Shift+Tab`).
- **Dark & Light Themes:** Native system color scheme detection (live updates) + manual `System` / `Dark` / `Light` toggle (`Ctrl+Shift+T`) with a low-contrast, eye-friendly dark palette.
- **Essential File Operations:** Non-blocking async/buffered Open (`Ctrl+O`), atomic Save (`Ctrl+S`), Save As (`Ctrl+Shift+S`), drag-and-drop file loading, UTF-8 / UTF-8 BOM & LF / CRLF preservation.
- **Fast Search & Replace:** Non-blocking inline bar (`Ctrl+F` / `Ctrl+H`) with case sensitivity (`Aa`), regex (`.*`) with capture group expansion (`$1`), match counter, `F3` / `Shift+F3` navigation, and single-undo-step `Replace All`.
- **Editor Essentials:** Dynamic line-number gutter, current-line highlight, word wrap toggle (`Alt+Z`), zoom (`Ctrl++`, `Ctrl+-`, `Ctrl+0`, `Ctrl+Wheel`), lightweight per-line Markdown highlighting (for `.md` files <= 1 MiB), status bar (`Ln/Col`, character count, clickable Encoding, EOL, Theme), and optional tab session persistence.

## Project Layout
```text
LibrePad/
├── Cargo.toml                 # Cargo workspace + release size/speed profile
├── BUILD.md                   # Windows & Linux build and optimization guide
├── crates/
│   ├── librepad-core/         # Pure Rust core: buffered I/O, search/regex, session JSON
│   └── librepad-qt/           # Qt6 Widgets UI + cxx bridge + build.rs (auto Qt6/moc discovery)
└── .github/workflows/ci.yml   # Linux & Windows CI build + unit tests
```

## Quick Start
See [BUILD.md](BUILD.md) for full Linux and Windows prerequisites and release optimization instructions.

```bash
cargo test --workspace
cargo build --release
./target/release/librepad
```
