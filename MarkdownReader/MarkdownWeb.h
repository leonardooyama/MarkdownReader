#ifndef MARKDOWNWEB_H
#define MARKDOWNWEB_H

// Infraestrutura do visualizador baseado em Qt WebEngine.
//
// O documento não é entregue via QWebEnginePage::setHtml() (limite de 2 MB e
// resolução de caminhos relativos frágil). Em vez disso, registramos o esquema
// de URL próprio "mdreader":
//
//   mdreader://local/C:/pasta/arquivo.md   -> o documento renderizado (memória)
//   mdreader://local/C:/pasta/imagem.png   -> arquivos do disco (imagens etc.)
//   mdreader://app/...                     -> recursos internos do aplicativo
//
// Como o documento "mora" na mesma pasta do .md, imagens e links relativos se
// resolvem naturalmente, e âncoras (#secao) funcionam sem recarregar.

#include <QByteArray>
#include <QUrl>
#include <QWebEnginePage>
#include <QWebEngineUrlSchemeHandler>

class QWebEngineProfile;

namespace MarkdownWeb {

// Deve ser chamada em main(), ANTES de criar o QApplication.
void registerUrlScheme();

// URL interna da página exibida quando nenhum arquivo está aberto.
QUrl emptyPageUrl();

// Caminho local <-> URL mdreader://local/...
QUrl urlForLocalFile(const QString &absolutePath);
bool isLocalFileUrl(const QUrl &url);
QString localPathForUrl(const QUrl &url);

} // namespace MarkdownWeb

// Responde às requisições do esquema "mdreader".
class MarkdownSchemeHandler : public QWebEngineUrlSchemeHandler
{
    Q_OBJECT

public:
    explicit MarkdownSchemeHandler(QObject *parent = nullptr);

    // Define o HTML (já estilizado) servido no endereço do documento atual.
    void setDocument(const QUrl &url, const QByteArray &html);

    void requestStarted(QWebEngineUrlRequestJob *job) override;

private:
    QUrl m_documentUrl;
    QByteArray m_documentHtml;
};

// Página que só navega para o documento atual. Qualquer outro link clicado é
// repassado à janela (sinal linkActivated) para decidir o que fazer.
class MarkdownWebPage : public QWebEnginePage
{
    Q_OBJECT

public:
    explicit MarkdownWebPage(QWebEngineProfile *profile, QObject *parent = nullptr);

    void setDocumentUrl(const QUrl &url) { m_documentUrl = url; }

signals:
    void linkActivated(const QUrl &url);

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type,
                                 bool isMainFrame) override;

private:
    QUrl m_documentUrl;
};

#endif // MARKDOWNWEB_H
