#pragma once

#include "theme.h"

#include <QMainWindow>
#include <QVector>

#include <utility>

class QAction;
class QActionGroup;
class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QPushButton;
class QTabWidget;
class QToolBar;

namespace librepad::ui {

class CodeEditor;
class FindBar;

struct InitialSessionConfig {
    bool restoreTabs = true;
    QStringList openFiles;
    int activeIndex = 0;
    ThemeMode theme = ThemeMode::System;
    bool wordWrap = false;
    int fontPointSize = 11;
    bool showToolbar = false;
    int windowWidth = 1080;
    int windowHeight = 720;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const InitialSessionConfig& config,
                        const QStringList& cliFiles,
                        QWidget* parent = nullptr);

    void openFiles(const QStringList& paths);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void newTab();
    void openFileDialog();
    void saveCurrentTab();
    void saveCurrentTabAs();
    void closeTab(int index);
    void closeCurrentTab();
    void cycleTabForward();
    void cycleTabBackward();

    void showFindBar();
    void showReplaceBar();
    void refreshSearchMatches();
    void findNextMatch();
    void findPrevMatch();
    void replaceCurrentMatch();
    void replaceAllMatches();
    void onFindBarClosed();

    void zoomIn();
    void zoomOut();
    void resetZoom();
    void adjustZoom(int deltaPoints);

    void setWordWrap(bool enabled);
    void setThemeMode(ThemeMode mode);
    void cycleThemeMode();
    void toggleToolbar(bool visible);
    void toggleEncoding();
    void toggleLineEnding();
    void showAboutDialog();

    void onCurrentTabChanged(int index);
    void updateStatusBar();
    void syncSystemThemeIfNeeded();

private:
    void setupMenusAndToolbar();
    void setupShortcuts();
    void setupStatusBar();

    CodeEditor* currentEditor() const;
    CodeEditor* editorAt(int index) const;
    int findTabByPath(const QString& canonicalOrAbsPath) const;

    void createTab(const QString& title,
                   const QString& filePath,
                   const QString& content,
                   const QString& encoding,
                   const QString& lineEnding,
                   bool isMarkdown);

    void openSingleFileAsync(const QString& path);
    void finishAsyncFileLoad(const QString& path,
                             bool ok,
                             const QString& error,
                             const QString& content,
                             const QString& encoding,
                             const QString& lineEnding,
                             bool isMarkdown);

    bool saveTab(int index, bool forceSaveAs);
    bool confirmDiscardIfModified(int index);
    void updateTabTitle(int index);
    void applyFontSizeToAllTabs();
    void persistSession();

    QVector<std::pair<int, int>> cachedMatches_;
    int activeMatchIndex_ = -1;

    QTabWidget* tabs_ = nullptr;
    FindBar* findBar_ = nullptr;
    QToolBar* mainToolBar_ = nullptr;

    QAction* wordWrapAction_ = nullptr;
    QAction* showToolbarAction_ = nullptr;
    QAction* restoreSessionAction_ = nullptr;
    QActionGroup* themeGroup_ = nullptr;
    QAction* themeSystemAction_ = nullptr;
    QAction* themeDarkAction_ = nullptr;
    QAction* themeLightAction_ = nullptr;

    QLabel* cursorPosLabel_ = nullptr;
    QLabel* charCountLabel_ = nullptr;
    QPushButton* encodingBtn_ = nullptr;
    QPushButton* eolBtn_ = nullptr;
    QPushButton* themeBtn_ = nullptr;

    ThemeMode themeMode_ = ThemeMode::System;
    bool wordWrap_ = false;
    int fontPointSize_ = 11;
    bool restoreTabs_ = true;
    bool showToolbar_ = false;
};

}  // namespace librepad::ui
