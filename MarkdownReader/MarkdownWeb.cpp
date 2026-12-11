#include "MarkdownWeb.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QMultiMap>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlScheme>

namespace {

const char kScheme[] = "mdreader";
const char kHostLocal[] = "local"; // arquivos do disco
const char kHostApp[] = "app";     // recursos internos (qrc :/web/...)
// Caminhos UNC (\\servidor\pasta) viram o host "unc.servidor".
const char kUncHostPrefix[] = "unc.";

QUrl withoutFragment(const QUrl &url)
{
    return url.adjusted(QUrl::RemoveFragment | QUrl::RemoveQuery
                        | QUrl::NormalizePathSegments);
}

// O Chromium é estrito com o tipo de folhas de estilo e scripts; os demais
// vêm da base de tipos MIME do Qt (pela extensão).
QByteArray mimeTypeFor(const QFileInfo &info)
{
    const QString suffix = info.suffix().toLower();
    if (suffix == QLatin1String("css")) {
        return "text/css";
    }
    if (suffix == QLatin1String("js") || suffix == QLatin1String("mjs")) {
        return "text/javascript";
    }
    if (suffix == QLatin1String("woff2")) {
        return "font/woff2";
    }
    return QMimeDatabase().mimeTypeForFile(info, QMimeDatabase::MatchExtension)
        .name().toUtf8();
}

bool sameResource(const QUrl &a, const QUrl &b)
{
    const QUrl ua = withoutFragment(a);
    const QUrl ub = withoutFragment(b);
    if (ua.scheme() != ub.scheme() || ua.host() != ub.host()) {
        return false;
    }
    // Caminhos do Windows não diferenciam maiúsculas (ex.: "C:" vs "c:").
    return ua.path().compare(ub.path(), Qt::CaseInsensitive) == 0;
}

} // namespace

namespace MarkdownWeb {

void registerUrlScheme()
{
    QWebEngineUrlScheme scheme(kScheme);
    // "Host" torna o esquema hierárquico (padrão), o que permite resolver
    // URLs relativas (imagens, links) a partir do documento.
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    // CorsEnabled: as fontes do KaTeX (mdreader://app) são carregadas por um
    // documento de outra origem (mdreader://local) e exigem CORS.
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme
                    | QWebEngineUrlScheme::LocalAccessAllowed
                    | QWebEngineUrlScheme::CorsEnabled);
    QWebEngineUrlScheme::registerScheme(scheme);
}

QUrl emptyPageUrl()
{
    QUrl url;
    url.setScheme(QString::fromLatin1(kScheme));
    url.setHost(QString::fromLatin1(kHostApp));
    url.setPath(QStringLiteral("/empty.html"));
    return url;
}

QUrl urlForLocalFile(const QString &absolutePath)
{
    QUrl url = QUrl::fromLocalFile(absolutePath); // file:///C:/... ou file://srv/...
    const QString uncHost = url.host();
    url.setScheme(QString::fromLatin1(kScheme));
    url.setHost(uncHost.isEmpty() ? QString::fromLatin1(kHostLocal)
                                  : QString::fromLatin1(kUncHostPrefix) + uncHost);
    return url;
}

bool isLocalFileUrl(const QUrl &url)
{
    if (url.scheme() != QLatin1String(kScheme)) {
        return false;
    }
    const QString host = url.host();
    return host == QLatin1String(kHostLocal)
           || host.startsWith(QLatin1String(kUncHostPrefix));
}

QString localPathForUrl(const QUrl &url)
{
    if (!isLocalFileUrl(url)) {
        return QString();
    }
    QUrl fileUrl = withoutFragment(url);
    const QString host = url.host();
    fileUrl.setScheme(QStringLiteral("file"));
    fileUrl.setHost(host.startsWith(QLatin1String(kUncHostPrefix))
                        ? host.mid(int(sizeof(kUncHostPrefix)) - 1)
                        : QString());
    return fileUrl.toLocalFile();
}

} // namespace MarkdownWeb

// ---------------------------------------------------------------------------

MarkdownSchemeHandler::MarkdownSchemeHandler(QObject *parent)
    : QWebEngineUrlSchemeHandler(parent)
{
}

void MarkdownSchemeHandler::setDocument(const QUrl &url, const QByteArray &html)
{
    m_documentUrl = url;
    m_documentHtml = html;
}

void MarkdownSchemeHandler::requestStarted(QWebEngineUrlRequestJob *job)
{
    if (job->requestMethod() != "GET") {
        job->fail(QWebEngineUrlRequestJob::RequestDenied);
        return;
    }

    const QUrl url = job->requestUrl();

    // 1) O próprio documento (HTML gerado em memória).
    if (sameResource(url, m_documentUrl)) {
        QMultiMap<QByteArray, QByteArray> headers;
        headers.insert("Cache-Control", "no-store");
        job->setAdditionalResponseHeaders(headers);

        QBuffer *buffer = new QBuffer(job); // destruído junto com o job
        buffer->setData(m_documentHtml);
        buffer->open(QIODevice::ReadOnly);
        job->reply("text/html", buffer);
        return;
    }

    // 2) Recursos internos do aplicativo, embutidos no qrc em :/web/.
    // 3) Arquivos do disco referenciados pelo documento (imagens etc.).
    QString path;
    if (url.host() == QLatin1String(kHostApp)) {
        path = QStringLiteral(":/web") + url.path();
        // Recursos do app podem ser usados por qualquer documento aberto.
        QMultiMap<QByteArray, QByteArray> headers;
        headers.insert("Access-Control-Allow-Origin", "*");
        job->setAdditionalResponseHeaders(headers);
    } else {
        path = MarkdownWeb::localPathForUrl(url);
    }

    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile()) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    QFile *file = new QFile(path, job);
    if (!file->open(QIODevice::ReadOnly)) {
        job->fail(QWebEngineUrlRequestJob::RequestDenied);
        return;
    }
    job->reply(mimeTypeFor(info), file);
}

// ---------------------------------------------------------------------------

MarkdownWebPage::MarkdownWebPage(QWebEngineProfile *profile, QObject *parent)
    : QWebEnginePage(profile, parent)
{
}

bool MarkdownWebPage::acceptNavigationRequest(const QUrl &url, NavigationType type,
                                              bool isMainFrame)
{
    // Frames internos (iframes em HTML embutido no Markdown): só conteúdo local.
    if (!isMainFrame) {
        return url.scheme() == QLatin1String(kScheme);
    }

    // O documento atual (carga inicial, recarga ou âncora #secao).
    if (sameResource(url, m_documentUrl)) {
        return true;
    }

    // Qualquer outro destino: só reage a cliques do usuário, e quem decide é a
    // janela principal (abrir outro .md, navegador do sistema etc.).
    if (type == NavigationTypeLinkClicked) {
        emit linkActivated(url);
    }
    return false;
}
