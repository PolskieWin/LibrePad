#include "main_window.h"

#include "editor_widget.h"
#include "find_bar.h"
#include "librepad/src/bridge.rs.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QStatusBar>
#include <QStyleHints>
#include <QTabBar>
#include <QTabWidget>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <string>
#include <thread>

namespace librepad::ui {

namespace {

QString fileDialogFilter() {
    return QStringLiteral(
        "Text & Code Files (*.txt *.md *.markdown *.rs *.c *.cpp *.h *.hpp *.py *.js *.ts "
        "*.json *.toml *.yaml *.yml *.xml *.html *.css *.sh);;"
        "Markdown (*.md *.markdown *.mdown);;"
        "Plain Text (*.txt);;"
        "All Files (*)");
}

QString normalizePathKey(const QString& path) {
    QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? info.absoluteFilePath() : canonical;
}

int partitionPointStart(const QVector<std::pair<int, int>>& spans, int cursorPos) {
    int lo = 0;
    int hi = static_cast<int>(spans.size());
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        if (spans[mid].first < cursorPos) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

}  // namespace

MainWindow::MainWindow(const InitialSessionConfig& config,
                       const QStringList& cliFiles,
                       QWidget* parent)
    : QMainWindow(parent),
      themeMode_(config.theme),
      wordWrap_(config.wordWrap),
      fontPointSize_(std::clamp(config.fontPointSize, 7, 48)),
      restoreTabs_(config.restoreTabs),
      showToolbar_(config.showToolbar) {
    setAcceptDrops(true);
    resize(config.windowWidth, config.windowHeight);

    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    tabs_ = new QTabWidget(central);
    tabs_->setTabsClosable(true);
    tabs_->setMovable(true);
    tabs_->setDocumentMode(true);
    tabs_->setElideMode(Qt::ElideRight);
    tabs_->tabBar()->installEventFilter(this);

    findBar_ = new FindBar(central);

    rootLayout->addWidget(tabs_, 1);
    rootLayout->addWidget(findBar_);
    setCentralWidget(central);

    setupMenusAndToolbar();
    setupShortcuts();
    setupStatusBar();

    connect(tabs_, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(tabs_, &QTabWidget::currentChanged, this, &MainWindow::onCurrentTabChanged);

    connect(findBar_, &FindBar::searchParametersChanged,
            this, &MainWindow::refreshSearchMatches);
    connect(findBar_, &FindBar::findNextRequested, this, &MainWindow::findNextMatch);
    connect(findBar_, &FindBar::findPrevRequested, this, &MainWindow::findPrevMatch);
    connect(findBar_, &FindBar::replaceOneRequested, this, &MainWindow::replaceCurrentMatch);
    connect(findBar_, &FindBar::replaceAllRequested, this, &MainWindow::replaceAllMatches);
    connect(findBar_, &FindBar::closed, this, &MainWindow::onFindBarClosed);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (QStyleHints* hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged,
                this, &MainWindow::syncSystemThemeIfNeeded);
    }
#endif

    setThemeMode(themeMode_);

    QStringList initialPaths;
    if (!cliFiles.isEmpty()) {
        initialPaths = cliFiles;
    } else if (restoreTabs_ && !config.openFiles.isEmpty()) {
        for (const QString& p : config.openFiles) {
            if (QFileInfo::exists(p)) {
                initialPaths.append(p);
            }
        }
    }

    if (initialPaths.isEmpty()) {
        newTab();
    } else {
        openFiles(initialPaths);
        if (cliFiles.isEmpty() && config.activeIndex >= 0 &&
            config.activeIndex < tabs_->count()) {
            tabs_->setCurrentIndex(config.activeIndex);
        }
    }

    updateStatusBar();
}

void MainWindow::setupMenusAndToolbar() {
    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    QAction* newAct = fileMenu->addAction(QStringLiteral("&New Tab"), this, &MainWindow::newTab);
    newAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));

    QAction* openAct =
        fileMenu->addAction(QStringLiteral("&Open..."), this, &MainWindow::openFileDialog);
    openAct->setShortcut(QKeySequence::Open);

    QAction* saveAct =
        fileMenu->addAction(QStringLiteral("&Save"), this, &MainWindow::saveCurrentTab);
    saveAct->setShortcut(QKeySequence::Save);

