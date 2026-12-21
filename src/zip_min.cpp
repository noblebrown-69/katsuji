#include "zip_min.h"

#include <QByteArray>
#include <QFile>
#include <QString>

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace katsuji {
namespace {

constexpr uint16_t kVersionMadeBy = 0x031E;   // made by: Unix, version 3.1e
constexpr uint16_t kVersionNeededStore = 0x000A;  // 1.0
constexpr uint16_t kVersionNeededDeflate = 0x0014; // 2.0

uint32_t readU32(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t readU16(const unsigned char* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

void putU16(std::vector<unsigned char>& out, uint16_t v) {
    out.push_back(static_cast<unsigned char>(v & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 8) & 0xFF));
}

void putU32(std::vector<unsigned char>& out, uint32_t v) {
    out.push_back(static_cast<unsigned char>(v & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 8) & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 16) & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 24) & 0xFF));
}

// Raw Deflate of `in` into a growing buffer. Returns false on failure.
bool rawDeflate(const unsigned char* in, size_t inLen, std::vector<unsigned char>& outBuf) {
    outBuf.clear();
    if (inLen == 0) {
        return true;
    }

    z_stream strm{};
    if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS,
                     MAX_MEM_LEVEL, Z_DEFAULT_STRATEGY) != Z_OK) {
        return false;
    }

    const size_t chunk = 64 * 1024;
    strm.next_in = const_cast<Bytef*>(in);
    strm.avail_in = static_cast<uInt>(std::min<size_t>(inLen, 0xFFFFFFFFu));

    bool ok = true;
    while (strm.avail_in > 0 || strm.total_in < inLen) {
        const size_t pos = outBuf.size();
        outBuf.resize(pos + chunk);
        strm.next_out = reinterpret_cast<Bytef*>(outBuf.data() + pos);
        strm.avail_out = static_cast<uInt>(chunk);

        int rc = deflate(&strm, Z_FINISH);
        if (rc != Z_OK && rc != Z_STREAM_END) {
            ok = false;
            break;
        }
        outBuf.resize(pos + (chunk - strm.avail_out));
        if (rc == Z_STREAM_END) {
            break;
        }
    }

    deflateEnd(&strm);
    return ok;
}

// Raw inflate of `in` into a growing buffer. Returns false on failure.
bool rawInflate(const unsigned char* in, size_t inLen, std::vector<unsigned char>& outBuf) {
    outBuf.clear();
    if (inLen == 0) {
        return true;
    }

    z_stream strm{};
    if (inflateInit2(&strm, -MAX_WBITS) != Z_OK) {
        return false;
    }

    const size_t chunk = 64 * 1024;
    strm.next_in = const_cast<Bytef*>(in);
    strm.avail_in = static_cast<uInt>(std::min<size_t>(inLen, 0xFFFFFFFFu));

    bool ok = true;
    while (true) {
        const size_t pos = outBuf.size();
        outBuf.resize(pos + chunk);
        strm.next_out = reinterpret_cast<Bytef*>(outBuf.data() + pos);
        strm.avail_out = static_cast<uInt>(chunk);

        int rc = inflate(&strm, Z_NO_FLUSH);
        if (rc == Z_BUF_ERROR && strm.avail_out == 0) {
            // Output buffer full; grow and continue.
            outBuf.resize(pos + chunk);
            continue;
        }
        if (rc != Z_STREAM_END && rc != Z_OK) {
            ok = false;
            break;
        }
        outBuf.resize(pos + (chunk - strm.avail_out));
        if (rc == Z_STREAM_END) {
            break;
        }
    }

    inflateEnd(&strm);
    return ok;
}

} // namespace

void ZipArchive::addEntry(const QString& path, const QByteArray& data) {
    entries_[path] = data;
}

bool ZipArchive::hasEntry(const QString& path) const {
    return entries_.contains(path);
}

QByteArray ZipArchive::entry(const QString& path) const {
    auto it = entries_.find(path);
    if (it != entries_.end()) {
        return *it;
    }
    return {};
}

