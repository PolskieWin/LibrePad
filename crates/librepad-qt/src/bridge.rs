use librepad_core::document::{
    compute_text_stats, is_markdown_path, load_document, save_document, Encoding, LineEnding,
};
use librepad_core::search::{
    expand_single_replacement, find_all, replace_all, SearchOptions,
};
use librepad_core::session::{
    default_session_path, load_session_from, save_session_to, SessionState, ThemePreference,
};
use std::path::Path;

#[cxx::bridge(namespace = "librepad")]
pub mod ffi {
    #[derive(Debug, Clone)]
    struct LoadedFileData {
        ok: bool,
        error: String,
        content: String,
        encoding: String,
        line_ending: String,
        is_markdown: bool,
    }

    #[derive(Debug, Clone)]
    struct SaveResult {
        ok: bool,
        error: String,
        bytes_written: usize,
    }

    #[derive(Debug, Clone, Copy)]
    struct TextStatsData {
        char_count: usize,
        line_count: usize,
        byte_len: usize,
    }

    #[derive(Debug, Clone, Copy)]
    struct MatchSpan {
        utf16_start: usize,
        utf16_end: usize,
    }

    #[derive(Debug, Clone)]
    struct SearchResult {
        ok: bool,
        error: String,
        matches: Vec<MatchSpan>,
    }

    #[derive(Debug, Clone)]
    struct ReplaceAllResult {
        ok: bool,
        error: String,
        new_text: String,
        replaced_count: usize,
    }

    #[derive(Debug, Clone)]
    struct SingleReplaceResult {
        ok: bool,
        error: String,
        replacement: String,
    }

    #[derive(Debug, Clone)]
    struct SessionData {
        restore_tabs: bool,
        open_files: Vec<String>,
        active_index: usize,
        theme: String,
        word_wrap: bool,
        font_point_size: i32,
        show_toolbar: bool,
        window_width: i32,
        window_height: i32,
    }

    extern "Rust" {
        fn core_load_file(path: &str) -> LoadedFileData;
        fn core_save_file(
            path: &str,
            content: &str,
            encoding: &str,
            line_ending: &str,
        ) -> SaveResult;
        fn core_is_markdown_path(path: &str) -> bool;
        fn core_text_stats(text: &str) -> TextStatsData;
        fn core_find_all(
            text: &str,
            query: &str,
            case_sensitive: bool,
            use_regex: bool,
        ) -> SearchResult;
        fn core_replace_all(
            text: &str,
            query: &str,
            replacement: &str,
            case_sensitive: bool,
            use_regex: bool,
        ) -> ReplaceAllResult;
        fn core_expand_single_replacement(
            selected: &str,
            query: &str,
            replacement: &str,
            case_sensitive: bool,
            use_regex: bool,
        ) -> SingleReplaceResult;
        fn core_load_session() -> SessionData;
        fn core_save_session(session: &SessionData) -> bool;
    }

    unsafe extern "C++" {
        include!("librepad_app.h");

        fn run_qt_app(args: &[String]) -> i32;
    }
}

fn core_load_file(path: &str) -> ffi::LoadedFileData {
    let target = Path::new(path);
    match load_document(target) {
        Ok(doc) => ffi::LoadedFileData {
            ok: true,
            error: String::new(),
            content: doc.content,
            encoding: doc.encoding.as_str().to_owned(),
            line_ending: doc.line_ending.as_str().to_owned(),
            is_markdown: is_markdown_path(&doc.path),
        },
        Err(err) => ffi::LoadedFileData {
            ok: false,
            error: err.to_string(),
            content: String::new(),
            encoding: Encoding::Utf8.as_str().to_owned(),
            line_ending: LineEnding::platform_default().as_str().to_owned(),
            is_markdown: false,
        },
    }
}

