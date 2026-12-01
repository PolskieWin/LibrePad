use std::fmt;
use std::fs::{self, File};
use std::io::{self, BufReader, BufWriter, Read, Write};
use std::path::{Path, PathBuf};

/// Cap file reads at 128 MiB to prevent accidental OOM when opening huge binary blobs.
pub const MAX_DOCUMENT_BYTES: u64 = 128 * 1024 * 1024;
const IO_BUFFER_BYTES: usize = 64 * 1024;
const UTF8_BOM: &[u8] = &[0xEF, 0xBB, 0xBF];

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LineEnding {
    Lf,
    Crlf,
}

impl LineEnding {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Lf => "LF",
            Self::Crlf => "CRLF",
        }
    }

    pub fn from_tag(tag: &str) -> Self {
        if tag.eq_ignore_ascii_case("CRLF") {
            Self::Crlf
        } else {
            Self::Lf
        }
    }

    pub fn platform_default() -> Self {
        if cfg!(windows) {
            Self::Crlf
        } else {
            Self::Lf
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Encoding {
    Utf8,
    Utf8Bom,
}

impl Encoding {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Utf8 => "UTF-8",
            Self::Utf8Bom => "UTF-8 BOM",
        }
    }

    pub fn from_tag(tag: &str) -> Self {
        if tag.eq_ignore_ascii_case("UTF-8 BOM") || tag.eq_ignore_ascii_case("UTF8_BOM") {
            Self::Utf8Bom
        } else {
            Self::Utf8
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LoadedDocument {
    pub path: PathBuf,
    pub content: String,
    pub encoding: Encoding,
    pub line_ending: LineEnding,
    pub byte_len: usize,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct TextStats {
    pub char_count: usize,
    pub line_count: usize,
    pub byte_len: usize,
}

#[derive(Debug)]
pub enum DocumentError {
    Io {
        operation: &'static str,
        path: PathBuf,
        source: io::Error,
    },
    FileTooLarge {
        path: PathBuf,
        size_bytes: u64,
        limit_bytes: u64,
    },
    InvalidUtf8 {
        path: PathBuf,
        valid_up_to: usize,
    },
    EmptyPath,
}

impl fmt::Display for DocumentError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::Io {
                operation,
                path,
                source,
            } => write!(f, "failed to {operation} '{}': {source}", path.display()),
            Self::FileTooLarge {
                path,
                size_bytes,
                limit_bytes,
            } => write!(
                f,
                "file '{}' is {} bytes, exceeding the {} MiB safety limit",
                path.display(),
                size_bytes,
                limit_bytes / (1024 * 1024)
            ),
            Self::InvalidUtf8 { path, valid_up_to } => write!(
                f,
                "file '{}' is not valid UTF-8 (invalid byte near offset {valid_up_to})",
                path.display()
            ),
            Self::EmptyPath => write!(f, "file path cannot be empty"),
        }
    }
}

impl std::error::Error for DocumentError {}

/// Detect whether text predominantly uses CRLF or LF line endings.
pub fn detect_line_ending(text: &str) -> LineEnding {
    let bytes = text.as_bytes();
    let mut crlf_count = 0usize;
    let mut lf_only_count = 0usize;

    for (idx, &b) in bytes.iter().enumerate() {
        if b == b'\n' {
            if idx > 0 && bytes[idx - 1] == b'\r' {
                crlf_count += 1;
            } else {
                lf_only_count += 1;
            }
        }
    }

    if crlf_count == 0 && lf_only_count == 0 {
        LineEnding::platform_default()
    } else if crlf_count >= lf_only_count {
        LineEnding::Crlf
    } else {
        LineEnding::Lf
    }
}

/// Normalize all line endings to `\n` for consistent in-memory editing.
pub fn normalize_to_lf(text: &str) -> String {
    if !text.as_bytes().contains(&b'\r') {
        return text.to_owned();
    }
    let mut out = String::with_capacity(text.len());
    let bytes = text.as_bytes();
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'\r' {
            out.push('\n');
            if i + 1 < bytes.len() && bytes[i + 1] == b'\n' {
                i += 2;
            } else {
                i += 1;
            }
        } else {
            let start = i;
            while i < bytes.len() && bytes[i] != b'\r' {
                i += 1;
            }
            out.push_str(&text[start..i]);
        }
    }
    out
}

/// Convert LF text to the target line-ending convention before writing to disk.
pub fn apply_line_ending(text: &str, ending: LineEnding) -> String {
    let normalized = normalize_to_lf(text);
    match ending {
        LineEnding::Lf => normalized,
        LineEnding::Crlf => {
            let lf_count = normalized.bytes().filter(|&b| b == b'\n').count();
            let mut out = String::with_capacity(normalized.len() + lf_count);
            for chunk in normalized.split_inclusive('\n') {
                if let Some(stem) = chunk.strip_suffix('\n') {
                    out.push_str(stem);
                    out.push_str("\r\n");
                } else {
                    out.push_str(chunk);
                }
            }
            out
        }
    }
}

