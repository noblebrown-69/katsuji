#pragma once

#include "page_layout.h"
#include "style_manager.h"

#include <QObject>
#include <QString>

class QTextDocument;
class QTimer;

namespace katsuji {

// Atomic document save: writes to a sibling temporary file with matching
// extension, flushes/fsyncs to disk, and atomically renames into place so
// cloud-sync daemons (e.g. Dropbox) never observe a half-written file.
bool saveDocumentAtomic(const QString& filePath,
                        const QTextDocument* doc,
                        const PageLayoutConfig& layout,
                        const StyleManager& styles,
                        QString* errorOut = nullptr);

class AutosaveManager : public QObject {
    Q_OBJECT
public:
    explicit AutosaveManager(const QString& portableDocsDir, QObject* parent = nullptr);

    bool isEnabled() const { return enabled_; }
    void setEnabled(bool enabled);

    QString recoveryDirPath() const;
    QString recoveryFilePath() const;
    bool hasRecoverySnapshot() const;
    void clearRecoverySnapshot();

    void notifyDocumentModified();
    void stopTimers();

    // Perform an immediate atomic autosave (to currentFilePath if non-empty,
    // otherwise to the untitled crash-recovery snapshot).
    bool performSave(const QString& currentFilePath,
                     const QTextDocument* doc,
                     const PageLayoutConfig& layout,
                     const StyleManager& styles,
                     QString* statusOut = nullptr,
                     QString* errorOut = nullptr);

signals:
    void saveRequested();
    void autosaveStatus(const QString& message, bool savedNamedFile);

private:
    QString portableDocsDir_;
    bool enabled_ = true;
    QTimer* debounceTimer_ = nullptr;
    QTimer* periodicTimer_ = nullptr;
};

} // namespace katsuji
