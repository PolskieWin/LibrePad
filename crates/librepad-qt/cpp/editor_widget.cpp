#include "editor_widget.h"

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFont>
#include <QFontDatabase>
#include <QMimeData>
#include <QPainter>
#include <QTextBlock>
#include <QTextCursor>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>

namespace librepad::ui {

namespace {
// Avoid running syntax highlighting on very large files to keep editing instantaneous.
constexpr int kMarkdownHighlightCharLimit = 1024 * 1024;
}  // namespace

CodeEditor::CodeEditor(const PaletteTokens& tokens, int pointSize, QWidget* parent)
    : QPlainTextEdit(parent),
      lineNumberArea_(new LineNumberArea(this)),
      tokens_(tokens),
      pointSize_(std::clamp(pointSize, 7, 48)) {
#ifdef Q_OS_WIN
    lineEnding_ = QStringLiteral("CRLF");
#else
    lineEnding_ = QStringLiteral("LF");
#endif

    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(pointSize_);
    setFont(mono);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);
    setFrameShape(QFrame::NoFrame);
    setAcceptDrops(true);

    connect(this, &QPlainTextEdit::blockCountChanged,
            this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest,
            this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged,
            this, &CodeEditor::refreshExtraSelections);

    updateLineNumberAreaWidth(0);
    applyPaletteTokens(tokens_);
}

int CodeEditor::lineNumberAreaWidth() const {
    int digits = 1;
    int maxLines = qMax(1, blockCount());
    while (maxLines >= 10) {
        maxLines /= 10;
        ++digits;
    }
    const int minDigits = qMax(3, digits);
    return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * minDigits;
}

void CodeEditor::updateLineNumberAreaWidth(int /*newBlockCount*/) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy != 0) {
        lineNumberArea_->scroll(0, dy);
    } else {
        lineNumberArea_->update(0, rect.y(), lineNumberArea_->width(), rect.height());
    }

    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth(0);
    }
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    lineNumberArea_->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(lineNumberArea_);
    painter.fillRect(event->rect(), tokens_.gutterBg);

    painter.setPen(tokens_.border);
    painter.drawLine(lineNumberArea_->width() - 1, event->rect().top(),
                     lineNumberArea_->width() - 1, event->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int currentBlock = textCursor().blockNumber();

    painter.setFont(font());
    const int lineHeight = fontMetrics().height();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const QString number = QString::number(blockNumber + 1);
            painter.setPen(blockNumber == currentBlock ? tokens_.gutterActiveFg : tokens_.gutterFg);
            painter.drawText(0, top, lineNumberArea_->width() - 7, lineHeight,
                             Qt::AlignRight | Qt::AlignVCenter, number);
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::applyPaletteTokens(const PaletteTokens& tokens) {
    tokens_ = tokens;

    QPalette pal = palette();
    pal.setColor(QPalette::Base, tokens_.editorBg);
    pal.setColor(QPalette::Text, tokens_.editorFg);
    pal.setColor(QPalette::Highlight, tokens_.accent);
    pal.setColor(QPalette::HighlightedText,
                 tokens_.isDark ? QColor(0x14, 0x17, 0x1C) : Qt::white);
    setPalette(pal);

    if (markdownHighlighter_ != nullptr) {
        markdownHighlighter_->updateTokens(tokens_);
    }

    refreshExtraSelections();
    lineNumberArea_->update();
}

void CodeEditor::setEditorFontSize(int pointSize) {
    pointSize_ = std::clamp(pointSize, 7, 48);
    QFont f = font();
    f.setPointSize(pointSize_);
    setFont(f);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);
    updateLineNumberAreaWidth(0);
    lineNumberArea_->update();
}

void CodeEditor::setWordWrapEnabled(bool enabled) {
    setLineWrapMode(enabled ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
}

bool CodeEditor::isWordWrapEnabled() const {
    return lineWrapMode() == QPlainTextEdit::WidgetWidth;
}

void CodeEditor::setMarkdownMode(bool enabled) {
    markdownEnabled_ = enabled;
    const bool allowHighlight = enabled && document()->characterCount() <= kMarkdownHighlightCharLimit;
    if (allowHighlight) {
        if (markdownHighlighter_ == nullptr) {
            markdownHighlighter_ = new MarkdownHighlighter(document(), tokens_);
        }
    } else if (markdownHighlighter_ != nullptr) {
        delete markdownHighlighter_;
        markdownHighlighter_ = nullptr;
    }
}

void CodeEditor::setDocumentMetadata(const QString& filePath,
                                     const QString& encoding,
                                     const QString& lineEnding,
                                     bool markdown) {
    filePath_ = filePath;
    encoding_ = encoding;
    lineEnding_ = lineEnding;
    setMarkdownMode(markdown);
}

void CodeEditor::setSearchHighlights(const QVector<std::pair<int, int>>& spans, int activeIndex) {
    searchSpans_ = spans;
    activeSearchIndex_ = activeIndex;
    refreshExtraSelections();
}

void CodeEditor::clearSearchHighlights() {
    if (searchSpans_.isEmpty() && activeSearchIndex_ == -1) {
        return;
    }
    searchSpans_.clear();
    activeSearchIndex_ = -1;
    refreshExtraSelections();
}

void CodeEditor::refreshExtraSelections() {
    QList<QTextEdit::ExtraSelection> extra;

    if (!isReadOnly()) {
        QTextEdit::ExtraSelection currentLine;
        currentLine.format.setBackground(tokens_.currentLineBg);
        currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
        currentLine.cursor = textCursor();
        currentLine.cursor.clearSelection();
        extra.append(currentLine);
    }

    constexpr int kMaxRenderedMatchHighlights = 4000;
    const int count = qMin(static_cast<int>(searchSpans_.size()), kMaxRenderedMatchHighlights);
    for (int i = 0; i < count; ++i) {
        const auto [startPos, endPos] = searchSpans_[i];
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(i == activeSearchIndex_ ? tokens_.searchActiveBg
                                                         : tokens_.searchMatchBg);
        QTextCursor cursor(document());
        cursor.setPosition(startPos);
        cursor.setPosition(endPos, QTextCursor::KeepAnchor);
        sel.cursor = cursor;
        extra.append(sel);
    }

    setExtraSelections(extra);
    lineNumberArea_->update();
}

void CodeEditor::wheelEvent(QWheelEvent* event) {
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        const int deltaY = event->angleDelta().y();
        if (deltaY > 0) {
            emit zoomRequested(1);
        } else if (deltaY < 0) {
            emit zoomRequested(-1);
        }
        event->accept();
        return;
    }
    QPlainTextEdit::wheelEvent(event);
}

void CodeEditor::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    QPlainTextEdit::dragEnterEvent(event);
}

void CodeEditor::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    QPlainTextEdit::dragMoveEvent(event);
}

void CodeEditor::dropEvent(QDropEvent* event) {
    if (event->mimeData()->hasUrls()) {
        QStringList paths;
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                paths.append(url.toLocalFile());
            }
        }
        if (!paths.isEmpty()) {
            emit filesDropped(paths);
            event->acceptProposedAction();
            return;
        }
    }
    QPlainTextEdit::dropEvent(event);
}

}  // namespace librepad::ui