    QAction* saveAsAct =
        fileMenu->addAction(QStringLiteral("Save &As..."), this, &MainWindow::saveCurrentTabAs);
    saveAsAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));

    fileMenu->addSeparator();

    QAction* closeTabAct =
        fileMenu->addAction(QStringLiteral("&Close Tab"), this, &MainWindow::closeCurrentTab);
    closeTabAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));

    restoreSessionAction_ =
        fileMenu->addAction(QStringLiteral("Restore Open Tabs on Launch"));
    restoreSessionAction_->setCheckable(true);
    restoreSessionAction_->setChecked(restoreTabs_);
    connect(restoreSessionAction_, &QAction::toggled, this,
            [this](bool checked) { restoreTabs_ = checked; });

    fileMenu->addSeparator();
    QAction* quitAct = fileMenu->addAction(QStringLiteral("&Quit"), this, &QWidget::close);
    quitAct->setShortcut(QKeySequence::Quit);

    QMenu* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
    QAction* undoAct = editMenu->addAction(QStringLiteral("&Undo"), [this]() {
        if (CodeEditor* ed = currentEditor()) {
            ed->undo();
        }
    });
    undoAct->setShortcut(QKeySequence::Undo);

    QAction* redoAct = editMenu->addAction(QStringLiteral("&Redo"), [this]() {
        if (CodeEditor* ed = currentEditor()) {
            ed->redo();
        }
    });
    redoAct->setShortcut(QKeySequence::Redo);

    editMenu->addSeparator();

    QAction* cutAct = editMenu->addAction(QStringLiteral("Cu&t"), [this]() {
        if (CodeEditor* ed = currentEditor()) {
            ed->cut();
        }
    });
    cutAct->setShortcut(QKeySequence::Cut);

    QAction* copyAct = editMenu->addAction(QStringLiteral("&Copy"), [this]() {
        if (CodeEditor* ed = currentEditor()) {
            ed->copy();
        }
    });
    copyAct->setShortcut(QKeySequence::Copy);

    QAction* pasteAct = editMenu->addAction(QStringLiteral("&Paste"), [this]() {
        if (CodeEditor* ed = currentEditor()) {
            ed->paste();
        }
    });
    pasteAct->setShortcut(QKeySequence::Paste);

    QAction* selectAllAct = editMenu->addAction(QStringLiteral("Select &All"), [this]() {
        if (CodeEditor* ed = currentEditor()) {
            ed->selectAll();
        }
    });
    selectAllAct->setShortcut(QKeySequence::SelectAll);

    editMenu->addSeparator();

    QAction* findAct =
        editMenu->addAction(QStringLiteral("&Find..."), this, &MainWindow::showFindBar);
    findAct->setShortcut(QKeySequence::Find);

    QAction* replaceAct =
        editMenu->addAction(QStringLiteral("&Replace..."), this, &MainWindow::showReplaceBar);
    replaceAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));

    QAction* findNextAct =
        editMenu->addAction(QStringLiteral("Find &Next"), this, &MainWindow::findNextMatch);
    findNextAct->setShortcut(QKeySequence(Qt::Key_F3));

    QAction* findPrevAct =
        editMenu->addAction(QStringLiteral("Find &Previous"), this, &MainWindow::findPrevMatch);
    findPrevAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3));

    QMenu* viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    wordWrapAction_ = viewMenu->addAction(QStringLiteral("&Word Wrap"));
    wordWrapAction_->setCheckable(true);
    wordWrapAction_->setChecked(wordWrap_);
    wordWrapAction_->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Z));
    connect(wordWrapAction_, &QAction::toggled, this, &MainWindow::setWordWrap);

    showToolbarAction_ = viewMenu->addAction(QStringLiteral("Show &Toolbar"));
    showToolbarAction_->setCheckable(true);
    showToolbarAction_->setChecked(showToolbar_);
    connect(showToolbarAction_, &QAction::toggled, this, &MainWindow::toggleToolbar);

    viewMenu->addSeparator();
    QAction* zoomInAct = viewMenu->addAction(QStringLiteral("Zoom &In"), this, &MainWindow::zoomIn);
    zoomInAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Equal));

    QAction* zoomOutAct =
        viewMenu->addAction(QStringLiteral("Zoom &Out"), this, &MainWindow::zoomOut);
    zoomOutAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));

    QAction* resetZoomAct =
        viewMenu->addAction(QStringLiteral("&Reset Zoom"), this, &MainWindow::resetZoom);
    resetZoomAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));

    viewMenu->addSeparator();
    QMenu* themeMenu = viewMenu->addMenu(QStringLiteral("&Theme"));
    themeGroup_ = new QActionGroup(this);
    themeGroup_->setExclusive(true);

    themeSystemAction_ = themeMenu->addAction(QStringLiteral("&System"));
    themeSystemAction_->setCheckable(true);
    themeGroup_->addAction(themeSystemAction_);
    connect(themeSystemAction_, &QAction::triggered, this,
            [this]() { setThemeMode(ThemeMode::System); });

    themeDarkAction_ = themeMenu->addAction(QStringLiteral("&Dark"));
    themeDarkAction_->setCheckable(true);
    themeGroup_->addAction(themeDarkAction_);
    connect(themeDarkAction_, &QAction::triggered, this,
            [this]() { setThemeMode(ThemeMode::Dark); });

    themeLightAction_ = themeMenu->addAction(QStringLiteral("&Light"));
    themeLightAction_->setCheckable(true);
    themeGroup_->addAction(themeLightAction_);
    connect(themeLightAction_, &QAction::triggered, this,
            [this]() { setThemeMode(ThemeMode::Light); });

    QAction* cycleThemeAct =
        viewMenu->addAction(QStringLiteral("Cycle &Theme"), this, &MainWindow::cycleThemeMode);
    cycleThemeAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));

    QMenu* helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
    helpMenu->addAction(QStringLiteral("&About LibrePad"), this, &MainWindow::showAboutDialog);

    mainToolBar_ = addToolBar(QStringLiteral("Main"));
    mainToolBar_->setMovable(false);
    mainToolBar_->addAction(newAct);
    mainToolBar_->addAction(openAct);
    mainToolBar_->addAction(saveAct);
    mainToolBar_->addSeparator();
    mainToolBar_->addAction(findAct);
    mainToolBar_->addAction(wordWrapAction_);
    mainToolBar_->addAction(cycleThemeAct);
    mainToolBar_->setVisible(showToolbar_);
}

