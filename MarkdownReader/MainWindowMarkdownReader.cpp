#include "MainWindowMarkdownReader.h"
#include "ui_MainWindowMarkdownReader.h"
#include "MarkdownWeb.h"
#include "FindBar.h"

#include <QAction>
#include <QActionGroup>
#include <QByteArray>
#include <QColor>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QMenu>
#include <QRegularExpression>
#include <QMarginsF>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QSettings>
#include <QStatusBar>
#include <QString>
#include <QUrl>
#include <QWebEngineContextMenuRequest>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>

#include <algorithm>
#include <cmath>
#include <iterator>

#include "md4c-html.h"

namespace {

// Degraus de zoom (iguais aos dos navegadores).
const double kZoomSteps[] = { 0.25, 0.33, 0.5, 0.67, 0.75, 0.8, 0.9, 1.0,
                              1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0, 5.0 };

bool isMarkdownFile(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("md") || suffix == QLatin1String("markdown");
}

// Âncora no estilo do GitHub a partir do HTML interno de um título:
// "Seção 2: Uso" -> "seção-2-uso".
QString headingSlug(QString innerHtml)
{
    static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
    innerHtml.remove(tags);
    innerHtml.replace(QLatin1String("&lt;"), QLatin1String("<"));
    innerHtml.replace(QLatin1String("&gt;"), QLatin1String(">"));
    innerHtml.replace(QLatin1String("&quot;"), QLatin1String("\""));
    innerHtml.replace(QLatin1String("&amp;"), QLatin1String("&"));

    QString slug;
    for (const QChar c : innerHtml.toLower()) {
        if (c.isLetterOrNumber() || c == QLatin1Char('-') || c == QLatin1Char('_')) {
            slug += c;
        } else if (c == QLatin1Char(' ')) {
            slug += QLatin1Char('-');
        }
    }
    return slug;
}

// A md4c não gera "id" nos títulos; sem isso, links internos (#secao) e
// sumários de README não funcionam. Ids repetidos recebem -1, -2...
QString addHeadingIds(const QString &html)
{
    static const QRegularExpression heading(
        QStringLiteral("<h([1-6])>(.*?)</h\\1>"),
        QRegularExpression::DotMatchesEverythingOption);

    QString out;
    out.reserve(html.size() + html.size() / 20);
    QHash<QString, int> used;
    qsizetype last = 0;
    auto it = heading.globalMatch(html);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        QString id = headingSlug(m.captured(2));
        const int count = used.value(id, 0);
        used.insert(id, count + 1);
        if (count > 0) {
            id += QLatin1Char('-') + QString::number(count);
        }
        out += QStringView(html).mid(last, m.capturedStart() - last);
        out += QStringLiteral("<h%1 id=\"%2\">%3</h%1>")
                   .arg(m.captured(1), id.toHtmlEscaped(), m.captured(2));
        last = m.capturedEnd();
    }
    out += QStringView(html).mid(last);
    return out;
}

// Callback do md4c: acumula os pedaços de HTML gerados em um QByteArray,
// mantendo tudo em memória (sem passar por arquivo em disco).
void appendHtmlChunk(const MD_CHAR *chunk, MD_SIZE size, void *userdata)
{
    QByteArray *out = static_cast<QByteArray *>(userdata);
    out->append(chunk, static_cast<int>(size));
}

// Paleta de cores de um tema de leitura.
struct Theme {
    QString background;
    QString text;
    QString link;
    QString codeBg;
    QString preBg;
    QString quoteText;
    QString quoteBorder;
    QString tableBorder;
    QString thBg;
};

