#include "main_window.h"
#include "self_test.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace {

// Portable Docs/ folder beside the AppImage (when running from APPIMAGE) or beside the executable.
QString resolvePortableDocsDir() {
    const QByteArray appImageEnv = qgetenv("APPIMAGE");
    QString baseDir;
    if (!appImageEnv.isEmpty()) {
        baseDir = QFileInfo(QString::fromLocal8Bit(appImageEnv)).absolutePath();
    } else {
        baseDir = QCoreApplication::applicationDirPath();
    }
    QDir docsDir(QDir(baseDir).filePath(QStringLiteral("Docs")));
    if (!docsDir.exists()) {
        docsDir.mkpath(QStringLiteral("."));
    }
    return docsDir.absolutePath();
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Katsuji"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setOrganizationName(QStringLiteral("noblebrown-69"));

    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--self-test"))) {
        return katsuji::runSelfTest();
    }

    const QString docsDir = resolvePortableDocsDir();
    katsuji::MainWindow window(docsDir);
    window.show();

    for (int i = 1; i < args.size(); ++i) {
        if (!args[i].startsWith(QLatin1Char('-')) && QFileInfo::exists(args[i])) {
            window.openFilePath(args[i]);
            break;
        }
    }

    return app.exec();
}
