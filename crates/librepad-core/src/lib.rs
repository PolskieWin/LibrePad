pub mod document;
pub mod search;
pub mod session;

#[cfg(test)]
mod tests {
    use super::document::*;
    use super::search::*;
    use super::session::*;
    use std::fs;
    use std::path::PathBuf;
    use std::sync::atomic::{AtomicU64, Ordering};

    static TEST_COUNTER: AtomicU64 = AtomicU64::new(0);

    struct TestDir {
        path: PathBuf,
    }

    impl TestDir {
        fn new(label: &str) -> Self {
            let id = TEST_COUNTER.fetch_add(1, Ordering::Relaxed);
            let path = std::env::temp_dir().join(format!(
                "librepad_test_{label}_{}_{}",
                std::process::id(),
                id
            ));
            fs::create_dir_all(&path).expect("create temp test dir");
            Self { path }
        }
    }

    impl Drop for TestDir {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.path);
        }
    }

    #[test]
    fn roundtrip_crlf_and_utf8_bom() {
        let dir = TestDir::new("bom");
        let file = dir.path.join("sample.md");
        let body = "alpha\nbeta\ngamma";

        let written = save_document(&file, body, Encoding::Utf8Bom, LineEnding::Crlf)
            .expect("save document");
        assert!(written > body.len());

        let raw = fs::read(&file).expect("read raw bytes");
        assert!(raw.starts_with(&[0xEF, 0xBB, 0xBF]));
        assert_eq!(&raw[3..], b"alpha\r\nbeta\r\ngamma");

        let loaded = load_document(&file).expect("load document");
        assert_eq!(loaded.encoding, Encoding::Utf8Bom);
        assert_eq!(loaded.line_ending, LineEnding::Crlf);
        assert_eq!(loaded.content, body);
        assert!(is_markdown_path(&file));
    }

    #[test]
    fn rejects_invalid_utf8_and_empty_path() {
        let dir = TestDir::new("invalid_utf8");
        let file = dir.path.join("binary.bin");
        fs::write(&file, [0xFF, 0xFE, 0x00, 0x01]).expect("write invalid bytes");

        assert!(matches!(
            load_document(&file),
            Err(DocumentError::InvalidUtf8 { .. })
        ));
        assert!(matches!(
            load_document(PathBuf::from("").as_path()),
            Err(DocumentError::EmptyPath)
        ));
    }

    #[test]
    fn search_maps_utf16_offsets_across_emoji() {
        // "🚀" is 4 UTF-8 bytes and 2 UTF-16 code units.
        let text = "hi 🚀 rust 🚀 end";
        let matches = find_all(
            text,
            "rust",
            SearchOptions {
                case_sensitive: true,
                use_regex: false,
            },
        )
        .expect("find matches");
        assert_eq!(matches.len(), 1);
        // "hi " (3) + "🚀" (2) + " " (1) = 6 UTF-16 units.
        assert_eq!(matches[0].utf16_start, 6);
        assert_eq!(matches[0].utf16_end, 10);

        let next = select_next_match(&matches, 0).expect("next match");
        assert_eq!(next.0, 0);
        let wrapped = select_next_match(&matches, 12).expect("wrapped next");
        assert_eq!(wrapped.0, 0);
        let prev = select_prev_match(&matches, 4).expect("wrapped prev");
        assert_eq!(prev.0, 0);
    }

    #[test]
    fn regex_search_and_replace_supports_captures() {
        let text = "foo=12 bar=34";
        let opts = SearchOptions {
            case_sensitive: false,
            use_regex: true,
        };
        let found = find_all(text, r"(\w+)=(\d+)", opts).expect("regex search");
        assert_eq!(found.len(), 2);

        let replaced = replace_all(text, r"(\w+)=(\d+)", "$1:$2", opts).expect("replace all");
        assert_eq!(replaced.replaced_count, 2);
        assert_eq!(replaced.new_text, "foo:12 bar:34");

        let single = expand_single_replacement("FOO=99", r"(\w+)=(\d+)", "$1->$2", opts)
            .expect("expand single");
        assert_eq!(single, "FOO->99");
    }

    #[test]
    fn session_persists_and_respects_restore_flag() {
        let dir = TestDir::new("session");
        let path = dir.path.join("nested").join("session.json");
        let state = SessionState {
            restore_tabs: true,
            open_files: vec!["a.txt".into(), "b.md".into()],
            active_index: 1,
            theme: ThemePreference::Dark,
            word_wrap: true,
            font_point_size: 13,
            show_toolbar: false,
            window_width: 1200,
            window_height: 800,
        };
        save_session_to(&path, &state).expect("save session");
        let loaded = load_session_from(&path);
        assert_eq!(loaded, state);

        let disabled = SessionState {
            restore_tabs: false,
            open_files: vec!["should_be_cleared.txt".into()],
            ..state
        };
        save_session_to(&path, &disabled).expect("save disabled session");
        let loaded_disabled = load_session_from(&path);
        assert!(loaded_disabled.open_files.is_empty());
        assert_eq!(loaded_disabled.active_index, 0);
    }
}