void MainWindow::setupShortcuts() {
    auto* newShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_N), this);
    connect(newShortcut, &QShortcut::activated, this, &MainWindow::newTab);

    auto* nextTabShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Tab), this);
    connect(nextTabShortcut, &QShortcut::activated, this, &MainWindow::cycleTabForward);

    auto* prevTabShortcut =
        new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), this);
    connect(prevTabShortcut, &QShortcut::activated, this, &MainWindow::cycleTabBackward);

    auto* zoomPlusShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Plus), this);
    connect(zoomPlusShortcut, &QShortcut::activated, this, &MainWindow::zoomIn);
}

void MainWindow::setupStatusBar() {
    cursorPosLabel_ = new QLabel(QStringLiteral("Ln 1, Col 1"), this);
    charCountLabel_ = new QLabel(QStringLiteral("0 chars"), this);

    encodingBtn_ = new QPushButton(QStringLiteral("UTF-8"), this);
    encodingBtn_->setFlat(true);
    encodingBtn_->setToolTip(QStringLiteral("Click to toggle UTF-8 / UTF-8 BOM"));
    connect(encodingBtn_, &QPushButton::clicked, this, &MainWindow::toggleEncoding);

    eolBtn_ = new QPushButton(QStringLiteral("LF"), this);
    eolBtn_->setFlat(true);
    eolBtn_->setToolTip(QStringLiteral("Click to toggle LF / CRLF"));
    connect(eolBtn_, &QPushButton::clicked, this, &MainWindow::toggleLineEnding);

    themeBtn_ = new QPushButton(QStringLiteral("Theme: System"), this);
    themeBtn_->setFlat(true);
    themeBtn_->setToolTip(QStringLiteral("Click to cycle System / Dark / Light theme"));
    connect(themeBtn_, &QPushButton::clicked, this, &MainWindow::cycleThemeMode);

    statusBar()->addPermanentWidget(cursorPosLabel_);
    statusBar()->addPermanentWidget(charCountLabel_);
    statusBar()->addPermanentWidget(encodingBtn_);
    statusBar()->addPermanentWidget(eolBtn_);
    statusBar()->addPermanentWidget(themeBtn_);
}

CodeEditor* MainWindow::currentEditor() const {
    return qobject_cast<CodeEditor*>(tabs_->currentWidget());
}

CodeEditor* MainWindow::editorAt(int index) const {
    return qobject_cast<CodeEditor*>(tabs_->widget(index));
}

int MainWindow::findTabByPath(const QString& path) const {
    const QString targetKey = normalizePathKey(path);
    for (int i = 0; i < tabs_->count(); ++i) {
        if (CodeEditor* ed = editorAt(i)) {
            if (!ed->filePath().isEmpty() && normalizePathKey(ed->filePath()) == targetKey) {
                return i;
            }
        }
    }
    return -1;
}

