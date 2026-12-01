use std::env;
use std::path::{Path, PathBuf};
use std::process::Command;

struct QtConfig {
    include_dirs: Vec<PathBuf>,
    lib_dirs: Vec<PathBuf>,
    moc_bin: PathBuf,
}

fn run_qmake_query(qmake_bin: &str, prop: &str) -> Option<String> {
    let out = Command::new(qmake_bin).args(["-query", prop]).output().ok()?;
    if !out.status.success() {
        return None;
    }
    let val = String::from_utf8_lossy(&out.stdout).trim().to_owned();
    if val.is_empty() {
        None
    } else {
        Some(val)
    }
}

fn find_moc(qmake_bin: Option<&str>) -> Option<PathBuf> {
    if let Ok(explicit) = env::var("QT_MOC") {
        let p = PathBuf::from(explicit);
        if p.exists() {
            return Some(p);
        }
    }

    let exe_suffix = if cfg!(windows) { ".exe" } else { "" };
    let moc_name = format!("moc{exe_suffix}");

    if let Some(qmake) = qmake_bin {
        for prop in ["QT_HOST_LIBEXECS", "QT_INSTALL_LIBEXECS", "QT_HOST_BINS", "QT_INSTALL_BINS"] {
            if let Some(dir) = run_qmake_query(qmake, prop) {
                let candidate = PathBuf::from(&dir).join(&moc_name);
                if candidate.exists() {
                    return Some(candidate);
                }
            }
        }
    }

    if let Ok(qt_dir) = env::var("QT_DIR").or_else(|_| env::var("Qt6_DIR")) {
        let base = PathBuf::from(qt_dir);
        for rel in ["libexec", "bin", "../libexec", "../bin"] {
            let candidate = base.join(rel).join(&moc_name);
            if candidate.exists() {
                return Some(candidate);
            }
        }
    }

    for fallback in [
        "/usr/lib/qt6/libexec/moc",
        "/usr/lib/qt6/moc",
        "/usr/libexec/qt6/moc",
        "/data/data/com.termux/files/usr/lib/qt6/moc",
    ] {
        let p = PathBuf::from(fallback);
        if p.exists() {
            return Some(p);
        }
    }

    None
}

fn discover_qt() -> QtConfig {
    let exe_suffix = if cfg!(windows) { ".exe" } else { "" };

    let qmake_candidates: Vec<String> = {
        let mut list = Vec::new();
        if let Ok(v) = env::var("QMAKE") {
            list.push(v);
        }
        if let Ok(qt_dir) = env::var("QT_DIR").or_else(|_| env::var("Qt6_DIR")) {
            let p = PathBuf::from(&qt_dir);
            list.push(p.join("bin").join(format!("qmake6{exe_suffix}")).display().to_string());
            list.push(p.join("bin").join(format!("qmake{exe_suffix}")).display().to_string());
        }
        list.push(format!("qmake6{exe_suffix}"));
        list.push(format!("qmake{exe_suffix}"));
        list
    };

    for qmake in &qmake_candidates {
        if let Some(ver) = run_qmake_query(qmake, "QT_VERSION") {
            if ver.starts_with("6.") {
                let headers = PathBuf::from(
                    run_qmake_query(qmake, "QT_INSTALL_HEADERS")
                        .expect("qmake6 did not return QT_INSTALL_HEADERS"),
                );
                let libs = PathBuf::from(
                    run_qmake_query(qmake, "QT_INSTALL_LIBS")
                        .expect("qmake6 did not return QT_INSTALL_LIBS"),
                );
                let moc_bin = find_moc(Some(qmake))
                    .expect("could not locate Qt6 moc; set QT_MOC or add Qt6 libexec to PATH");

                return QtConfig {
                    include_dirs: vec![
                        headers.clone(),
                        headers.join("QtCore"),
                        headers.join("QtGui"),
                        headers.join("QtWidgets"),
                    ],
                    lib_dirs: vec![libs],
                    moc_bin,
                };
            }
        }
    }

    // Fallback: pkg-config Qt6Widgets
    if let Ok(out) = Command::new("pkg-config")
        .args(["--cflags-only-I", "--libs-only-L", "Qt6Widgets"])
        .output()
    {
        if out.status.success() {
            let text = String::from_utf8_lossy(&out.stdout);
            let mut include_dirs = Vec::new();
            let mut lib_dirs = Vec::new();
            for token in text.split_whitespace() {
                if let Some(inc) = token.strip_prefix("-I") {
                    include_dirs.push(PathBuf::from(inc));
                } else if let Some(lib) = token.strip_prefix("-L") {
                    lib_dirs.push(PathBuf::from(lib));
                }
            }
            if !include_dirs.is_empty() {
                let moc_bin = find_moc(None).expect("could not locate Qt6 moc; set QT_MOC");
                return QtConfig {
                    include_dirs,
                    lib_dirs,
                    moc_bin,
                };
            }
        }
    }

    panic!("Qt6 development files not found. Install Qt6 (qt6-base-dev / qt6-qtbase) or set QT_DIR.");
}

