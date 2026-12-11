#include "MainWindowMarkdownReader.h"
#include "MarkdownWeb.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[])
{
    // O esquema mdreader:// precisa ser registrado antes do QApplication.
    MarkdownWeb::registerUrlScheme();

    QApplication a(argc, argv);

    // Identidade do app — usada pelo QSettings (lista de arquivos recentes).
    QApplication::setOrganizationName(QStringLiteral("LeonardoOyama"));
    QApplication::setApplicationName(QStringLiteral("MarkdownReader"));
    QApplication::setApplicationDisplayName(QStringLiteral("Markdown Reader"));

    // Ícone do aplicativo (título da janela e barra de tarefas em runtime).
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/appicon.png")));

    // Quando o Windows abre um .md com este programa, ele passa o caminho do
    // arquivo como argumento — pré-requisito para ser o leitor padrão.
    const QStringList args = QApplication::arguments();
    const QString initialFile = args.size() > 1 ? args.at(1) : QString();

    MainWindowMarkdownReader w(initialFile);
    w.show();
    return a.exec();
}