void MainWindow::createTab(const QString& title,
                           const QString& filePath,
                           const QString& content,
                           const QString& encoding,
                           const QString& lineEnding,
                           bool isMarkdown) {
    const PaletteTokens tokens = resolvePalette(themeMode_);
    auto* editor = new CodeEditor(tokens, fontPointSize_, tabs_);
    editor->setWordWrapEnabled(wordWrap_);
    editor->setUpdatesEnabled(false);
    editor->setPlainText(content);
    editor->document()->setModified(false);
    editor->setDocumentMetadata(filePath, encoding, lineEnding, isMarkdown);
    editor->setUpdatesEnabled(true);

    connect(editor, &QPlainTextEdit::cursorPositionChanged, this, &MainWindow::updateStatusBar);
    connect(editor, &QPlainTextEdit::textChanged, this, [this, editor]() {
        const int idx = tabs_->indexOf(editor);
        if (idx >= 0) {
            updateTabTitle(idx);
        }
        if (editor == currentEditor()) {
            updateStatusBar();
            if (findBar_->isVisible()) {
                refreshSearchMatches();
            }
        }
    });
    connect(editor->document(), &QTextDocument::modificationChanged, this,
            [this, editor](bool) {
                const int idx = tabs_->indexOf(editor);
                if (idx >= 0) {
                    updateTabTitle(idx);
                }
            });
    connect(editor, &CodeEditor::filesDropped, this, &MainWindow::openFiles);
    connect(editor, &CodeEditor::zoomRequested, this, &MainWindow::adjustZoom);

    const int index = tabs_->addTab(editor, title);
    tabs_->setCurrentIndex(index);
    updateTabTitle(index);
    editor->setFocus();
}

void MainWindow::newTab() {
#ifdef Q_OS_WIN
    const QString defaultEol = QStringLiteral("CRLF");
#else
    const QString defaultEol = QStringLiteral("LF");
#endif
    createTab(QStringLiteral("Untitled"),
              QString(),
              QString(),
              QStringLiteral("UTF-8"),
              defaultEol,
              false);
}

void MainWindow::openFileDialog() {
    QString startDir = QDir::homePath();
    if (CodeEditor* ed = currentEditor(); ed != nullptr && !ed->filePath().isEmpty()) {
        startDir = QFileInfo(ed->filePath()).absolutePath();
    }

    const QStringList paths = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Open Files"), startDir, fileDialogFilter());
    if (!paths.isEmpty()) {
        openFiles(paths);
    }
}

void MainWindow::openFiles(const QStringList& paths) {
    for (const QString& rawPath : paths) {
        if (rawPath.trimmed().isEmpty()) {
            continue;
        }
        const int existing = findTabByPath(rawPath);
        if (existing >= 0) {
            tabs_->setCurrentIndex(existing);
            continue;
        }
        openSingleFileAsync(rawPath);
    }
}

void MainWindow::openSingleFileAsync(const QString& path) {
    const QString absPath = QFileInfo(path).absoluteFilePath();
    QPointer<MainWindow> self(this);

    std::thread([self, absPath]() {
        const std::string utf8Path = absPath.toStdString();
        const librepad::LoadedFileData loaded = librepad::core_load_file(utf8Path);

        const bool ok = loaded.ok;
        const QString err = QString::fromUtf8(loaded.error.data(), loaded.error.size());
        const QString content = QString::fromUtf8(loaded.content.data(), loaded.content.size());
        const QString enc = QString::fromUtf8(loaded.encoding.data(), loaded.encoding.size());
        const QString eol =
            QString::fromUtf8(loaded.line_ending.data(), loaded.line_ending.size());
        const bool isMd = loaded.is_markdown;

        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, absPath, ok, err, content, enc, eol, isMd]() {
                if (self) {
                    self->finishAsyncFileLoad(absPath, ok, err, content, enc, eol, isMd);
                }
            },
            Qt::QueuedConnection);
    }).detach();
}

void MainWindow::finishAsyncFileLoad(const QString& path,
                                     bool ok,
                                     const QString& error,
                                     const QString& content,
                                     const QString& encoding,
                                     const QString& lineEnding,
                                     bool isMarkdown) {
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Open Failed"), error);
        return;
    }

    const int existing = findTabByPath(path);
    if (existing >= 0) {
        tabs_->setCurrentIndex(existing);
        return;
    }

    // Replace a single pristine Untitled tab rather than leaving an empty stray tab.
    if (tabs_->count() == 1) {
        if (CodeEditor* ed = editorAt(0);
            ed != nullptr && ed->filePath().isEmpty() && !ed->document()->isModified() &&
            ed->document()->isEmpty()) {
            ed->setUpdatesEnabled(false);
            ed->setPlainText(content);
            ed->document()->setModified(false);
            ed->setDocumentMetadata(path, encoding, lineEnding, isMarkdown);
            ed->setUpdatesEnabled(true);
            updateTabTitle(0);
            updateStatusBar();
            return;
        }
    }

    createTab(QFileInfo(path).fileName(), path, content, encoding, lineEnding, isMarkdown);
}

