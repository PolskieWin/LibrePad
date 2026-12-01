#pragma once

#include "theme.h"

#include <QSyntaxHighlighter>
#include <QTextCharFormat>

namespace librepad::ui {

class MarkdownHighlighter final : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit MarkdownHighlighter(QTextDocument* doc, const PaletteTokens& tokens);

    void updateTokens(const PaletteTokens& tokens);

protected:
    void highlightBlock(const QString& text) override;

private:
    void rebuildFormats();

    PaletteTokens tokens_;
    QTextCharFormat headingFmt_;
    QTextCharFormat boldFmt_;
    QTextCharFormat italicFmt_;
    QTextCharFormat codeFmt_;
    QTextCharFormat quoteFmt_;
    QTextCharFormat linkFmt_;
};

}  // namespace librepad::ui
