#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

namespace katsuji {

// Minimal zlib-backed ZIP archive reader and writer (Store + Deflate)
// used for OOXML (.docx) and ODF (.odt) container interop.
class ZipArchive {
public:
    void addEntry(const QString& path, const QByteArray& data);
    bool hasEntry(const QString& path) const;
    QByteArray entry(const QString& path) const;
    const QMap<QString, QByteArray>& entries() const { return entries_; }

    // Write all entries into a standard PKZIP file on disk.
    bool writeToFile(const QString& filePath, QString* errorOut = nullptr) const;

    // Parse a standard PKZIP file from disk into entries_.
    bool readFromFile(const QString& filePath, QString* errorOut = nullptr);

private:
    QMap<QString, QByteArray> entries_;
};

} // namespace katsuji