/// Load a UTF-8 file using buffered I/O, detecting BOM and line-ending style.
pub fn load_document(path: &Path) -> Result<LoadedDocument, DocumentError> {
    if path.as_os_str().is_empty() {
        return Err(DocumentError::EmptyPath);
    }

    let file = File::open(path).map_err(|source| DocumentError::Io {
        operation: "open",
        path: path.to_path_buf(),
        source,
    })?;

    let metadata = file.metadata().map_err(|source| DocumentError::Io {
        operation: "stat",
        path: path.to_path_buf(),
        source,
    })?;

    if metadata.len() > MAX_DOCUMENT_BYTES {
        return Err(DocumentError::FileTooLarge {
            path: path.to_path_buf(),
            size_bytes: metadata.len(),
            limit_bytes: MAX_DOCUMENT_BYTES,
        });
    }

    let capacity = usize::try_from(metadata.len()).unwrap_or(0);
    let mut raw = Vec::with_capacity(capacity);
    let mut reader = BufReader::with_capacity(IO_BUFFER_BYTES, file);
    reader.read_to_end(&mut raw).map_err(|source| DocumentError::Io {
        operation: "read",
        path: path.to_path_buf(),
        source,
    })?;

    let (encoding, payload) = if raw.starts_with(UTF8_BOM) {
        (Encoding::Utf8Bom, &raw[UTF8_BOM.len()..])
    } else {
        (Encoding::Utf8, raw.as_slice())
    };

    let decoded = std::str::from_utf8(payload).map_err(|err| DocumentError::InvalidUtf8 {
        path: path.to_path_buf(),
        valid_up_to: err.valid_up_to(),
    })?;

    let line_ending = detect_line_ending(decoded);
    let content = normalize_to_lf(decoded);
    let byte_len = raw.len();

    Ok(LoadedDocument {
        path: path.to_path_buf(),
        content,
        encoding,
        line_ending,
        byte_len,
    })
}

/// Save a UTF-8 document atomically via a sibling temporary file when possible.
pub fn save_document(
    path: &Path,
    content: &str,
    encoding: Encoding,
    line_ending: LineEnding,
) -> Result<usize, DocumentError> {
    if path.as_os_str().is_empty() {
        return Err(DocumentError::EmptyPath);
    }

    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() && !parent.exists() {
            fs::create_dir_all(parent).map_err(|source| DocumentError::Io {
                operation: "create parent directory for",
                path: path.to_path_buf(),
                source,
            })?;
        }
    }

    let serialized = apply_line_ending(content, line_ending);
    let tmp_path = sibling_temp_path(path);

    let write_res = write_buffered(&tmp_path, encoding, serialized.as_bytes());
    match write_res {
        Ok(written) => {
            if let Err(rename_err) = fs::rename(&tmp_path, path) {
                let _ = fs::remove_file(&tmp_path);
                // Windows/cross-device fallback if atomic rename over an existing handle fails.
                if rename_err.kind() == io::ErrorKind::PermissionDenied
                    || rename_err.kind() == io::ErrorKind::AlreadyExists
                {
                    return write_buffered(path, encoding, serialized.as_bytes()).map_err(|e| {
                        DocumentError::Io {
                            operation: "write",
                            path: path.to_path_buf(),
                            source: e,
                        }
                    });
                }
                return Err(DocumentError::Io {
                    operation: "commit",
                    path: path.to_path_buf(),
                    source: rename_err,
                });
            }
            Ok(written)
        }
        Err(source) => {
            let _ = fs::remove_file(&tmp_path);
            Err(DocumentError::Io {
                operation: "write",
                path: path.to_path_buf(),
                source,
            })
        }
    }
}

fn write_buffered(path: &Path, encoding: Encoding, payload: &[u8]) -> io::Result<usize> {
    let file = File::create(path)?;
    let mut writer = BufWriter::with_capacity(IO_BUFFER_BYTES, file);
    let mut total = 0usize;

    if encoding == Encoding::Utf8Bom {
        writer.write_all(UTF8_BOM)?;
        total += UTF8_BOM.len();
    }
    writer.write_all(payload)?;
    total += payload.len();
    writer.flush()?;
    Ok(total)
}

fn sibling_temp_path(target: &Path) -> PathBuf {
    let file_name = target
        .file_name()
        .and_then(|n| n.to_str())
        .unwrap_or("document");
    let pid = std::process::id();
    let tmp_name = format!(".{file_name}.librepad.{pid}.tmp");
    match target.parent() {
        Some(parent) if !parent.as_os_str().is_empty() => parent.join(tmp_name),
        _ => PathBuf::from(tmp_name),
    }
}

/// Compute character count, line count, and UTF-8 byte length in one pass.
pub fn compute_text_stats(text: &str) -> TextStats {
    if text.is_empty() {
        return TextStats {
            char_count: 0,
            line_count: 1,
            byte_len: 0,
        };
    }

    let char_count = text.chars().count();
    let newline_count = text.bytes().filter(|&b| b == b'\n').count();
    TextStats {
        char_count,
        line_count: newline_count + 1,
        byte_len: text.len(),
    }
}

/// Returns true if the file extension indicates Markdown content.
pub fn is_markdown_path(path: &Path) -> bool {
    let Some(ext) = path.extension().and_then(|e| e.to_str()) else {
        return false;
    };
    ext.eq_ignore_ascii_case("md")
        || ext.eq_ignore_ascii_case("markdown")
        || ext.eq_ignore_ascii_case("mdown")
}
