#include "markdown_highlighter.h"

#include <QFont>

namespace librepad::ui {

MarkdownHighlighter::MarkdownHighlighter(QTextDocument* doc, const PaletteTokens& tokens)
    : QSyntaxHighlighter(doc), tokens_(tokens) {
    rebuildFormats();
}

void MarkdownHighlighter::updateTokens(const PaletteTokens& tokens) {
    tokens_ = tokens;
    rebuildFormats();
    rehighlight();
}

void MarkdownHighlighter::rebuildFormats() {
    headingFmt_ = QTextCharFormat();
    headingFmt_.setForeground(tokens_.mdHeading);
    headingFmt_.setFontWeight(QFont::Bold);

    boldFmt_ = QTextCharFormat();
    boldFmt_.setForeground(tokens_.mdEmphasis);
    boldFmt_.setFontWeight(QFont::Bold);

    italicFmt_ = QTextCharFormat();
    italicFmt_.setForeground(tokens_.mdEmphasis);
    italicFmt_.setFontItalic(true);

    codeFmt_ = QTextCharFormat();
    codeFmt_.setForeground(tokens_.mdCode);
    codeFmt_.setBackground(tokens_.surfaceBg);

    quoteFmt_ = QTextCharFormat();
    quoteFmt_.setForeground(tokens_.mdQuote);
    quoteFmt_.setFontItalic(true);

    linkFmt_ = QTextCharFormat();
    linkFmt_.setForeground(tokens_.mdLink);
    linkFmt_.setFontUnderline(true);
}

void MarkdownHighlighter::highlightBlock(const QString& text) {
    const int len = static_cast<int>(text.size());
    const bool prevInFence = (previousBlockState() == 1);
    const QString trimmed = text.trimmed();

    if (trimmed.startsWith(QLatin1String("```"))) {
        setFormat(0, len, codeFmt_);
        setCurrentBlockState(prevInFence ? 0 : 1);
        return;
    }

    if (prevInFence) {
        setFormat(0, len, codeFmt_);
        setCurrentBlockState(1);
        return;
    }
    setCurrentBlockState(0);

    if (len == 0) {
        return;
    }

    // ATX Headings (# ... ###### )
    if (trimmed.startsWith(QLatin1Char('#'))) {
        int hashes = 0;
        while (hashes < trimmed.size() && trimmed.at(hashes) == QLatin1Char('#')) {
            ++hashes;
        }
        if (hashes >= 1 && hashes <= 6 &&
            (hashes == trimmed.size() || trimmed.at(hashes).isSpace())) {
            setFormat(0, len, headingFmt_);
            return;
        }
    }

    // Blockquote (> ...)
    if (trimmed.startsWith(QLatin1Char('>'))) {
        setFormat(0, len, quoteFmt_);
        return;
    }

    // Single-pass inline scan for `code`, **bold**, *italic*, and [label](url).
    int i = 0;
    while (i < len) {
        const QChar ch = text.at(i);

        if (ch == QLatin1Char('`')) {
            const int end = static_cast<int>(text.indexOf(QLatin1Char('`'), i + 1));
            if (end > i) {
                setFormat(i, end - i + 1, codeFmt_);
                i = end + 1;
                continue;
            }
        } else if (ch == QLatin1Char('*') && i + 1 < len && text.at(i + 1) == QLatin1Char('*')) {
            const int end = static_cast<int>(text.indexOf(QLatin1String("**"), i + 2));
            if (end > i + 1) {
                setFormat(i, end - i + 2, boldFmt_);
                i = end + 2;
                continue;
            }
        } else if (ch == QLatin1Char('*')) {
            const int end = static_cast<int>(text.indexOf(QLatin1Char('*'), i + 1));
            if (end > i + 1 && text.at(i + 1) != QLatin1Char(' ')) {
                setFormat(i, end - i + 1, italicFmt_);
                i = end + 1;
                continue;
            }
        } else if (ch == QLatin1Char('[')) {
            const int closeBracket = static_cast<int>(text.indexOf(QLatin1Char(']'), i + 1));
            if (closeBracket > i + 1 && closeBracket + 1 < len &&
                text.at(closeBracket + 1) == QLatin1Char('(')) {
                const int closeParen =
                    static_cast<int>(text.indexOf(QLatin1Char(')'), closeBracket + 2));
                if (closeParen > closeBracket + 1) {
                    setFormat(i, closeParen - i + 1, linkFmt_);
                    i = closeParen + 1;
                    continue;
                }
            }
        }

        ++i;
    }
}

}  // namespace librepad::ui