fn run_moc(moc_bin: &Path, header: &Path, out_dir: &Path) -> PathBuf {
    let stem = header
        .file_stem()
        .and_then(|s| s.to_str())
        .expect("valid header file stem");
    let out_cpp = out_dir.join(format!("moc_{stem}.cpp"));

    let status = Command::new(moc_bin)
        .arg(header)
        .arg("-o")
        .arg(&out_cpp)
        .status()
        .unwrap_or_else(|e| panic!("failed to spawn moc ({}): {e}", moc_bin.display()));

    assert!(
        status.success(),
        "moc failed on {} with status {status}",
        header.display()
    );
    out_cpp
}

fn main() {
    for env_key in ["QT_DIR", "Qt6_DIR", "QMAKE", "QT_MOC"] {
        println!("cargo:rerun-if-env-changed={env_key}");
    }

    let qt = discover_qt();
    let out_dir = PathBuf::from(env::var("OUT_DIR").expect("OUT_DIR set"));
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR"));
    let cpp_dir = manifest_dir.join("cpp");

    let moc_headers = [
        cpp_dir.join("main_window.h"),
        cpp_dir.join("editor_widget.h"),
        cpp_dir.join("find_bar.h"),
        cpp_dir.join("markdown_highlighter.h"),
    ];

    let cpp_sources = [
        cpp_dir.join("librepad_app.cpp"),
        cpp_dir.join("main_window.cpp"),
        cpp_dir.join("editor_widget.cpp"),
        cpp_dir.join("find_bar.cpp"),
        cpp_dir.join("markdown_highlighter.cpp"),
        cpp_dir.join("theme.cpp"),
    ];

    let all_headers = [
        cpp_dir.join("librepad_app.h"),
        cpp_dir.join("main_window.h"),
        cpp_dir.join("editor_widget.h"),
        cpp_dir.join("find_bar.h"),
        cpp_dir.join("markdown_highlighter.h"),
        cpp_dir.join("theme.h"),
    ];

    for file in all_headers.iter().chain(cpp_sources.iter()) {
        println!("cargo:rerun-if-changed={}", file.display());
    }
    println!("cargo:rerun-if-changed=src/bridge.rs");

    let mut moc_outputs = Vec::with_capacity(moc_headers.len());
    for header in &moc_headers {
        moc_outputs.push(run_moc(&qt.moc_bin, header, &out_dir));
    }

    let mut build = cxx_build::bridge("src/bridge.rs");
    build.include(&cpp_dir);
    build.include(&out_dir);
    for inc in &qt.include_dirs {
        build.include(inc);
    }

    for src in &cpp_sources {
        build.file(src);
    }
    for moc_cpp in &moc_outputs {
        build.file(moc_cpp);
    }

    let target = env::var("TARGET").unwrap_or_default();
    if target.contains("msvc") {
        build.flag("/std:c++17");
        build.flag("/Zc:__cplusplus");
        build.flag("/permissive-");
        build.flag("/EHsc");
    } else {
        build.flag_if_supported("-std=c++17");
        build.flag_if_supported("-fPIC");
        build.flag_if_supported("-Wall");
        build.flag_if_supported("-Wextra");
    }

    build.compile("librepad-qt-bridge");

    for lib_dir in &qt.lib_dirs {
        println!("cargo:rustc-link-search=native={}", lib_dir.display());
    }
    println!("cargo:rustc-link-lib=Qt6Widgets");
    println!("cargo:rustc-link-lib=Qt6Gui");
    println!("cargo:rustc-link-lib=Qt6Core");
}