bool ZipArchive::writeToFile(const QString& filePath, QString* errorOut) const {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = QStringLiteral("cannot open %1 for writing").arg(filePath);
        }
        return false;
    }

    std::vector<unsigned char> out;
    std::vector<unsigned char> cdBuf;

    for (auto it = entries_.cbegin(); it != entries_.cend(); ++it) {
        const QString& name = it.key();
        const QByteArray& raw = *it;
        const unsigned char* inData = reinterpret_cast<const unsigned char*>(raw.constData());
        const size_t inLen = static_cast<size_t>(raw.size());

        uint32_t crc = static_cast<uint32_t>(crc32(0L, Z_NULL, 0));
        if (inLen > 0) {
            crc = static_cast<uint32_t>(crc32(crc, inData, static_cast<uInt>(std::min<size_t>(inLen, 0xFFFFFFFFu))));
        }

        // Decide compression: Deflate only when it actually shrinks the data.
        std::vector<unsigned char> compressed;
        bool useDeflate = false;
        if (inLen > 0) {
            if (rawDeflate(inData, inLen, compressed)) {
                if (compressed.size() < inLen) {
                    useDeflate = true;
                }
            }
        }

        const uint16_t method = useDeflate ? 8 : 0;
        const size_t compLen = useDeflate ? compressed.size() : inLen;
        const unsigned char* payload = useDeflate ? compressed.data() : inData;

        // --- Local file header (0x04034b50) ---
        std::vector<unsigned char> lfh;
        putU32(lfh, 0x04034B50);
        putU16(lfh, useDeflate ? kVersionNeededDeflate : kVersionNeededStore);
        putU16(lfh, 0); // flags: no extra fields, no data descriptor
        putU16(lfh, method);
        putU16(lfh, 0); // mod time
        putU16(lfh, 0); // mod date
        putU32(lfh, crc);
        putU32(lfh, static_cast<uint32_t>(compLen));
        putU32(lfh, static_cast<uint32_t>(inLen));

        QByteArray nameBytes = name.toUtf8();
        putU16(lfh, static_cast<uint16_t>(nameBytes.size()));
        putU16(lfh, 0); // extra field length
        lfh.insert(lfh.end(), nameBytes.constBegin(), nameBytes.constEnd());

        const uint32_t localOffset = static_cast<uint32_t>(out.size());
        out.insert(out.end(), lfh.begin(), lfh.end());
        out.insert(out.end(), payload, payload + compLen);

        // --- Central directory header (0x02014b50) ---
        std::vector<unsigned char> cdh;
        putU32(cdh, 0x02014B50);
        putU16(cdh, kVersionMadeBy);
        putU16(cdh, useDeflate ? kVersionNeededDeflate : kVersionNeededStore);
        putU16(cdh, 0); // flags
        putU16(cdh, method);
        putU16(cdh, 0); // mod time
        putU16(cdh, 0); // mod date
        putU32(cdh, crc);
        putU32(cdh, static_cast<uint32_t>(compLen));
        putU32(cdh, static_cast<uint32_t>(inLen));
        putU16(cdh, static_cast<uint16_t>(nameBytes.size()));
        putU16(cdh, 0); // extra field length
        putU16(cdh, 0); // comment length
        putU16(cdh, 0); // disk number start
        putU16(cdh, 0); // internal attrs
        putU32(cdh, 0); // external attrs
        putU32(cdh, localOffset);
        cdh.insert(cdh.end(), nameBytes.constBegin(), nameBytes.constEnd());

        cdBuf.insert(cdBuf.end(), cdh.begin(), cdh.end());
    }

    // --- Append Central Directory and End of Central Directory (0x06054b50) ---
    const uint32_t cdStart = static_cast<uint32_t>(out.size());
    const uint32_t cdSize = static_cast<uint32_t>(cdBuf.size());
    out.insert(out.end(), cdBuf.begin(), cdBuf.end());

    std::vector<unsigned char> eocd;
    putU32(eocd, 0x06054B50);
    putU16(eocd, 0); // disk number
    putU16(eocd, 0); // disk where CD starts
    putU16(eocd, static_cast<uint16_t>(entries_.size()));
    putU16(eocd, static_cast<uint16_t>(entries_.size()));
    putU32(eocd, cdSize);
    putU32(eocd, cdStart);
    putU16(eocd, 0); // comment length
    out.insert(out.end(), eocd.begin(), eocd.end());

    if (file.write(reinterpret_cast<const char*>(out.data()), static_cast<qint64>(out.size())) != static_cast<qint64>(out.size())) {
        file.close();
        if (errorOut) {
            *errorOut = QStringLiteral("short write to %1").arg(filePath);
        }
        return false;
    }

    file.close();
    return true;
}

