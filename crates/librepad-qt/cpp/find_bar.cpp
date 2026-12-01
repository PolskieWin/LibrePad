#include "find_bar.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace librepad::ui {

FindBar::FindBar(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 6, 8, 6);
    root->setSpacing(4);

    auto* findRow = new QHBoxLayout();
    findRow->setSpacing(4);

    toggleReplaceBtn_ = new QToolButton(this);
    toggleReplaceBtn_->setText(QStringLiteral(">"));
    toggleReplaceBtn_->setToolTip(QStringLiteral("Toggle Replace"));
    toggleReplaceBtn_->setCheckable(true);

    findInput_ = new QLineEdit(this);
    findInput_->setPlaceholderText(QStringLiteral("Find..."));
    findInput_->setClearButtonEnabled(true);
    findInput_->installEventFilter(this);

    caseBtn_ = new QToolButton(this);
    caseBtn_->setText(QStringLiteral("Aa"));
    caseBtn_->setToolTip(QStringLiteral("Match Case"));
    caseBtn_->setCheckable(true);

    regexBtn_ = new QToolButton(this);
    regexBtn_->setText(QStringLiteral(".*"));
    regexBtn_->setToolTip(QStringLiteral("Regular Expression"));
    regexBtn_->setCheckable(true);

    statusLabel_ = new QLabel(this);
    statusLabel_->setMinimumWidth(84);
    statusLabel_->setAlignment(Qt::AlignCenter);

    prevBtn_ = new QToolButton(this);
    prevBtn_->setText(QStringLiteral("Prev"));
    prevBtn_->setToolTip(QStringLiteral("Previous Match (Shift+F3)"));

    nextBtn_ = new QToolButton(this);
    nextBtn_->setText(QStringLiteral("Next"));
    nextBtn_->setToolTip(QStringLiteral("Next Match (F3)"));

    closeBtn_ = new QToolButton(this);
    closeBtn_->setText(QStringLiteral("X"));
    closeBtn_->setToolTip(QStringLiteral("Close (Esc)"));

    findRow->addWidget(toggleReplaceBtn_);
    findRow->addWidget(findInput_, 1);
    findRow->addWidget(caseBtn_);
    findRow->addWidget(regexBtn_);
    findRow->addWidget(statusLabel_);
    findRow->addWidget(prevBtn_);
    findRow->addWidget(nextBtn_);
    findRow->addWidget(closeBtn_);

    replaceRow_ = new QWidget(this);
    auto* replaceLayout = new QHBoxLayout(replaceRow_);
    replaceLayout->setContentsMargins(26, 0, 0, 0);
    replaceLayout->setSpacing(4);

    replaceInput_ = new QLineEdit(replaceRow_);
    replaceInput_->setPlaceholderText(QStringLiteral("Replace with..."));
    replaceInput_->setClearButtonEnabled(true);
    replaceInput_->installEventFilter(this);

    replaceBtn_ = new QPushButton(QStringLiteral("Replace"), replaceRow_);
    replaceAllBtn_ = new QPushButton(QStringLiteral("Replace All"), replaceRow_);

    replaceLayout->addWidget(replaceInput_, 1);
    replaceLayout->addWidget(replaceBtn_);
    replaceLayout->addWidget(replaceAllBtn_);

    root->addLayout(findRow);
    root->addWidget(replaceRow_);

    setReplaceVisible(false);
    hide();

    connect(toggleReplaceBtn_, &QToolButton::toggled, this, &FindBar::setReplaceVisible);
    connect(findInput_, &QLineEdit::textChanged, this, &FindBar::searchParametersChanged);
    connect(caseBtn_, &QToolButton::toggled, this, &FindBar::searchParametersChanged);
    connect(regexBtn_, &QToolButton::toggled, this, &FindBar::searchParametersChanged);

    connect(nextBtn_, &QToolButton::clicked, this, &FindBar::findNextRequested);
    connect(prevBtn_, &QToolButton::clicked, this, &FindBar::findPrevRequested);
    connect(replaceBtn_, &QPushButton::clicked, this, &FindBar::replaceOneRequested);
    connect(replaceAllBtn_, &QPushButton::clicked, this, &FindBar::replaceAllRequested);
    connect(closeBtn_, &QToolButton::clicked, this, &FindBar::closeBar);
}

void FindBar::openFind(const QString& initialQuery) {
    show();
    setReplaceVisible(false);
    if (!initialQuery.isEmpty() && !initialQuery.contains(QLatin1Char('\n'))) {
        findInput_->setText(initialQuery);
    }
    findInput_->setFocus();
    findInput_->selectAll();
}

void FindBar::openReplace(const QString& initialQuery) {
    show();
    setReplaceVisible(true);
    if (!initialQuery.isEmpty() && !initialQuery.contains(QLatin1Char('\n'))) {
        findInput_->setText(initialQuery);
    }
    findInput_->setFocus();
    findInput_->selectAll();
}

void FindBar::closeBar() {
    hide();
    emit closed();
}

void FindBar::setReplaceVisible(bool visible) {
    replaceRow_->setVisible(visible);
    toggleReplaceBtn_->setChecked(visible);
    toggleReplaceBtn_->setText(visible ? QStringLiteral("v") : QStringLiteral(">"));
}

QString FindBar::queryText() const {
    return findInput_->text();
}

QString FindBar::replaceText() const {
    return replaceInput_->text();
}

bool FindBar::isCaseSensitive() const {
    return caseBtn_->isChecked();
}

bool FindBar::isRegexEnabled() const {
    return regexBtn_->isChecked();
}

void FindBar::setStatus(const QString& text, bool isError) {
    statusLabel_->setText(text);
    if (isError) {
        statusLabel_->setStyleSheet(QStringLiteral("color: #E06C75; font-weight: bold;"));
    } else {
        statusLabel_->setStyleSheet(QString());
    }
}

void FindBar::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        closeBar();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool FindBar::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            closeBar();
            return true;
        }
        if (watched == findInput_ &&
            (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)) {
            if (keyEvent->modifiers().testFlag(Qt::ShiftModifier)) {
                emit findPrevRequested();
            } else {
                emit findNextRequested();
            }
            return true;
        }
        if (watched == replaceInput_ &&
            (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)) {
            emit replaceOneRequested();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

}  // namespace librepad::ui