Theme themeFor(const QString &key)
{
    if (key == QLatin1String("dark")) {
        // Escuro (inspirado no GitHub dark).
        return { "#0d1117", "#c9d1d9", "#58a6ff", "#161b22", "#161b22",
                 "#8b949e", "#30363d", "#30363d", "#161b22" };
    }
    if (key == QLatin1String("aged")) {
        // Envelhecido (papel pergaminho / sépia).
        return { "#f4ecd8", "#5b4636", "#8b5e34", "#e8dcc0", "#e8dcc0",
                 "#7a6a53", "#cbb994", "#cbb994", "#e8dcc0" };
    }
    // Claro (padrão, inspirado no GitHub light).
    return { "#ffffff", "#24292e", "#0366d6", "#f0f0f0", "#f6f8fa",
             "#6a737d", "#dfe2e5", "#dfe2e5", "#f6f8fa" };
}

// Documento HTML que envolve o corpo gerado pela md4c. As cores são
// injetadas via tokens @TOKEN@ (evita conflito com as chaves { } do CSS);
// @BODY@ recebe o HTML do Markdown. Renderizado pelo Chromium (Qt WebEngine),
// então vale CSS moderno de verdade.
const char *kHtmlTemplate = R"HTML(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src mdreader://app; style-src 'unsafe-inline' mdreader://app; font-src mdreader://app; img-src mdreader: https: http: data:; media-src mdreader: https: http:">
@MATHHEAD@<style>
:root { color-scheme: @COLORSCHEME@; }
html { background-color: @BG@; }
body {
    font-family: "Segoe UI", Arial, sans-serif;
    font-size: 11pt;
    line-height: 1.6;
    color: @TEXT@;
    background-color: @BG@;
    margin: 16px 24px 48px 24px;
    overflow-wrap: break-word;
}
h1, h2, h3, h4, h5, h6 { font-weight: 600; line-height: 1.25; margin: 1.2em 0 0.5em 0; }
h1 { font-size: 20pt; }
h2 { font-size: 16pt; }
h3 { font-size: 13pt; }
h4, h5, h6 { font-size: 11pt; }
a { color: @LINK@; }
p, ul, ol, dl, table, pre, blockquote { margin-top: 0; margin-bottom: 0.9em; }
code {
    font-family: "Consolas", "Courier New", monospace;
    font-size: 0.92em;
    background-color: @CODEBG@;
    padding: 0.1em 0.35em;
    border-radius: 4px;
}
pre {
    font-family: "Consolas", "Courier New", monospace;
    background-color: @PREBG@;
    padding: 12px 14px;
    border-radius: 6px;
    line-height: 1.45;
    overflow-x: auto;
}
/* Bloco de código: um único fundo contínuo (sem caixas por linha). */
pre code { background: transparent; padding: 0; border-radius: 0; font-size: 0.92em; }
blockquote {
    color: @QUOTETEXT@;
    border-left: 3px solid @QUOTEBORDER@;
    padding: 0 0 0 12px;
    margin-left: 0;
}
table { border-collapse: collapse; display: block; max-width: 100%; overflow-x: auto; }
th, td { border: 1px solid @TABLEBORDER@; padding: 5px 10px; }
th { background-color: @THBG@; }
img { max-width: 100%; }
hr { border: 0; border-top: 1px solid @TABLEBORDER@; margin: 1.5em 0; }
li.task-list-item { list-style-type: none; }
input.task-list-item-checkbox { margin: 0 0.4em 0 -1.4em; vertical-align: middle; }
/* Fórmulas (KaTeX). As de bloco rolam na horizontal se não couberem. */
.katex { font-size: 1.1em; }
.math-display { overflow-x: auto; overflow-y: hidden; margin: 0.8em 0; }
.math-display .katex-display { margin: 0; }
x-equation { font-family: "Consolas", "Courier New", monospace; }

/* Exportação para PDF: sempre nas cores do tema claro (tokens @P_*@), com as
   margens da página definidas no C++ e sem cortar conteúdo largo. */
