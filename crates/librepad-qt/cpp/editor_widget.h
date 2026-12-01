#pragma once

#include "markdown_highlighter.h"
#include "theme.h"

#include <QPlainTextEdit>
#include <QStringList>
#include <QVector>

#include <utility>

class QDragEnterEvent;
class QDropEvent;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;

namespace librepad::ui {

class LineNumberArea;

class CodeEditor final : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit CodeEditor(const PaletteTokens& tokens, int pointSize, QWidget* parent = nullptr);

    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);

    void applyPaletteTokens(const PaletteTokens& tokens);
    void setEditorFontSize(int pointSize);
    int editorFontSize() const { return pointSize_; }

    void setWordWrapEnabled(bool enabled);
    bool isWordWrapEnabled() const;

    void setMarkdownMode(bool enabled);
    bool isMarkdownMode() const { return markdownEnabled_; }

    void setDocumentMetadata(const QString& filePath,
                             const QString& encoding,
                             const QString& lineEnding,
                             bool markdown);

    QString filePath() const { return filePath_; }
    void setFilePath(const QString& path) { filePath_ = path; }

    QString encoding() const { return encoding_; }
    void setEncoding(const QString& encoding) { encoding_ = encoding; }

    QString lineEnding() const { return lineEnding_; }
    void setLineEnding(const QString& lineEnding) { lineEnding_ = lineEnding; }

    void setSearchHighlights(const QVector<std::pair<int, int>>& spans, int activeIndex);
    void clearSearchHighlights();

signals:
    void filesDropped(const QStringList& paths);
    void zoomRequested(int deltaPoints);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);
    void refreshExtraSelections();

private:
    LineNumberArea* lineNumberArea_;
    MarkdownHighlighter* markdownHighlighter_ = nullptr;
    PaletteTokens tokens_;
    int pointSize_ = 11;
    bool markdownEnabled_ = false;

    QString filePath_;
    QString encoding_ = QStringLiteral("UTF-8");
    QString lineEnding_;

    QVector<std::pair<int, int>> searchSpans_;
    int activeSearchIndex_ = -1;
};

class LineNumberArea final : public QWidget {
public:
    explicit LineNumberArea(CodeEditor* editor) : QWidget(editor), editor_(editor) {}

    QSize sizeHint() const override {
        return QSize(editor_->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        editor_->lineNumberAreaPaintEvent(event);
    }

private:
    CodeEditor* editor_;
};

}  // namespace librepad::ui