void MainWindow::saveCurrentTab() {
    const int idx = tabs_->currentIndex();
    if (idx >= 0) {
        saveTab(idx, false);
    }
}

void MainWindow::saveCurrentTabAs() {
    const int idx = tabs_->currentIndex();
    if (idx >= 0) {
        saveTab(idx, true);
    }
}

bool MainWindow::saveTab(int index, bool forceSaveAs) {
    CodeEditor* ed = editorAt(index);
    if (ed == nullptr) {
        return false;
    }

    QString targetPath = ed->filePath();
    if (forceSaveAs || targetPath.isEmpty()) {
        const QString defaultDir =
            targetPath.isEmpty() ? QDir::homePath() : QFileInfo(targetPath).absolutePath();
        const QString chosen = QFileDialog::getSaveFileName(
            this, QStringLiteral("Save File"), defaultDir, fileDialogFilter());
        if (chosen.isEmpty()) {
            return false;
        }
        targetPath = QFileInfo(chosen).absoluteFilePath();
    }

    const std::string utf8Path = targetPath.toStdString();
    const std::string utf8Body = ed->toPlainText().toStdString();
    const std::string utf8Enc = ed->encoding().toStdString();
    const std::string utf8Eol = ed->lineEnding().toStdString();

    const librepad::SaveResult res =
        librepad::core_save_file(utf8Path, utf8Body, utf8Enc, utf8Eol);
    if (!res.ok) {
        const QString err = QString::fromUtf8(res.error.data(), res.error.size());
        QMessageBox::critical(this, QStringLiteral("Save Failed"), err);
        return false;
    }

    ed->setFilePath(targetPath);
    ed->setMarkdownMode(librepad::core_is_markdown_path(utf8Path));
    ed->document()->setModified(false);
    updateTabTitle(index);
    if (index == tabs_->currentIndex()) {
        updateStatusBar();
    }
    statusBar()->showMessage(
        QStringLiteral("Saved %1").arg(QFileInfo(targetPath).fileName()), 2500);
    return true;
}