bool ZipArchive::readFromFile(const QString& filePath, QString* errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("cannot open %1 for reading").arg(filePath);
        }
        return false;
    }

    QByteArray blob = file.readAll();
    file.close();

    const unsigned char* base = reinterpret_cast<const unsigned char*>(blob.constData());
    const size_t total = static_cast<size_t>(blob.size());

    // --- Locate End of Central Directory (0x06054b50) ---
    int64_t eocdPos = -1;
    const int64_t minPos = std::max<int64_t>(0, static_cast<int64_t>(total) - 22 - 0xFFFF);
    for (int64_t i = static_cast<int64_t>(total) - 22; i >= minPos; --i) {
        if (i + 22 <= static_cast<int64_t>(total) &&
            base[i] == 'P' && base[i + 1] == 'K' &&
            static_cast<uint8_t>(base[i + 2]) == 5 && static_cast<uint8_t>(base[i + 3]) == 6) {
            eocdPos = i;
            break;
        }
    }

    if (eocdPos < 0) {
        if (errorOut) {
            *errorOut = QStringLiteral("end of central directory record not found");
        }
        return false;
    }

    const uint16_t entryCount = readU16(base + eocdPos + 10);
    const uint32_t cdOffset = readU32(base + eocdPos + 16);

    if (static_cast<size_t>(cdOffset) > total) {
        if (errorOut) {
            *errorOut = QStringLiteral("central directory offset out of range");
        }
        return false;
    }

    // --- Parse Central Directory entries and read each file ---
    entries_.clear();
    size_t pos = cdOffset;

    for (uint32_t i = 0; i < entryCount; ++i) {
        if (pos + 46 > total ||
            base[pos] != 'P' || base[pos + 1] != 'K' ||
            static_cast<uint8_t>(base[pos + 2]) != 1 || static_cast<uint8_t>(base[pos + 3]) != 2) {
            if (errorOut) {
                *errorOut = QStringLiteral("malformed central directory header at offset %1").arg(pos);
            }
            return false;
        }

        const uint16_t method = readU16(base + pos + 10);
        const uint32_t crc = readU32(base + pos + 16);
        const uint32_t compSize = readU32(base + pos + 20);
        const uint32_t uncompSize = readU32(base + pos + 24);
        const uint16_t nameLen = readU16(base + pos + 28);
        const uint16_t extraLen = readU16(base + pos + 30);
        const uint16_t commentLen = readU16(base + pos + 32);
        const uint32_t localOffset = readU32(base + pos + 42);

        if (pos + 46 + nameLen > total) {
            if (errorOut) {
                *errorOut = QStringLiteral("central directory name out of range");
            }
            return false;
        }

        const QString name = QString::fromUtf8(
            reinterpret_cast<const char*>(base + pos + 46),
            static_cast<qsizetype>(nameLen));
        pos += 46 + nameLen + extraLen + commentLen;

        // --- Verify local file header (0x04034b50) ---
        if (localOffset + 30 > total ||
            base[localOffset] != 'P' || base[localOffset + 1] != 'K' ||
            static_cast<uint8_t>(base[localOffset + 2]) != 3 || static_cast<uint8_t>(base[localOffset + 3]) != 4) {
            if (errorOut) {
                *errorOut = QStringLiteral("malformed local file header for %1").arg(name);
            }
            return false;
        }

        const uint16_t lNameLen = readU16(base + localOffset + 26);
        const uint16_t lExtraLen = readU16(base + localOffset + 28);
        const size_t dataStart = static_cast<size_t>(localOffset) + 30 + lNameLen + lExtraLen;

        if (dataStart + compSize > total) {
            if (errorOut) {
                *errorOut = QStringLiteral("compressed data out of range for %1").arg(name);
            }
            return false;
        }

        const unsigned char* data = base + dataStart;
        QByteArray result;

        if (method == 8) {
            std::vector<unsigned char> inflated;
            if (!rawInflate(data, compSize, inflated)) {
                if (errorOut) {
                    *errorOut = QStringLiteral("inflate failed for %1").arg(name);
                }
                return false;
            }
            if (inflated.size() != static_cast<size_t>(uncompSize)) {
                if (errorOut) {
                    *errorOut = QStringLiteral("inflate size mismatch for %1").arg(name);
                }
                return false;
            }
            result = QByteArray(reinterpret_cast<const char*>(inflated.data()), static_cast<int>(inflated.size()));
        } else if (method == 0) {
            result = QByteArray(reinterpret_cast<const char*>(data), static_cast<int>(compSize));
        } else {
            if (errorOut) {
                *errorOut = QStringLiteral("unsupported compression method %1 for %2").arg(method).arg(name);
            }
            return false;
        }

        // --- Verify CRC32 ---
        uint32_t actualCrc = static_cast<uint32_t>(crc32(0L, Z_NULL, 0));
        if (!result.isEmpty()) {
            actualCrc = static_cast<uint32_t>(crc32(actualCrc, reinterpret_cast<const Bytef*>(result.constData()),
                                                     static_cast<uInt>(std::min<size_t>(result.size(), 0xFFFFFFFFu))));
        }

        if (actualCrc != crc) {
            if (errorOut) {
                *errorOut = QStringLiteral("CRC mismatch for %1").arg(name);
            }
            return false;
        }

        entries_[name] = result;
    }

    return true;
}

} // namespace katsuji
