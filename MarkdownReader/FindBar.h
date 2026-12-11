#ifndef FINDBAR_H
#define FINDBAR_H

// Barra de busca (Ctrl+F) exibida abaixo do documento.
//
// Usa a busca nativa do Chromium (QWebEnginePage::findText): realça todas as
// ocorrências, rola até a atual e dá a volta ao chegar no fim/início.
//   Enter = próxima · Shift+Enter = anterior · Esc = fecha

#include <QWidget>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QLabel;
class QLineEdit;
class QToolButton;
class QWebEngineFindTextResult;
class QWebEnginePage;
QT_END_NAMESPACE

class FindBar : public QWidget
{
    Q_OBJECT

public:
    explicit FindBar(QWebEnginePage *page, QWidget *parent = nullptr);

    // Mostra a barra e seleciona o texto da busca (pronto para digitar).
    void activate();
    void findNext();
    void findPrevious();
    // Repete a busca atual (ex.: depois de recarregar o documento).
    void refresh();

signals:
    // Emitido ao fechar, para a janela devolver o foco ao documento.
    void closed();

private:
    QWebEnginePage *m_page;
    QLineEdit *m_edit;
    QToolButton *m_prevButton;
    QToolButton *m_nextButton;
    QCheckBox *m_caseCheck;
    QLabel *m_status;

    void find(bool backward);
    void showResult(const QWebEngineFindTextResult &result);
    void setNotFound(bool notFound);
    void closeBar();
};

#endif // FINDBAR_H
