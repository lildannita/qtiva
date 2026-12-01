/// Double-quoted string literal that is valid JavaScript, JSON and YAML at once.
/// Control characters and U+2028 / U+2029 are escaped as well: QJSEngine treats
/// a raw U+2028 / U+2029 as a line break that ends the string literal (the whole
/// script then fails to parse), and libyaml rejects control characters and folds
/// NEL / U+2028 / U+2029 inside quoted scalars.
pub fn quoted_str(value: &str) -> String {
    let mut out = String::with_capacity(value.len() + 2);
    out.push('"');
    for ch in value.chars() {
        match ch {
            '\\' => out.push_str("\\\\"),
            '"' => out.push_str("\\\""),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            // \uXXXX is understood by JS, JSON and YAML alike
            ch if ch.is_control() || ch == '\u{2028}' || ch == '\u{2029}' => {
                out.push_str(&format!("\\u{:04X}", ch as u32))
            }
            _ => out.push(ch),
        }
    }
    out.push('"');
    out
}

#[cfg(test)]
mod tests {
    use super::quoted_str;

    #[test]
    fn plain_text_is_kept() {
        assert_eq!(quoted_str(""), r#""""#);
        assert_eq!(quoted_str("hello"), r#""hello""#);
        assert_eq!(quoted_str("Привет 😀"), r#""Привет 😀""#);
    }

    #[test]
    fn quotes_and_backslashes_are_escaped() {
        assert_eq!(quoted_str(r#"it's "x" \"#), r#""it's \"x\" \\""#);
    }

    #[test]
    fn line_breaks_and_tabs_use_short_escapes() {
        assert_eq!(quoted_str("a\nb\rc\td"), r#""a\nb\rc\td""#);
    }

    #[test]
    fn line_separators_are_escaped() {
        assert_eq!(quoted_str("a\u{2028}b\u{2029}c"), r#""a\u2028b\u2029c""#);
    }

    #[test]
    fn control_characters_are_escaped() {
        assert_eq!(
            quoted_str("\u{0}\u{1}\u{b}\u{1b}\u{7f}\u{85}"),
            r#""\u0000\u0001\u000B\u001B\u007F\u0085""#
        );
    }
}
