use regex_lite::{Regex, RegexBuilder};
use std::fmt;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct SearchOptions {
    pub case_sensitive: bool,
    pub use_regex: bool,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct SearchMatch {
    pub byte_start: usize,
    pub byte_end: usize,
    pub utf16_start: usize,
    pub utf16_end: usize,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ReplaceAllOutput {
    pub new_text: String,
    pub replaced_count: usize,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SearchError {
    pub message: String,
}

impl fmt::Display for SearchError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.message)
    }
}

impl std::error::Error for SearchError {}

enum CompiledMatcher<'a> {
    Literal(&'a str),
    Regex(Regex),
}

fn compile_matcher<'a>(
    query: &'a str,
    options: SearchOptions,
) -> Result<CompiledMatcher<'a>, SearchError> {
    if !options.use_regex && options.case_sensitive {
        return Ok(CompiledMatcher::Literal(query));
    }

    let pattern = if options.use_regex {
        query.to_owned()
    } else {
        regex_lite::escape(query)
    };

    let regex = RegexBuilder::new(&pattern)
        .case_insensitive(!options.case_sensitive)
        .multi_line(true)
        .build()
        .map_err(|err| SearchError {
            message: err.to_string(),
        })?;

    Ok(CompiledMatcher::Regex(regex))
}

/// Find all non-overlapping matches with exact UTF-8 byte and UTF-16 code-unit offsets.
pub fn find_all(
    text: &str,
    query: &str,
    options: SearchOptions,
) -> Result<Vec<SearchMatch>, SearchError> {
    if query.is_empty() {
        return Ok(Vec::new());
    }

    let matcher = compile_matcher(query, options)?;
    let mut byte_ranges: Vec<(usize, usize)> = Vec::new();

    match &matcher {
        CompiledMatcher::Literal(needle) => {
            let mut offset = 0usize;
            while let Some(rel) = text[offset..].find(needle) {
                let start = offset + rel;
                let end = start + needle.len();
                byte_ranges.push((start, end));
                offset = end;
            }
        }
        CompiledMatcher::Regex(re) => {
            for mat in re.find_iter(text) {
                // Skip zero-width matches to keep navigation unambiguous for users.
                if mat.start() < mat.end() {
                    byte_ranges.push((mat.start(), mat.end()));
                }
            }
        }
    }

    Ok(map_byte_ranges_to_utf16(text, &byte_ranges))
}

fn map_byte_ranges_to_utf16(text: &str, ranges: &[(usize, usize)]) -> Vec<SearchMatch> {
    let mut out = Vec::with_capacity(ranges.len());
    let mut prev_byte = 0usize;
    let mut prev_utf16 = 0usize;

    for &(byte_start, byte_end) in ranges {
        if byte_start > prev_byte {
            prev_utf16 += utf16_len(&text[prev_byte..byte_start]);
        }
        let utf16_start = prev_utf16;
        let match_utf16_len = utf16_len(&text[byte_start..byte_end]);
        prev_utf16 += match_utf16_len;
        prev_byte = byte_end;

        out.push(SearchMatch {
            byte_start,
            byte_end,
            utf16_start,
            utf16_end: prev_utf16,
        });
    }

    out
}

#[inline]
fn utf16_len(slice: &str) -> usize {
    if slice.is_ascii() {
        return slice.len();
    }
    slice.chars().map(char::len_utf16).sum()
}

/// Select the next match at or after `cursor_utf16`, wrapping to the first match if needed.
pub fn select_next_match(matches: &[SearchMatch], cursor_utf16: usize) -> Option<(usize, SearchMatch)> {
    if matches.is_empty() {
        return None;
    }
    let idx = matches.partition_point(|m| m.utf16_start < cursor_utf16);
    let chosen = if idx < matches.len() { idx } else { 0 };
    Some((chosen, matches[chosen]))
}

/// Select the previous match strictly before `cursor_utf16`, wrapping to the last match if needed.
pub fn select_prev_match(matches: &[SearchMatch], cursor_utf16: usize) -> Option<(usize, SearchMatch)> {
    if matches.is_empty() {
        return None;
    }
    let idx = matches.partition_point(|m| m.utf16_start < cursor_utf16);
    let chosen = if idx > 0 { idx - 1 } else { matches.len() - 1 };
    Some((chosen, matches[chosen]))
}

/// Replace all matches in `text`. Supports `$1` capture groups when `use_regex` is true.
pub fn replace_all(
    text: &str,
    query: &str,
    replacement: &str,
    options: SearchOptions,
) -> Result<ReplaceAllOutput, SearchError> {
    if query.is_empty() {
        return Ok(ReplaceAllOutput {
            new_text: text.to_owned(),
            replaced_count: 0,
        });
    }

    let matcher = compile_matcher(query, options)?;
    match matcher {
        CompiledMatcher::Literal(needle) => {
            let mut out = String::with_capacity(text.len());
            let mut count = 0usize;
            let mut offset = 0usize;
            while let Some(rel) = text[offset..].find(needle) {
                let start = offset + rel;
                out.push_str(&text[offset..start]);
                out.push_str(replacement);
                offset = start + needle.len();
                count += 1;
            }
            if count == 0 {
                return Ok(ReplaceAllOutput {
                    new_text: text.to_owned(),
                    replaced_count: 0,
                });
            }
            out.push_str(&text[offset..]);
            Ok(ReplaceAllOutput {
                new_text: out,
                replaced_count: count,
            })
        }
        CompiledMatcher::Regex(re) => {
            let mut count = 0usize;
            let mut out = String::with_capacity(text.len());
            let mut last = 0usize;

            for caps in re.captures_iter(text) {
                let Some(m) = caps.get(0) else {
                    continue;
                };
                if m.start() == m.end() {
                    continue;
                }
                out.push_str(&text[last..m.start()]);
                if options.use_regex {
                    caps.expand(replacement, &mut out);
                } else {
                    out.push_str(replacement);
                }
                last = m.end();
                count += 1;
            }

            if count == 0 {
                return Ok(ReplaceAllOutput {
                    new_text: text.to_owned(),
                    replaced_count: 0,
                });
            }
            out.push_str(&text[last..]);
            Ok(ReplaceAllOutput {
                new_text: out,
                replaced_count: count,
            })
        }
    }
}

/// Expand a regex replacement string for a single selected match, or return literal replacement.
pub fn expand_single_replacement(
    selected_text: &str,
    query: &str,
    replacement: &str,
    options: SearchOptions,
) -> Result<String, SearchError> {
    if !options.use_regex {
        return Ok(replacement.to_owned());
    }
    let matcher = compile_matcher(query, options)?;
    match matcher {
        CompiledMatcher::Literal(_) => Ok(replacement.to_owned()),
        CompiledMatcher::Regex(re) => {
            let Some(caps) = re.captures(selected_text) else {
                return Ok(replacement.to_owned());
            };
            let mut out = String::with_capacity(replacement.len());
            caps.expand(replacement, &mut out);
            Ok(out)
        }
    }
}
