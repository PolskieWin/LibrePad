use serde::{Deserialize, Serialize};
use std::fs::{self, File};
use std::io::{BufReader, BufWriter, Write};
use std::path::{Path, PathBuf};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum ThemePreference {
    System,
    Dark,
    Light,
}

impl Default for ThemePreference {
    fn default() -> Self {
        Self::System
    }
}

impl ThemePreference {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::System => "system",
            Self::Dark => "dark",
            Self::Light => "light",
        }
    }

    pub fn from_str_lossy(value: &str) -> Self {
        match value.to_ascii_lowercase().as_str() {
            "dark" => Self::Dark,
            "light" => Self::Light,
            _ => Self::System,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct SessionState {
    pub restore_tabs: bool,
    pub open_files: Vec<String>,
    pub active_index: usize,
    pub theme: ThemePreference,
    pub word_wrap: bool,
    pub font_point_size: i32,
    pub show_toolbar: bool,
    pub window_width: i32,
    pub window_height: i32,
}

impl Default for SessionState {
    fn default() -> Self {
        Self {
            restore_tabs: true,
            open_files: Vec::new(),
            active_index: 0,
            theme: ThemePreference::System,
            word_wrap: false,
            font_point_size: 11,
            show_toolbar: false,
            window_width: 1080,
            window_height: 720,
        }
    }
}

/// Resolve the OS-native configuration path for LibrePad session storage.
pub fn default_session_path() -> Option<PathBuf> {
    #[cfg(windows)]
    {
        if let Some(appdata) = std::env::var_os("APPDATA") {
            return Some(PathBuf::from(appdata).join("LibrePad").join("session.json"));
        }
        if let Some(home) = std::env::var_os("USERPROFILE") {
            return Some(
                PathBuf::from(home)
                    .join("AppData")
                    .join("Roaming")
                    .join("LibrePad")
                    .join("session.json"),
            );
        }
        None
    }

    #[cfg(not(windows))]
    {
        if let Some(xdg) = std::env::var_os("XDG_CONFIG_HOME") {
            if !xdg.is_empty() {
                return Some(PathBuf::from(xdg).join("librepad").join("session.json"));
            }
        }
        std::env::var_os("HOME").map(|home| {
            PathBuf::from(home)
                .join(".config")
                .join("librepad")
                .join("session.json")
        })
    }
}

/// Load persisted session state; returns defaults if missing or unreadable.
pub fn load_session_from(path: &Path) -> SessionState {
    let Ok(file) = File::open(path) else {
        return SessionState::default();
    };
    let reader = BufReader::new(file);
    let mut state: SessionState = serde_json::from_reader(reader).unwrap_or_default();
    state.font_point_size = state.font_point_size.clamp(7, 48);
    state.window_width = state.window_width.clamp(480, 7680);
    state.window_height = state.window_height.clamp(320, 4320);
    if !state.restore_tabs {
        state.open_files.clear();
        state.active_index = 0;
    } else if state.active_index >= state.open_files.len() {
        state.active_index = 0;
    }
    state
}

/// Persist session state cleanly to disk.
pub fn save_session_to(path: &Path, state: &SessionState) -> Result<(), String> {
    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(|e| {
                format!(
                    "failed to create session dir '{}': {e}",
                    parent.display()
                )
            })?;
        }
    }

    let mut sanitized = state.clone();
    sanitized.font_point_size = sanitized.font_point_size.clamp(7, 48);
    if !sanitized.restore_tabs {
        sanitized.open_files.clear();
        sanitized.active_index = 0;
    }

    let file = File::create(path)
        .map_err(|e| format!("failed to create session file '{}': {e}", path.display()))?;
    let mut writer = BufWriter::new(file);
    serde_json::to_writer_pretty(&mut writer, &sanitized)
        .map_err(|e| format!("failed to serialize session: {e}"))?;
    writer
        .flush()
        .map_err(|e| format!("failed to flush session file: {e}"))?;
    Ok(())
}