@media print {
    :root { color-scheme: light; }
    * { -webkit-print-color-adjust: exact; print-color-adjust: exact; }
    html, body { background-color: @P_BG@ !important; color: @P_TEXT@ !important; }
    body { margin: 0; }
    a { color: @P_LINK@; }
    code { background-color: @P_CODEBG@; }
    pre { background-color: @P_PREBG@; white-space: pre-wrap; overflow: visible; }
    blockquote { color: @P_QUOTETEXT@; border-left-color: @P_QUOTEBORDER@; }
    table { display: table; overflow: visible; }
    th, td { border-color: @P_TABLEBORDER@; }
    th { background-color: @P_THBG@; }
    hr { border-top-color: @P_TABLEBORDER@; }
    .math-display { overflow: visible; }
    h1, h2, h3, h4, h5, h6 { break-after: avoid; }
    pre, blockquote, tr, img, .math-display { break-inside: avoid; }
}
</style>
</head>
<body>
@BODY@
</body>
</html>)HTML";

} // namespace

MainWindowMarkdownReader::MainWindowMarkdownReader(const QString &initialFile,
                                                   QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindowMarkdownReader)
{
    ui->setupUi(this);
    setupViewer();

    connect(ui->actionAbrir, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleOpenFileMenuClicked);
    connect(ui->actionRecarregar, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleReloadClicked);
    connect(ui->actionExportarPdf, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleExportPdfClicked);
    connect(m_page, &QWebEnginePage::pdfPrintingFinished,
            this, &MainWindowMarkdownReader::HandlePdfFinished);
    connect(ui->actionSair, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleExitClicked);
    connect(ui->actionZoomMais, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleZoomIn);
    connect(ui->actionZoomMenos, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleZoomOut);
    connect(ui->actionZoomReset, &QAction::triggered,
            this, &MainWindowMarkdownReader::HandleZoomReset);

    // Temas de leitura mutuamente exclusivos.
    m_themeGroup = new QActionGroup(this);
    m_themeGroup->setExclusive(true);
    m_themeGroup->addAction(ui->actionTemaClaro);
    m_themeGroup->addAction(ui->actionTemaEscuro);
    m_themeGroup->addAction(ui->actionTemaEnvelhecido);
    connect(ui->actionTemaClaro, &QAction::triggered,
            this, [this] { applyTheme(QStringLiteral("light")); });
    connect(ui->actionTemaEscuro, &QAction::triggered,
            this, [this] { applyTheme(QStringLiteral("dark")); });
    connect(ui->actionTemaEnvelhecido, &QAction::triggered,
            this, [this] { applyTheme(QStringLiteral("aged")); });

    // Cria (uma única vez) as ações do submenu "Abrir recentes"; são
    // preenchidas/ocultadas dinamicamente por updateRecentFilesMenu().
    for (int i = 0; i < kMaxRecentFiles; ++i) {
        QAction *action = new QAction(this);
        action->setVisible(false);
        connect(action, &QAction::triggered,
                this, &MainWindowMarkdownReader::HandleOpenRecent);
        ui->menuRecentes->addAction(action);
        m_recentFileActions.append(action);
    }
    updateRecentFilesMenu();
    updateWindowTitle();

    // Carrega o tema salvo (padrão: claro) e marca a ação correspondente.
    m_themeKey = QSettings().value(QStringLiteral("theme"),
                                   QStringLiteral("light")).toString();
    if (m_themeKey == QLatin1String("dark")) {
        ui->actionTemaEscuro->setChecked(true);
    } else if (m_themeKey == QLatin1String("aged")) {
        ui->actionTemaEnvelhecido->setChecked(true);
    } else {
        ui->actionTemaClaro->setChecked(true);
    }
    displayDocument(); // aplica o tema mesmo com a janela ainda vazia

    if (!initialFile.isEmpty()) {
        openFile(initialFile);
    }
}

MainWindowMarkdownReader::~MainWindowMarkdownReader()
{
    // A página (filha da view) precisa ser destruída antes do perfil.
    delete m_view;
    m_view = nullptr;
    delete ui;
}

