#ifndef MAINWINDOWMARKDOWNREADER_H
#define MAINWINDOWMARKDOWNREADER_H

#include <QMainWindow>
#include <QList>
#include <QByteArray>
#include <QString>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindowMarkdownReader;
}
class QAction;
class QActionGroup;
class QPoint;
class QUrl;
class QWebEngineProfile;
class QWebEngineView;
QT_END_NAMESPACE

class FindBar;
class MarkdownSchemeHandler;
class MarkdownWebPage;

class MainWindowMarkdownReader : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindowMarkdownReader(const QString &initialFile = QString(),
                                      QWidget *parent = nullptr);
    ~MainWindowMarkdownReader();

private:
    Ui::MainWindowMarkdownReader *ui;

    // Visualizador (Chromium). O perfil é próprio e sem gravação em disco
    // (off-the-record); o handler serve o esquema mdreader://.
    QWebEngineProfile *m_profile = nullptr;
    MarkdownSchemeHandler *m_schemeHandler = nullptr;
    MarkdownWebPage *m_page = nullptr;
    QWebEngineView *m_view = nullptr;
    FindBar *m_findBar = nullptr; // Ctrl+F, abaixo do documento

    QString m_currentFilePath;

    // HTML gerado pela md4c (sem estilo), guardado para reaplicar o tema sem
    // reconverter o Markdown.
    QByteArray m_htmlBody;
    QString m_themeKey; // "light" | "dark" | "aged"
    QActionGroup *m_themeGroup = nullptr;

    static const int kMaxRecentFiles = 8;
    QList<QAction *> m_recentFileActions;

    // Núcleo: leitura, conversão (em memória) e exibição.
    void setupViewer();
    bool openFile(const QString &path);
    bool renderMarkdown(const QByteArray &markdown);
    void displayDocument();
    QString buildStyledHtml(const QString &body) const;
    void applyTheme(const QString &key);
    void updateWindowTitle();

    // Arquivos recentes (persistidos via QSettings).
    void addToRecentFiles(const QString &path);
    void updateRecentFilesMenu();

    // Zoom (fator do WebEngine: escala texto, imagens e tabelas juntos).
    void setZoom(double factor);

    // Handlers dos menus e do visualizador.
    void HandleOpenFileMenuClicked();
    void HandleExitClicked();
    void HandleReloadClicked();
    void HandleExportPdfClicked();
    void HandlePdfFinished(const QString &filePath, bool success);
    void HandleZoomIn();
    void HandleZoomOut();
    void HandleZoomReset();
    void HandleOpenRecent();
    void HandleLinkActivated(const QUrl &url);
    void HandleLinkHovered(const QString &url);
    void HandleContextMenu(const QPoint &pos);
};
#endif // MAINWINDOWMARKDOWNREADER_H
