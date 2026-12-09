#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

struct ResolvedFont {
    QString fontId;       // Unique cache key e.g. "Oswald|700|normal"
    QString family;
    QString weight;       // "400" or "700"
    QString style;        // "normal" or "italic"
    QString sourcePath;
    QByteArray rawBytes;
    bool valid = false;
};

class FontFileResolver {
public:
    static constexpr qsizetype kMaxFontBytes = 5 * 1024 * 1024; // 5 MiB safety cap
    static constexpr qsizetype kDefaultBase64ChunkChars = 40000; // < 64 KB CastV2 message limit

    FontFileResolver() = default;

    /// Resolve a Qt font family + style to raw .ttf/.otf/.woff/.woff2 bytes (cached in memory).
    ResolvedFont resolveFont(const QString& family, bool bold, bool italic);

    /// Build canonical font ID string used on the CastV2 wire protocol.
    static QString makeFontId(const QString& family, bool bold, bool italic);

    /// Split raw font bytes into Base64 chunks each <= maxChunkChars characters.
    static QStringList chunkFontBase64(const QByteArray& rawBytes, qsizetype maxChunkChars = kDefaultBase64ChunkChars);

private:
    QString findFontFilePath(const QString& family, bool bold, bool italic) const;
    static bool isSupportedFontExtension(const QString& filePath);

    QHash<QString, ResolvedFont> m_cache;
};
