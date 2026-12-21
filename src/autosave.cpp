#include "autosave.h"
#include "doc_io.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSettings>
#include <QTime>
#include <QTimer>

#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

namespace katsuji {

bool saveDocumentAtomic(const QString& filePath,
                        const QTextDocument* doc,
                        const PageLayoutConfig& layout,
                        const StyleManager& styles,
                        QString* errorOut) {
    if (!doc || filePath.isEmpty()) return false;

    const QFileInfo fi(filePath);
    QDir dir = fi.dir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorOut) *errorOut = QStringLiteral("Cannot create directory: %1").arg(dir.absolutePath());
        return false;
    }

    const QString suffix = fi.suffix();
    const QString randTag = QString::number(QRandomGenerator::global()->generate(), 16);
    const QString tmpName = QStringLiteral(".%1.katsuji-tmp-%2-%3%4")
                                .arg(fi.completeBaseName())
                                .arg(QCoreApplication::applicationPid())
                                .arg(randTag)
                                .arg(suffix.isEmpty() ? QString() : (QStringLiteral(".") + suffix));
    const QString tmpPath = dir.filePath(tmpName);

    if (!saveDocument(tmpPath, doc, layout, styles, errorOut)) {
        QFile::remove(tmpPath);
        return false;
    }

    // Flush file data to disk before atomic rename.
    const QByteArray tmpNative = QFile::encodeName(tmpPath);
    const int fd = ::open(tmpNative.constData(), O_RDONLY);
    if (fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }

    const QByteArray dstNative = QFile::encodeName(filePath);
    if (::rename(tmpNative.constData(), dstNative.constData()) != 0) {
        QFile::remove(tmpPath);
        if (errorOut) *errorOut = QStringLiteral("Atomic rename failed for %1").arg(filePath);
        return false;
    }

    return true;
}

AutosaveManager::AutosaveManager(const QString& portableDocsDir, QObject* parent)
    : QObject(parent), portableDocsDir_(portableDocsDir) {
    QSettings settings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"));
    enabled_ = settings.value(QStringLiteral("autosave/enabled"), true).toBool();

    debounceTimer_ = new QTimer(this);
    debounceTimer_->setSingleShot(true);
    debounceTimer_->setInterval(2500); // 2.5 s after typing pauses
    connect(debounceTimer_, &QTimer::timeout, this, &AutosaveManager::saveRequested);

    periodicTimer_ = new QTimer(this);
    periodicTimer_->setSingleShot(false);
    periodicTimer_->setInterval(30000); // 30 s safety net while modified
    connect(periodicTimer_, &QTimer::timeout, this, &AutosaveManager::saveRequested);
}

void AutosaveManager::setEnabled(bool enabled) {
    enabled_ = enabled;
    QSettings settings(QStringLiteral("noblebrown-69"), QStringLiteral("Katsuji"));
    settings.setValue(QStringLiteral("autosave/enabled"), enabled_);
    if (!enabled_) {
        stopTimers();
    }
}

QString AutosaveManager::recoveryDirPath() const {
    return QDir(portableDocsDir_).filePath(QStringLiteral(".katsuji-autosave"));
}

QString AutosaveManager::recoveryFilePath() const {
    return QDir(recoveryDirPath()).filePath(QStringLiteral("untitled-recovery.katsuji"));
}

bool AutosaveManager::hasRecoverySnapshot() const {
    const QFileInfo fi(recoveryFilePath());
    return fi.exists() && fi.size() > 0;
}

void AutosaveManager::clearRecoverySnapshot() {
    const QString path = recoveryFilePath();
    if (QFile::exists(path)) {
        QFile::remove(path);
    }
}

void AutosaveManager::notifyDocumentModified() {
    if (!enabled_) return;
    debounceTimer_->start();
    if (!periodicTimer_->isActive()) {
        periodicTimer_->start();
    }
}

void AutosaveManager::stopTimers() {
    debounceTimer_->stop();
    periodicTimer_->stop();
}

bool AutosaveManager::performSave(const QString& currentFilePath,
                                  const QTextDocument* doc,
                                  const PageLayoutConfig& layout,
                                  const StyleManager& styles,
                                  QString* statusOut,
                                  QString* errorOut) {
    if (!doc) return false;

    const QString nowStr = QTime::currentTime().toString(QStringLiteral("h:mm AP"));
    if (!currentFilePath.isEmpty()) {
        if (!saveDocumentAtomic(currentFilePath, doc, layout, styles, errorOut)) {
            return false;
        }
        clearRecoverySnapshot();
        stopTimers();
        const QString msg = QStringLiteral("Autosaved · %1").arg(nowStr);
        if (statusOut) *statusOut = msg;
        emit autosaveStatus(msg, true);
        return true;
    }

    QDir recDir(recoveryDirPath());
    if (!recDir.exists()) {
        recDir.mkpath(QStringLiteral("."));
    }
    if (!saveDocumentAtomic(recoveryFilePath(), doc, layout, styles, errorOut)) {
        return false;
    }
    const QString msg = QStringLiteral("Recovery saved · %1").arg(nowStr);
    if (statusOut) *statusOut = msg;
    emit autosaveStatus(msg, false);
    return true;
}

} // namespace katsuji
