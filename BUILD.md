# Building & Optimizing LibrePad

LibrePad uses a **Cargo workspace** separating the pure-Rust core (`crates/librepad-core`) from the Qt6 Widgets UI shell (`crates/librepad-qt`) bridged via `cxx`.

## 1. Prerequisites

### Linux (Debian / Ubuntu)
```bash
sudo apt update
sudo apt install -y build-essential pkg-config qt6-base-dev qt6-base-dev-tools
```

### Linux (Arch)
```bash
sudo pacman -S --needed base-devel pkgconf qt6-base
```

### Linux (Fedora)
```bash
sudo dnf install -y gcc-c++ pkgconf-pkg-config qt6-qtbase-devel
```

### Windows (MSVC + Qt6)
1. Install **Visual Studio 2022** (or Build Tools) with **Desktop development with C++**.
2. Install **Rust** (`x86_64-pc-windows-msvc`) via `rustup`.
3. Install **Qt 6** (`6.5+` recommended for automatic Windows dark-mode detection) via the official Qt installer or `aqtinstall`:
   ```powershell
   pip install aqtinstall
   aqt install-qt windows desktop 6.8.1 win64_msvc2022_64 -O C:\Qt
   ```
4. Set `QT_DIR` and add Qt's `bin` directory to `PATH`:
   ```powershell
   $env:QT_DIR = "C:\Qt\6.8.1\msvc2022_64"
   $env:PATH = "$env:QT_DIR\bin;$env:PATH"
   ```

## 2. Build & Test

Run all Rust core unit tests and compile the desktop binary:
```bash
cargo test --workspace
cargo build --release
```

### Custom Qt Paths
If `qmake6` is not in `PATH`, `crates/librepad-qt/build.rs` honors:
- `QT_DIR` / `Qt6_DIR` (e.g. `/opt/Qt/6.8.1/gcc_64`)
- `QMAKE` (explicit path to `qmake6`)
- `QT_MOC` (explicit path to `moc`)

## 3. Windows Packaging (Optional Standalone Bundle)
To bundle Qt6 runtime DLLs alongside `librepad.exe` for redistribution:
```powershell
mkdir dist
copy target\release\librepad.exe dist\
windeployqt --release --no-translations --no-opengl-sw dist\librepad.exe
```

## 4. Release Optimization Profile
The workspace root `Cargo.toml` configures aggressive size and startup optimizations:
```toml
[profile.release]
opt-level = 3
lto = "thin"
codegen-units = 1
strip = "symbols"
panic = "abort"
```
- `lto = "thin"` + `codegen-units = 1` enables cross-crate inlining between `librepad-core` and `librepad` while keeping link times fast.
- `strip = "symbols"` drops debug symbol tables from the release binary.
- `panic = "abort"` removes unwinding metadata and shrinks binary footprint.
- `regex-lite` is used instead of full `regex` (no heavy Unicode tables or Aho-Corasick/DFA bloat), keeping binary size and idle RAM minimal.