void MainWindowMarkdownReader::setupViewer()
{
    // Perfil próprio sem nome = off-the-record: nada de cache/cookies em disco.
    m_profile = new QWebEngineProfile(this);
    m_schemeHandler = new MarkdownSchemeHandler(m_profile);
    m_profile->installUrlSchemeHandler("mdreader", m_schemeHandler);

    m_view = new QWebEngineView(ui->centralwidget);
    m_page = new MarkdownWebPage(m_profile, m_view);
    m_view->setPage(m_page);
    ui->centralLayout->addWidget(m_view, 1);

    // Barra de busca (oculta até Ctrl+F).
    m_findBar = new FindBar(m_page, ui->centralwidget);
    ui->centralLayout->addWidget(m_findBar);
    connect(ui->actionLocalizar, &QAction::triggered, m_findBar, &FindBar::activate);
    connect(ui->actionLocalizarProxima, &QAction::triggered, m_findBar, &FindBar::findNext);
    connect(ui->actionLocalizarAnterior, &QAction::triggered, m_findBar, &FindBar::findPrevious);
    connect(m_findBar, &FindBar::closed, m_view, [this] {
        m_view->setFocus(Qt::OtherFocusReason);
    });
    // Ao trocar de arquivo, recarregar ou mudar o tema, o realce se perde:
    // refaz a busca se a barra estiver aberta.
    connect(m_page, &QWebEnginePage::loadFinished, m_findBar, &FindBar::refresh);

    // JavaScript ligado só por causa do KaTeX. Quem restringe é a CSP do
    // template: apenas scripts de mdreader://app (embutidos no executável);
    // <script> escrito dentro do Markdown, inline ou externo, é bloqueado.
    QWebEngineSettings *s = m_page->settings();
    s->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    s->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
    s->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, false);
    s->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);

    // Links: a página só exibe o documento atual; o resto decidimos aqui.
    // (Fila: evita trocar de documento dentro do callback de navegação.)
    connect(m_page, &MarkdownWebPage::linkActivated,
            this, &MainWindowMarkdownReader::HandleLinkActivated,
            Qt::QueuedConnection);
    connect(m_page, &QWebEnginePage::linkHovered,
            this, &MainWindowMarkdownReader::HandleLinkHovered);

    // Menu de contexto enxuto (o padrão do Chromium traz Voltar, Salvar
    // página, Ver código-fonte etc., que não fazem sentido aqui).
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_view, &QWidget::customContextMenuRequested,
            this, &MainWindowMarkdownReader::HandleContextMenu);
}

bool MainWindowMarkdownReader::openFile(const QString &path)
{
    QFileInfo info(path);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Erro ao abrir arquivo"),
                             tr("Não foi possível abrir \"%1\":\n%2")
                                 .arg(path, file.errorString()));
        return false;
    }

    const QByteArray data = file.readAll();
    file.close();

    if (!renderMarkdown(data)) {
        return false;
    }

    m_currentFilePath = info.absoluteFilePath();
    displayDocument();

    ui->actionRecarregar->setEnabled(true);
    ui->actionExportarPdf->setEnabled(true);
    addToRecentFiles(m_currentFilePath);
    updateWindowTitle();
    return true;
}

bool MainWindowMarkdownReader::renderMarkdown(const QByteArray &markdown)
{
    QByteArray htmlBody;
    const unsigned parserFlags = MD_FLAG_TABLES | MD_FLAG_TASKLISTS
                                 | MD_FLAG_STRIKETHROUGH
                                 | MD_FLAG_PERMISSIVEAUTOLINKS
                                 | MD_FLAG_LATEXMATHSPANS; // $...$ e $$...$$

    const int rc = md_html(markdown.constData(),
                           static_cast<MD_SIZE>(markdown.size()),
                           &appendHtmlChunk, &htmlBody, parserFlags, 0);
    if (rc != 0) {
        QMessageBox::warning(this, tr("Erro de conversão"),
                             tr("Falha ao converter o Markdown para HTML."));
        return false;
    }

    // Guarda o HTML puro para permitir troca de tema sem reconverter.
    m_htmlBody = addHeadingIds(QString::fromUtf8(htmlBody)).toUtf8();
    return true;
}