bool MainWindow::confirmDiscardIfModified(int index) {
    CodeEditor* ed = editorAt(index);
    if (ed == nullptr || !ed->document()->isModified()) {
        return true;
    }

    tabs_->setCurrentIndex(index);
    const QString name =
        ed->filePath().isEmpty() ? QStringLiteral("Untitled")
                                 : QFileInfo(ed->filePath()).fileName();
    const QMessageBox::StandardButton choice = QMessageBox::question(
        this,
        QStringLiteral("Unsaved Changes"),
        QStringLiteral("Save changes to \"%1\" before closing?").arg(name),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (choice == QMessageBox::Save) {
        return saveTab(index, false);
    }
    return choice == QMessageBox::Discard;
}

void MainWindow::closeTab(int index) {
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    if (!confirmDiscardIfModified(index)) {
        return;
    }

    QWidget* widget = tabs_->widget(index);
    tabs_->removeTab(index);
    delete widget;

    if (tabs_->count() == 0) {
        newTab();
    }
}

void MainWindow::closeCurrentTab() {
    closeTab(tabs_->currentIndex());
}

void MainWindow::cycleTabForward() {
    const int count = tabs_->count();
    if (count > 1) {
        tabs_->setCurrentIndex((tabs_->currentIndex() + 1) % count);
    }
}

void MainWindow::cycleTabBackward() {
    const int count = tabs_->count();
    if (count > 1) {
        tabs_->setCurrentIndex((tabs_->currentIndex() - 1 + count) % count);
    }
}

void MainWindow::updateTabTitle(int index) {
    CodeEditor* ed = editorAt(index);
    if (ed == nullptr) {
        return;
    }
    const QString baseName =
        ed->filePath().isEmpty() ? QStringLiteral("Untitled")
                                 : QFileInfo(ed->filePath()).fileName();
    const bool modified = ed->document()->isModified();
    const QString tabText = modified ? QStringLiteral("*%1").arg(baseName) : baseName;

    tabs_->setTabText(index, tabText);
    tabs_->setTabToolTip(
        index, ed->filePath().isEmpty() ? QStringLiteral("Unsaved buffer") : ed->filePath());

    if (index == tabs_->currentIndex()) {
        setWindowTitle(QStringLiteral("%1 - LibrePad").arg(tabText));
    }
}

void MainWindow::showFindBar() {
    QString selected;
    if (CodeEditor* ed = currentEditor()) {
        selected = ed->textCursor().selectedText();
    }
    findBar_->openFind(selected);
    refreshSearchMatches();
}

void MainWindow::showReplaceBar() {
    QString selected;
    if (CodeEditor* ed = currentEditor()) {
        selected = ed->textCursor().selectedText();
    }
    findBar_->openReplace(selected);
    refreshSearchMatches();
}

void MainWindow::refreshSearchMatches() {
    cachedMatches_.clear();
    activeMatchIndex_ = -1;

    CodeEditor* ed = currentEditor();
    if (ed == nullptr) {
        return;
    }

    const QString query = findBar_->queryText();
    if (query.isEmpty()) {
        ed->clearSearchHighlights();
        findBar_->setStatus(QString(), false);
        return;
    }

    const std::string utf8Text = ed->toPlainText().toStdString();
    const std::string utf8Query = query.toStdString();
    const librepad::SearchResult res = librepad::core_find_all(
        utf8Text, utf8Query, findBar_->isCaseSensitive(), findBar_->isRegexEnabled());

    if (!res.ok) {
        ed->clearSearchHighlights();
        const QString err = QString::fromUtf8(res.error.data(), res.error.size());
        findBar_->setStatus(QStringLiteral("Invalid regex"), true);
        findBar_->setToolTip(err);
        return;
    }
    findBar_->setToolTip(QString());

    cachedMatches_.reserve(static_cast<int>(res.matches.size()));
    for (const librepad::MatchSpan& m : res.matches) {
        cachedMatches_.push_back(
            {static_cast<int>(m.utf16_start), static_cast<int>(m.utf16_end)});
    }

    if (cachedMatches_.isEmpty()) {
        ed->clearSearchHighlights();
        findBar_->setStatus(QStringLiteral("0 matches"), false);
        return;
    }

    const int cursorPos = ed->textCursor().selectionStart();
    const int idx = partitionPointStart(cachedMatches_, cursorPos);
    activeMatchIndex_ = (idx < cachedMatches_.size()) ? idx : 0;

    ed->setSearchHighlights(cachedMatches_, activeMatchIndex_);
    findBar_->setStatus(
        QStringLiteral("%1 / %2").arg(activeMatchIndex_ + 1).arg(cachedMatches_.size()), false);
}

void MainWindow::findNextMatch() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr) {
        return;
    }
    if (!findBar_->isVisible()) {
        showFindBar();
        return;
    }
    if (cachedMatches_.isEmpty()) {
        refreshSearchMatches();
        if (cachedMatches_.isEmpty()) {
            return;
        }
    }

    const int cursorPos = ed->textCursor().selectionEnd();
    const int idx = partitionPointStart(cachedMatches_, cursorPos);
    activeMatchIndex_ = (idx < cachedMatches_.size()) ? idx : 0;

    const auto [startPos, endPos] = cachedMatches_[activeMatchIndex_];
    QTextCursor cursor = ed->textCursor();
    cursor.setPosition(startPos);
    cursor.setPosition(endPos, QTextCursor::KeepAnchor);
    ed->setTextCursor(cursor);
    ed->centerCursor();
    ed->setSearchHighlights(cachedMatches_, activeMatchIndex_);

    findBar_->setStatus(
        QStringLiteral("%1 / %2").arg(activeMatchIndex_ + 1).arg(cachedMatches_.size()), false);
}

void MainWindow::findPrevMatch() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr) {
        return;
    }
    if (!findBar_->isVisible()) {
        showFindBar();
        return;
    }
    if (cachedMatches_.isEmpty()) {
        refreshSearchMatches();
        if (cachedMatches_.isEmpty()) {
            return;
        }
    }

    const int cursorPos = ed->textCursor().selectionStart();
    const int idx = partitionPointStart(cachedMatches_, cursorPos);
    activeMatchIndex_ = (idx > 0) ? (idx - 1) : (static_cast<int>(cachedMatches_.size()) - 1);

    const auto [startPos, endPos] = cachedMatches_[activeMatchIndex_];
    QTextCursor cursor = ed->textCursor();
    cursor.setPosition(startPos);
    cursor.setPosition(endPos, QTextCursor::KeepAnchor);
    ed->setTextCursor(cursor);
    ed->centerCursor();
    ed->setSearchHighlights(cachedMatches_, activeMatchIndex_);

    findBar_->setStatus(
        QStringLiteral("%1 / %2").arg(activeMatchIndex_ + 1).arg(cachedMatches_.size()), false);
}

