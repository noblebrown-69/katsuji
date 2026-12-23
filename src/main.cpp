#include "main_window.h"
#include "self_test.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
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

QIcon buildAppIcon() {
    QIcon icon;
    icon.addFile(QStringLiteral(":/icons/katsuji-32.png"), QSize(32, 32));
    icon.addFile(QStringLiteral(":/icons/katsuji-48.png"), QSize(48, 48));
    icon.addFile(QStringLiteral(":/icons/katsuji-64.png"), QSize(64, 64));
    icon.addFile(QStringLiteral(":/icons/katsuji-128.png"), QSize(128, 128));
    icon.addFile(QStringLiteral(":/icons/katsuji-256.png"), QSize(256, 256));
    if (icon.isNull()) {
        icon.addFile(QStringLiteral(":/icons/katsuji.png"));
    }
    return icon;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Katsuji"));
    app.setApplicationVersion(QStringLiteral("0.2.1"));
    app.setOrganizationName(QStringLiteral("noblebrown-69"));
    app.setDesktopFileName(QStringLiteral("katsuji"));
    app.setWindowIcon(buildAppIcon());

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