QString MainWindowMarkdownReader::buildStyledHtml(const QString &body) const
{
    const Theme t = themeFor(m_themeKey);
    QString html = QString::fromUtf8(kHtmlTemplate);
    html.replace(QLatin1String("@COLORSCHEME@"),
                 m_themeKey == QLatin1String("dark") ? QStringLiteral("dark")
                                                      : QStringLiteral("light"));
    // KaTeX só é carregado quando o documento tem fórmulas.
    html.replace(QLatin1String("@MATHHEAD@"),
                 body.contains(QLatin1String("<x-equation"))
                     ? QStringLiteral(
                           "<link rel=\"stylesheet\" href=\"mdreader://app/katex/katex.min.css\">\n"
                           "<script defer src=\"mdreader://app/katex/katex.min.js\"></script>\n"
                           "<script defer src=\"mdreader://app/render-math.js\"></script>\n")
                     : QString());
    // Tokens @X@ = tema escolhido (tela); @P_X@ = tema claro (impressão/PDF).
    const auto applyTheme = [&html](const QString &prefix, const Theme &theme) {
        const auto token = [&prefix](const char *name) {
            return QLatin1Char('@') + prefix + QLatin1String(name) + QLatin1Char('@');
        };
        html.replace(token("BG"), theme.background);
        html.replace(token("TEXT"), theme.text);
        html.replace(token("LINK"), theme.link);
        html.replace(token("CODEBG"), theme.codeBg);
        html.replace(token("PREBG"), theme.preBg);
        html.replace(token("QUOTETEXT"), theme.quoteText);
        html.replace(token("QUOTEBORDER"), theme.quoteBorder);
        html.replace(token("TABLEBORDER"), theme.tableBorder);
        html.replace(token("THBG"), theme.thBg);
    };
    applyTheme(QStringLiteral("P_"), themeFor(QStringLiteral("light")));
    applyTheme(QString(), t);
    html.replace(QLatin1String("@BODY@"), body);
    return html;
}

void MainWindowMarkdownReader::displayDocument()
{
    const Theme t = themeFor(m_themeKey);

    // Cor de fundo da página antes de o HTML carregar (evita "piscar" branco
    // no tema escuro).
    m_page->setBackgroundColor(QColor(t.background));

    // O documento é servido em mdreader://local/<caminho do .md>, ou seja, na
    // mesma pasta do arquivo: imagens e links relativos resolvem sozinhos.
    const QUrl url = m_currentFilePath.isEmpty()
                         ? MarkdownWeb::emptyPageUrl()
                         : MarkdownWeb::urlForLocalFile(m_currentFilePath);
    m_schemeHandler->setDocument(url, buildStyledHtml(QString::fromUtf8(m_htmlBody)).toUtf8());
    m_page->setDocumentUrl(url);
    m_view->load(url);
}

void MainWindowMarkdownReader::applyTheme(const QString &key)
{
    m_themeKey = key;
    QSettings().setValue(QStringLiteral("theme"), key);
    displayDocument();
}

void MainWindowMarkdownReader::updateWindowTitle()
{
    if (m_currentFilePath.isEmpty()) {
        setWindowTitle(tr("Markdown Reader"));
    } else {
        setWindowTitle(tr("%1 — Markdown Reader")
                           .arg(QFileInfo(m_currentFilePath).fileName()));
    }
}

void MainWindowMarkdownReader::addToRecentFiles(const QString &path)
{
    QSettings settings;
    QStringList files = settings.value(QStringLiteral("recentFiles")).toStringList();
    files.removeAll(path);
    files.prepend(path);
    while (files.size() > kMaxRecentFiles) {
        files.removeLast();
    }
    settings.setValue(QStringLiteral("recentFiles"), files);
    updateRecentFilesMenu();
}