void MainWindow::replaceCurrentMatch() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr || findBar_->queryText().isEmpty()) {
        return;
    }
    if (cachedMatches_.isEmpty()) {
        refreshSearchMatches();
        if (cachedMatches_.isEmpty()) {
            return;
        }
    }

    QTextCursor cursor = ed->textCursor();
    const int selStart = cursor.selectionStart();
    const int selEnd = cursor.selectionEnd();
    bool cursorOnMatch = false;
    for (int i = 0; i < cachedMatches_.size(); ++i) {
        if (cachedMatches_[i].first == selStart && cachedMatches_[i].second == selEnd) {
            cursorOnMatch = true;
            break;
        }
    }

    if (!cursorOnMatch) {
        findNextMatch();
        return;
    }

    const std::string selectedUtf8 = cursor.selectedText().toStdString();
    const std::string queryUtf8 = findBar_->queryText().toStdString();
    const std::string replUtf8 = findBar_->replaceText().toStdString();

    const librepad::SingleReplaceResult res = librepad::core_expand_single_replacement(
        selectedUtf8, queryUtf8, replUtf8, findBar_->isCaseSensitive(),
        findBar_->isRegexEnabled());

    if (!res.ok) {
        findBar_->setStatus(QStringLiteral("Invalid regex"), true);
        return;
    }

    const QString replacement =
        QString::fromUtf8(res.replacement.data(), res.replacement.size());
    cursor.beginEditBlock();
    cursor.insertText(replacement);
    cursor.endEditBlock();
    ed->setTextCursor(cursor);

    refreshSearchMatches();
    if (!cachedMatches_.isEmpty()) {
        findNextMatch();
    }
}

void MainWindow::replaceAllMatches() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr || findBar_->queryText().isEmpty()) {
        return;
    }

    const std::string bodyUtf8 = ed->toPlainText().toStdString();
    const std::string queryUtf8 = findBar_->queryText().toStdString();
    const std::string replUtf8 = findBar_->replaceText().toStdString();

    const librepad::ReplaceAllResult res = librepad::core_replace_all(
        bodyUtf8, queryUtf8, replUtf8, findBar_->isCaseSensitive(),
        findBar_->isRegexEnabled());

    if (!res.ok) {
        findBar_->setStatus(QStringLiteral("Invalid regex"), true);
        return;
    }
    if (res.replaced_count == 0) {
        findBar_->setStatus(QStringLiteral("0 replaced"), false);
        return;
    }

    const QString updated = QString::fromUtf8(res.new_text.data(), res.new_text.size());
    QTextCursor cursor(ed->document());
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.insertText(updated);
    cursor.endEditBlock();

    refreshSearchMatches();
    findBar_->setStatus(QStringLiteral("Replaced %1").arg(res.replaced_count), false);
}

void MainWindow::onFindBarClosed() {
    if (CodeEditor* ed = currentEditor()) {
        ed->clearSearchHighlights();
        ed->setFocus();
    }
}

void MainWindow::zoomIn() {
    adjustZoom(1);
}

void MainWindow::zoomOut() {
    adjustZoom(-1);
}

void MainWindow::resetZoom() {
    fontPointSize_ = 11;
    applyFontSizeToAllTabs();
}

void MainWindow::adjustZoom(int deltaPoints) {
    const int next = std::clamp(fontPointSize_ + deltaPoints, 7, 48);
    if (next == fontPointSize_) {
        return;
    }
    fontPointSize_ = next;
    applyFontSizeToAllTabs();
}

void MainWindow::applyFontSizeToAllTabs() {
    for (int i = 0; i < tabs_->count(); ++i) {
        if (CodeEditor* ed = editorAt(i)) {
            ed->setEditorFontSize(fontPointSize_);
        }
    }
}

void MainWindow::setWordWrap(bool enabled) {
    wordWrap_ = enabled;
    if (wordWrapAction_->isChecked() != enabled) {
        wordWrapAction_->setChecked(enabled);
    }
    for (int i = 0; i < tabs_->count(); ++i) {
        if (CodeEditor* ed = editorAt(i)) {
            ed->setWordWrapEnabled(enabled);
        }
    }
}

void MainWindow::setThemeMode(ThemeMode mode) {
    themeMode_ = mode;
    applyApplicationTheme(mode);

    themeSystemAction_->setChecked(mode == ThemeMode::System);
    themeDarkAction_->setChecked(mode == ThemeMode::Dark);
    themeLightAction_->setChecked(mode == ThemeMode::Light);

    const PaletteTokens tokens = resolvePalette(mode);
    for (int i = 0; i < tabs_->count(); ++i) {
        if (CodeEditor* ed = editorAt(i)) {
            ed->applyPaletteTokens(tokens);
        }
    }
    if (themeBtn_ != nullptr) {
        themeBtn_->setText(QStringLiteral("Theme: %1").arg(themeModeLabel(mode)));
    }
}