fn core_save_file(path: &str, content: &str, encoding: &str, line_ending: &str) -> ffi::SaveResult {
    let enc = Encoding::from_tag(encoding);
    let eol = LineEnding::from_tag(line_ending);
    match save_document(Path::new(path), content, enc, eol) {
        Ok(bytes_written) => ffi::SaveResult {
            ok: true,
            error: String::new(),
            bytes_written,
        },
        Err(err) => ffi::SaveResult {
            ok: false,
            error: err.to_string(),
            bytes_written: 0,
        },
    }
}

fn core_is_markdown_path(path: &str) -> bool {
    is_markdown_path(Path::new(path))
}

fn core_text_stats(text: &str) -> ffi::TextStatsData {
    let stats = compute_text_stats(text);
    ffi::TextStatsData {
        char_count: stats.char_count,
        line_count: stats.line_count,
        byte_len: stats.byte_len,
    }
}

fn core_find_all(
    text: &str,
    query: &str,
    case_sensitive: bool,
    use_regex: bool,
) -> ffi::SearchResult {
    let opts = SearchOptions {
        case_sensitive,
        use_regex,
    };
    match find_all(text, query, opts) {
        Ok(matches) => ffi::SearchResult {
            ok: true,
            error: String::new(),
            matches: matches
                .into_iter()
                .map(|m| ffi::MatchSpan {
                    utf16_start: m.utf16_start,
                    utf16_end: m.utf16_end,
                })
                .collect(),
        },
        Err(err) => ffi::SearchResult {
            ok: false,
            error: err.message,
            matches: Vec::new(),
        },
    }
}

fn core_replace_all(
    text: &str,
    query: &str,
    replacement: &str,
    case_sensitive: bool,
    use_regex: bool,
) -> ffi::ReplaceAllResult {
    let opts = SearchOptions {
        case_sensitive,
        use_regex,
    };
    match replace_all(text, query, replacement, opts) {
        Ok(out) => ffi::ReplaceAllResult {
            ok: true,
            error: String::new(),
            new_text: out.new_text,
            replaced_count: out.replaced_count,
        },
        Err(err) => ffi::ReplaceAllResult {
            ok: false,
            error: err.message,
            new_text: String::new(),
            replaced_count: 0,
        },
    }
}

fn core_expand_single_replacement(
    selected: &str,
    query: &str,
    replacement: &str,
    case_sensitive: bool,
    use_regex: bool,
) -> ffi::SingleReplaceResult {
    let opts = SearchOptions {
        case_sensitive,
        use_regex,
    };
    match expand_single_replacement(selected, query, replacement, opts) {
        Ok(expanded) => ffi::SingleReplaceResult {
            ok: true,
            error: String::new(),
            replacement: expanded,
        },
        Err(err) => ffi::SingleReplaceResult {
            ok: false,
            error: err.message,
            replacement: String::new(),
        },
    }
}

fn core_load_session() -> ffi::SessionData {
    let state = default_session_path()
        .map(|p| load_session_from(&p))
        .unwrap_or_default();
    ffi::SessionData {
        restore_tabs: state.restore_tabs,
        open_files: state.open_files,
        active_index: state.active_index,
        theme: state.theme.as_str().to_owned(),
        word_wrap: state.word_wrap,
        font_point_size: state.font_point_size,
        show_toolbar: state.show_toolbar,
        window_width: state.window_width,
        window_height: state.window_height,
    }
}

fn core_save_session(session: &ffi::SessionData) -> bool {
    let Some(path) = default_session_path() else {
        return false;
    };
    let state = SessionState {
        restore_tabs: session.restore_tabs,
        open_files: session.open_files.clone(),
        active_index: session.active_index,
        theme: ThemePreference::from_str_lossy(&session.theme),
        word_wrap: session.word_wrap,
        font_point_size: session.font_point_size,
        show_toolbar: session.show_toolbar,
        window_width: session.window_width,
        window_height: session.window_height,
    };
    save_session_to(&path, &state).is_ok()
}