void MainWindowMarkdownReader::updateRecentFilesMenu()
{
    QSettings settings;
    const QStringList files = settings.value(QStringLiteral("recentFiles")).toStringList();

    for (int i = 0; i < m_recentFileActions.size(); ++i) {
        QAction *action = m_recentFileActions.at(i);
        if (i < files.size()) {
            const QString filePath = files.at(i);
            action->setText(tr("&%1  %2")
                                .arg(i + 1)
                                .arg(QFileInfo(filePath).fileName()));
            action->setData(filePath);
            action->setToolTip(filePath);
            action->setVisible(true);
        } else {
            action->setVisible(false);
        }
    }
    ui->menuRecentes->setEnabled(!files.isEmpty());
}

void MainWindowMarkdownReader::HandleOpenFileMenuClicked()
{
    const QString fileName =
        QFileDialog::getOpenFileName(this,
                                     tr("Abrir arquivo Markdown"),
                                     QString(),
                                     tr("Arquivos Markdown (*.md *.markdown);;Todos os arquivos (*)"));
    if (fileName.isEmpty()) {
        return;
    }
    openFile(fileName);
}

void MainWindowMarkdownReader::HandleReloadClicked()
{
    if (!m_currentFilePath.isEmpty()) {
        openFile(m_currentFilePath);
    }
}

void MainWindowMarkdownReader::HandleExportPdfClicked()
{
    if (m_currentFilePath.isEmpty()) {
        return;
    }

    // Sugestão: mesmo nome e pasta do .md, com extensão .pdf.
    const QFileInfo source(m_currentFilePath);
    const QString suggested = source.absolutePath() + QLatin1Char('/')
                              + source.completeBaseName() + QStringLiteral(".pdf");
    QString path = QFileDialog::getSaveFileName(this, tr("Exportar para PDF"), suggested,
                                                tr("Documento PDF (*.pdf)"));
    if (path.isEmpty()) {
        return;
    }
    if (!path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".pdf");
    }

    // A impressão usa o CSS @media print do template (sempre tema claro,
    // sem cortar blocos de código), não o tema/zoom da tela.
    ui->actionExportarPdf->setEnabled(false); // uma exportação por vez
    statusBar()->showMessage(tr("Exportando PDF..."));
    // O Chromium pinta as margens da folha com a cor de fundo da página; na
    // tela ela segue o tema (ex.: sépia). Branco durante a exportação.
    m_page->setBackgroundColor(QColor(themeFor(QStringLiteral("light")).background));
    const QPageLayout layout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                             QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
    m_page->printToPdf(path, layout);
}

void MainWindowMarkdownReader::HandlePdfFinished(const QString &filePath, bool success)
{
    ui->actionExportarPdf->setEnabled(!m_currentFilePath.isEmpty());
    m_page->setBackgroundColor(QColor(themeFor(m_themeKey).background));
    if (success) {
        statusBar()->showMessage(tr("PDF salvo em %1").arg(QDir::toNativeSeparators(filePath)),
                                 8000);
    } else {
        statusBar()->clearMessage();
        QMessageBox::warning(this, tr("Erro ao exportar"),
                             tr("Não foi possível salvar o PDF em \"%1\".\n"
                                "Verifique se o arquivo não está aberto em outro programa.")
                                 .arg(QDir::toNativeSeparators(filePath)));
    }
}

void MainWindowMarkdownReader::setZoom(double factor)
{
    factor = std::clamp(factor, kZoomSteps[0], kZoomSteps[std::size(kZoomSteps) - 1]);
    m_view->setZoomFactor(factor);
    statusBar()->showMessage(tr("Zoom: %1%").arg(std::lround(factor * 100.0)), 2000);
}

void MainWindowMarkdownReader::HandleZoomIn()
{
    // Próximo degrau acima do zoom atual (que pode ter vindo do Ctrl+roda).
    const double current = m_view->zoomFactor();
    for (double step : kZoomSteps) {
        if (step > current + 0.001) {
            setZoom(step);
            return;
        }
    }
}