void MainWindow::cycleThemeMode() {
    switch (themeMode_) {
        case ThemeMode::System:
            setThemeMode(ThemeMode::Dark);
            break;
        case ThemeMode::Dark:
            setThemeMode(ThemeMode::Light);
            break;
        case ThemeMode::Light:
            setThemeMode(ThemeMode::System);
            break;
    }
}

void MainWindow::syncSystemThemeIfNeeded() {
    if (themeMode_ == ThemeMode::System) {
        setThemeMode(ThemeMode::System);
    }
}

void MainWindow::toggleToolbar(bool visible) {
    showToolbar_ = visible;
    if (mainToolBar_ != nullptr) {
        mainToolBar_->setVisible(visible);
    }
}

void MainWindow::toggleEncoding() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr) {
        return;
    }
    const QString next =
        (ed->encoding() == QLatin1String("UTF-8")) ? QStringLiteral("UTF-8 BOM")
                                                   : QStringLiteral("UTF-8");
    ed->setEncoding(next);
    ed->document()->setModified(true);
    updateStatusBar();
}

void MainWindow::toggleLineEnding() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr) {
        return;
    }
    const QString next =
        (ed->lineEnding() == QLatin1String("LF")) ? QStringLiteral("CRLF")
                                                  : QStringLiteral("LF");
    ed->setLineEnding(next);
    ed->document()->setModified(true);
    updateStatusBar();
}

void MainWindow::onCurrentTabChanged(int index) {
    if (index >= 0) {
        updateTabTitle(index);
    }
    updateStatusBar();
    if (findBar_->isVisible()) {
        refreshSearchMatches();
    }
}

void MainWindow::updateStatusBar() {
    CodeEditor* ed = currentEditor();
    if (ed == nullptr) {
        return;
    }

    const QTextCursor cur = ed->textCursor();
    const int line = cur.blockNumber() + 1;
    const int col = cur.positionInBlock() + 1;
    cursorPosLabel_->setText(QStringLiteral("Ln %1, Col %2").arg(line).arg(col));

    const std::string utf8Text = ed->toPlainText().toStdString();
    const librepad::TextStatsData stats = librepad::core_text_stats(utf8Text);
    charCountLabel_->setText(QStringLiteral("%1 chars").arg(stats.char_count));

    encodingBtn_->setText(ed->encoding());
    eolBtn_->setText(ed->lineEnding());
}

void MainWindow::showAboutDialog() {
    QMessageBox::about(
        this,
        QStringLiteral("About LibrePad"),
        QStringLiteral(
            "<b>LibrePad v1.00</b><br><br>"
            "Ultra-lightweight, zero-bloat plain-text &amp; Markdown editor built with "
            "Rust + Qt6 Widgets.<br><br>"
            "No telemetry. No cloud sync. No web engine."));
}

void MainWindow::persistSession() {
    librepad::SessionData data;
    data.restore_tabs = restoreTabs_;
    data.active_index = static_cast<size_t>(std::max(0, tabs_->currentIndex()));
    data.theme = rust::String(themeModeToString(themeMode_).toStdString());
    data.word_wrap = wordWrap_;
    data.font_point_size = fontPointSize_;
    data.show_toolbar = showToolbar_;
    data.window_width = width();
    data.window_height = height();

    if (restoreTabs_) {
        for (int i = 0; i < tabs_->count(); ++i) {
            if (CodeEditor* ed = editorAt(i); ed != nullptr && !ed->filePath().isEmpty()) {
                data.open_files.push_back(rust::String(ed->filePath().toStdString()));
            }
        }
    }

    librepad::core_save_session(data);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    for (int i = 0; i < tabs_->count(); ++i) {
        if (!confirmDiscardIfModified(i)) {
            event->ignore();
            return;
        }
    }
    persistSession();
    event->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    QMainWindow::dragEnterEvent(event);
}

void MainWindow::dropEvent(QDropEvent* event) {
    if (event->mimeData()->hasUrls()) {
        QStringList paths;
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                paths.append(url.toLocalFile());
            }
        }
        if (!paths.isEmpty()) {
            openFiles(paths);
            event->acceptProposedAction();
            return;
        }
    }
    QMainWindow::dropEvent(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == tabs_->tabBar() && event->type() == QEvent::MouseButtonRelease) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::MiddleButton) {
            const int idx = tabs_->tabBar()->tabAt(mouseEvent->pos());
            if (idx >= 0) {
                closeTab(idx);
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

}  // namespace librepad::ui
