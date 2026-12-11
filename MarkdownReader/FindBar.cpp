#include "FindBar.h"

#include <QCheckBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QShortcut>
#include <QStyle>
#include <QToolButton>
#include <QWebEngineFindTextResult>
#include <QWebEnginePage>

FindBar::FindBar(QWebEnginePage *page, QWidget *parent)
    : QWidget(parent)
    , m_page(page)
{
    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText(tr("Localizar no documento"));
    m_edit->setClearButtonEnabled(true);
    m_edit->setMinimumWidth(240);

    m_prevButton = new QToolButton(this);
    m_prevButton->setIcon(style()->standardIcon(QStyle::SP_ArrowUp));
    m_prevButton->setToolTip(tr("Ocorrência anterior (Shift+Enter)"));
    m_prevButton->setAutoRaise(true);

    m_nextButton = new QToolButton(this);
    m_nextButton->setIcon(style()->standardIcon(QStyle::SP_ArrowDown));
    m_nextButton->setToolTip(tr("Próxima ocorrência (Enter)"));
    m_nextButton->setAutoRaise(true);

    m_caseCheck = new QCheckBox(tr("Diferenciar &maiúsculas"), this);

    m_status = new QLabel(this);
    m_status->setMinimumWidth(110);

    QToolButton *closeButton = new QToolButton(this);
    closeButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    closeButton->setToolTip(tr("Fechar (Esc)"));
    closeButton->setAutoRaise(true);

    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(4);
    layout->addWidget(m_edit);
    layout->addWidget(m_prevButton);
    layout->addWidget(m_nextButton);
    layout->addSpacing(8);
    layout->addWidget(m_caseCheck);
    layout->addSpacing(8);
    layout->addWidget(m_status);
    layout->addStretch();
    layout->addWidget(closeButton);

    // Busca incremental enquanto digita.
    connect(m_edit, &QLineEdit::textChanged, this, [this] { find(false); });
    // Enter = próxima; Shift+Enter = anterior.
    connect(m_edit, &QLineEdit::returnPressed, this, [this] {
        find(QGuiApplication::keyboardModifiers().testFlag(Qt::ShiftModifier));
    });
    connect(m_prevButton, &QToolButton::clicked, this, &FindBar::findPrevious);
    connect(m_nextButton, &QToolButton::clicked, this, &FindBar::findNext);
    connect(m_caseCheck, &QCheckBox::toggled, this, [this] { find(false); });
    connect(closeButton, &QToolButton::clicked, this, &FindBar::closeBar);

    QShortcut *esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    esc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(esc, &QShortcut::activated, this, &FindBar::closeBar);

    connect(m_page, &QWebEnginePage::findTextFinished, this, &FindBar::showResult);

    // Altura só a necessária; o espaço que sobra fica com o documento.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    hide();
}

void FindBar::activate()
{
    show();
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
    if (!m_edit->text().isEmpty()) {
        find(false); // volta a realçar as ocorrências
    }
}

void FindBar::findNext()
{
    if (isHidden() || m_edit->text().isEmpty()) {
        activate();
        return;
    }
    find(false);
}

void FindBar::findPrevious()
{
    if (isHidden() || m_edit->text().isEmpty()) {
        activate();
        return;
    }
    find(true);
}

void FindBar::refresh()
{
    if (isVisible() && !m_edit->text().isEmpty()) {
        find(false);
    }
}

void FindBar::find(bool backward)
{
    const QString text = m_edit->text();
    const bool hasText = !text.isEmpty();
    m_prevButton->setEnabled(hasText);
    m_nextButton->setEnabled(hasText);

    if (!hasText) {
        m_page->findText(QString()); // limpa o realce
        m_status->clear();
        setNotFound(false);
        return;
    }

    QWebEnginePage::FindFlags flags;
    if (backward) {
        flags |= QWebEnginePage::FindBackward;
    }
    if (m_caseCheck->isChecked()) {
        flags |= QWebEnginePage::FindCaseSensitively;
    }
    m_page->findText(text, flags);
}

void FindBar::showResult(const QWebEngineFindTextResult &result)
{
    if (m_edit->text().isEmpty()) {
        return;
    }
    const int total = result.numberOfMatches();
    if (total == 0) {
        m_status->setText(tr("Nenhum resultado"));
        setNotFound(true);
    } else {
        m_status->setText(tr("%1 de %2").arg(result.activeMatch()).arg(total));
        setNotFound(false);
    }
}

void FindBar::setNotFound(bool notFound)
{
    m_edit->setStyleSheet(notFound
                              ? QStringLiteral("QLineEdit { background-color: #ffd7d7; color: #000000; }")
                              : QString());
}

void FindBar::closeBar()
{
    m_page->findText(QString()); // remove o realce do documento
    m_status->clear();
    setNotFound(false);
    // A janela devolve o foco ao documento ANTES de esconder a barra. Se o
    // widget com foco for escondido, o Qt passa o foco adiante como um "Tab",
    // e o Chromium reage focando o primeiro link da página.
    emit closed();
    hide();
}