void MainWindowMarkdownReader::HandleZoomOut()
{
    const double current = m_view->zoomFactor();
    for (auto it = std::rbegin(kZoomSteps); it != std::rend(kZoomSteps); ++it) {
        if (*it < current - 0.001) {
            setZoom(*it);
            return;
        }
    }
}

void MainWindowMarkdownReader::HandleZoomReset()
{
    setZoom(1.0);
}

void MainWindowMarkdownReader::HandleLinkActivated(const QUrl &url)
{
    // Link para arquivo local (relativo ao .md, ou file:// explícito).
    QString localPath = MarkdownWeb::localPathForUrl(url);
    if (localPath.isEmpty() && url.isLocalFile()) {
        localPath = url.toLocalFile();
    }

    if (!localPath.isEmpty()) {
        const QFileInfo info(localPath);
        if (!info.exists()) {
            QMessageBox::warning(this, tr("Link quebrado"),
                                 tr("O arquivo \"%1\" não existe.")
                                     .arg(QDir::toNativeSeparators(localPath)));
            return;
        }
        if (info.isFile() && isMarkdownFile(localPath)) {
            openFile(info.absoluteFilePath());
            return;
        }
        // Outro tipo de arquivo/pasta: pode ser um executável, então confirma.
        const auto answer = QMessageBox::question(
            this, tr("Abrir arquivo"),
            tr("Abrir \"%1\" com o aplicativo padrão do sistema?")
                .arg(QDir::toNativeSeparators(info.absoluteFilePath())));
        if (answer == QMessageBox::Yes) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(info.absoluteFilePath()));
        }
        return;
    }

    // Endereços da web e e-mail vão para o aplicativo padrão; outros esquemas
    // (ms-settings:, javascript: etc.) são ignorados.
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")
        || scheme == QLatin1String("mailto")) {
        QDesktopServices::openUrl(url);
    }
}

void MainWindowMarkdownReader::HandleLinkHovered(const QString &url)
{
    if (url.isEmpty()) {
        statusBar()->clearMessage();
        return;
    }
    const QUrl link(url);
    const QString localPath = MarkdownWeb::localPathForUrl(link);
    if (localPath.isEmpty()) {
        statusBar()->showMessage(url);
        return;
    }
    QString text = QDir::toNativeSeparators(localPath);
    if (link.hasFragment()) {
        text += QLatin1Char('#') + link.fragment();
    }
    statusBar()->showMessage(text);
}

void MainWindowMarkdownReader::HandleContextMenu(const QPoint &pos)
{
    const QWebEngineContextMenuRequest *request = m_view->lastContextMenuRequest();

    QMenu menu(this);
    QAction *copy = menu.addAction(tr("&Copiar"), this, [this] {
        m_page->triggerAction(QWebEnginePage::Copy);
    });
    copy->setEnabled(request && !request->selectedText().isEmpty());

    if (request) {
        const QUrl link = request->linkUrl();
        const QString scheme = link.scheme().toLower();
        if (scheme == QLatin1String("http") || scheme == QLatin1String("https")
            || scheme == QLatin1String("mailto")) {
            menu.addAction(tr("Copiar endereço do &link"), this, [this] {
                m_page->triggerAction(QWebEnginePage::CopyLinkToClipboard);
            });
        }
    }

    menu.addSeparator();
    menu.addAction(tr("Selecionar &tudo"), this, [this] {
        m_page->triggerAction(QWebEnginePage::SelectAll);
    });
    menu.exec(m_view->mapToGlobal(pos));
}

void MainWindowMarkdownReader::HandleOpenRecent()
{
    QAction *action = qobject_cast<QAction *>(sender());
    if (action) {
        openFile(action->data().toString());
    }
}

void MainWindowMarkdownReader::HandleExitClicked()
{
    this->close();
}
