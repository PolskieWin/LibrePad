#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;

namespace librepad::ui {

class FindBar final : public QWidget {
    Q_OBJECT

public:
    explicit FindBar(QWidget* parent = nullptr);

    void openFind(const QString& initialQuery);
    void openReplace(const QString& initialQuery);
    void closeBar();

    QString queryText() const;
    QString replaceText() const;
    bool isCaseSensitive() const;
    bool isRegexEnabled() const;

    void setStatus(const QString& text, bool isError);

signals:
    void searchParametersChanged();
    void findNextRequested();
    void findPrevRequested();
    void replaceOneRequested();
    void replaceAllRequested();
    void closed();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setReplaceVisible(bool visible);

    QLineEdit* findInput_;
    QLineEdit* replaceInput_;
    QWidget* replaceRow_;
    QToolButton* caseBtn_;
    QToolButton* regexBtn_;
    QToolButton* toggleReplaceBtn_;
    QLabel* statusLabel_;
    QToolButton* prevBtn_;
    QToolButton* nextBtn_;
    QToolButton* closeBtn_;
    QPushButton* replaceBtn_;
    QPushButton* replaceAllBtn_;
};

}  // namespace librepad::ui
