#include "../inc/Library.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QSet>
#include <QDateTime>
#include <QElapsedTimer>
#include "../inc/ShowSerializer.h"
#include "../inc/SlideLayout.h"
#include <algorithm>

namespace Library {

namespace {
constexpr qint64 kLayoutStatTtlMs = 2000;

struct CachedLayoutProps {
    qint64 mtimeMs = 0;
    qint64 size = 0;
    qint64 lastVerifiedMs = 0;
    QVariantMap props;
};
QHash<QString, CachedLayoutProps>& layoutPropsCache() {
    static QHash<QString, CachedLayoutProps> cache;
    return cache;
}
quint64& layoutCacheGenCounter() {
    static quint64 gen = 1;
    return gen;
}
qint64 monotonicNowMs() {
    static QElapsedTimer timer = []() {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return timer.elapsed();
}
} // namespace

QString rootDir() {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/FOHMedia/library";
}

QString showsDir() {
    QString path = rootDir() + "/shows";
    if (!QFileInfo::exists(path)) {
        QDir().mkpath(path);
    }
    return path;
}

QString slidedecksDir() {
    return QDir(rootDir()).filePath("slidedecks");
}

QString layoutsDir() {
    return QDir(rootDir()).filePath("layouts");
}

QString mediaDir() {
    return QDir(rootDir()).filePath("media");
}

void ensureDirectories() {
    QDir root(rootDir());
    if (!root.exists()) {
        root.mkpath(".");
    }
    
    QDir shows(showsDir());
    if (!shows.exists()) {
        shows.mkpath(".");
    }
    
    QDir decks(slidedecksDir());
    if (!decks.exists()) {
        decks.mkpath(".");
    }

    QDir layouts(layoutsDir());
    const bool layoutsDirCreated = !layouts.exists();
    if (layoutsDirCreated) {
        layouts.mkpath(".");
    }
    const bool layoutsEmpty =
        layouts.entryList({QStringLiteral("*.fohl"), QStringLiteral("*.json")}, QDir::Files).isEmpty();
    const QString defaultsMarker = layouts.filePath(QStringLiteral(".default_layouts_seeded"));
    const bool shouldSeedDefaults = layoutsDirCreated || layoutsEmpty || !QFile::exists(defaultsMarker);

    if (layoutsDirCreated || layoutsEmpty) {
        // Generate Default.fohl
        QString defaultLayoutFile = layouts.filePath("Default.fohl");
        if (!QFile::exists(defaultLayoutFile)) {
            SlideLayout defaultLayout;
            defaultLayout.name = "Default";
            defaultLayout.width = 1920;
            defaultLayout.height = 1080;
            defaultLayout.fontFamily = "Bebas Neue";
            defaultLayout.fontSize = 90;
            defaultLayout.fontColor = Qt::white;
            defaultLayout.backgroundColor = Qt::black;
            defaultLayout.alignment = Qt::AlignCenter;
            defaultLayout.textBounds = QRect(0, 0, 1920, 1080);

            ShowSerializer::saveLayoutToFile(defaultLayout, defaultLayoutFile);
            invalidateLayoutCache(QStringLiteral("Default.fohl"));
        }
    }

    QDir media(mediaDir());
    if (!media.exists()) {
        media.mkpath(".");
    }

    if (shouldSeedDefaults) {
        QString defaultStage = layouts.filePath("StageDefault.fohl");
        if (!QFile::exists(defaultStage)) {
            SlideLayout l;
            l.name = "StageDefault";
            l.fontColor = QColor("#FFFF00"); // high contrast yellow
            l.backgroundColor = QColor("#000000"); // black background
            l.allowDeckBackground = false;
            l.textBounds = QRect(100, 100, 1720, 440); // Top half
            ShowSerializer::saveLayoutToFile(l, defaultStage);
            invalidateLayoutCache(QStringLiteral("StageDefault.fohl"));
        }

        // Seed Background Only.fohl as a real, visible, operator-editable layout file on disk.
        // Once seeded, the operator can inspect, resize, edit, clone, rename, or delete it like any layout.
        const QString bgOnlyFile = layouts.filePath(QStringLiteral("Background Only.fohl"));
        if (!QFile::exists(bgOnlyFile)) {
            SlideLayout bgOnly;
            bgOnly.name = QStringLiteral("Background Only");
            bgOnly.width = 1920;
            bgOnly.height = 1080;
            bgOnly.fontFamily = QStringLiteral("Bebas Neue");
            bgOnly.fontSize = 90;
            bgOnly.fontColor = Qt::white;
            bgOnly.backgroundColor = Qt::black;
            bgOnly.alignment = Qt::AlignCenter;
            bgOnly.hasMainText = false;
            bgOnly.hasNextText = false;
            bgOnly.hasSlideImage = false;
            ShowSerializer::saveLayoutToFile(bgOnly, bgOnlyFile);
            invalidateLayoutCache(QStringLiteral("Background Only.fohl"));
        }

        QFile marker(defaultsMarker);
        if (marker.open(QIODevice::WriteOnly)) {
            marker.close();
        }
    }
}

QStringList listShowFiles() {
    QDir dir(showsDir());
    return dir.entryList({"*.fohs", "*.yaml"}, QDir::Files, QDir::Name);
}

QStringList listSlidedeckFiles() {
    QDir dir(slidedecksDir());
    return dir.entryList({"*.fohd", "*.json"}, QDir::Files, QDir::Name);
}

QStringList listLayoutFiles() {
    QDir dir(layoutsDir());
    return dir.entryList({"*.fohl", "*.json"}, QDir::Files, QDir::Name);
}

QString getShowTitle(const QString& filename) {
    QFile file(showsDir() + "/" + filename);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return filename;
    
    QByteArray data = file.readAll();
    
    // Try parsing as JSON first
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isObject()) {
        QJsonObject root = doc.object();
        if (root.contains("show_title")) {
            return root["show_title"].toString();
        }
    }
    
    // Fallback to line-by-line parsing for older formats
    QTextStream in(data);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.startsWith("show_title:")) {
            int firstQuote = static_cast<int>(line.indexOf('"'));
            int lastQuote = static_cast<int>(line.lastIndexOf('"'));
            if (firstQuote != -1 && lastQuote != -1 && lastQuote > firstQuote) {
                return line.mid(firstQuote + 1, lastQuote - firstQuote - 1);
            }
            return line.mid(11).trimmed();
        }
    }
    return filename;
}

QString getDeckTitle(const QString& filename) {
    QFile file(QDir(slidedecksDir()).filePath(filename));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return filename;
    QByteArray data = file.readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isObject()) {
        QJsonObject root = doc.object();
        if (root.contains("metadata") && root["metadata"].isObject()) {
            QJsonObject meta = root["metadata"].toObject();
            if (meta.contains("title")) {
                return meta["title"].toString();
            }
        }
    }
    return filename;
}

void invalidateLayoutCache(const QString& layoutName) {
    ++layoutCacheGenCounter();
    if (layoutName.isEmpty()) {
        layoutPropsCache().clear();
        return;
    }
    QString key = layoutName;
    if (!key.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive) &&
        !key.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        key += QLatin1String(".fohl");
    }
    layoutPropsCache().remove(key.toLower());
}

quint64 layoutCacheGeneration() {
    return layoutCacheGenCounter();
}

QString ensureDefaultImageLayout() {
    const QString filename = QStringLiteral("ImageDefault.fohl");
    const QString path = QDir(layoutsDir()).filePath(filename);
    if (!QFile::exists(path)) {
        ensureDirectories();
        SlideLayout l;
        l.name = QStringLiteral("ImageDefault");
        l.width = 1920;
        l.height = 1080;
        l.backgroundColor = Qt::black;
        l.hasMainText = true;
        l.textBounds = QRect(100, 100, 1720, 880);
        l.fontFamily = QStringLiteral("Bebas Neue");
        l.fontSize = 90;
        l.fontColor = Qt::white;
        l.alignment = Qt::AlignCenter;
        l.mainTextZOrder = 1;
        l.hasNextText = false;
        l.hasSlideImage = true;
        l.slideImageBounds = QRect(0, 0, 1920, 1080);
        l.slideImageFitMode = QStringLiteral("fit");
        l.slideImageCornerRadius = 0;
        l.slideImageBorderWidth = 0;
        l.slideImageBorderColor = Qt::white;
        l.slideImageZOrder = 0;
        ShowSerializer::saveLayoutToFile(l, path);
        invalidateLayoutCache(filename);
    }
    return filename;
}

QVariantMap getLayoutProperties(const QString& layoutName) {
    if (layoutName.isEmpty() ||
        layoutName.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0 ||
        layoutName.compare(QLatin1String("Disabled.fohl"), Qt::CaseInsensitive) == 0) {
        return {};
    }
    QString filename = layoutName;
    if (!filename.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive) &&
        !filename.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        filename += QLatin1String(".fohl");
    }
    const QString cacheKey = filename.toLower();
    auto& cache = layoutPropsCache();
    const qint64 nowMs = monotonicNowMs();
    auto it = cache.find(cacheKey);
    if (it != cache.end() && (nowMs - it->lastVerifiedMs) < kLayoutStatTtlMs) {
        return it->props;
    }

    const QString path = layoutsDir() + "/" + filename;
    QFileInfo info(path);
    if (!info.exists()) {
        if (it != cache.end()) {
            cache.erase(it);
        }
        return {};
    }

    const qint64 mtimeMs = info.lastModified().toMSecsSinceEpoch();
    const qint64 fileSize = info.size();
    if (it != cache.end() && it->mtimeMs == mtimeMs && it->size == fileSize) {
        it->lastVerifiedMs = nowMs;
        return it->props;
    }

    QVariantMap map;
    SlideLayout layout = ShowSerializer::loadLayoutFile(path);
    map["name"] = layout.name;
    map["width"] = layout.width;
    map["height"] = layout.height;
    map["hasMainText"] = layout.hasMainText;
    map["mainTextZOrder"] = layout.mainTextZOrder;
    map["fontFamily"] = layout.fontFamily;
    map["fontSize"] = layout.fontSize;
    map["fontColor"] = layout.fontColor.name(QColor::HexArgb);
    map["isBold"] = layout.isBold;
    map["isItalic"] = layout.isItalic;
    map["allCaps"] = layout.allCaps;
    map["shadowEnabled"] = layout.shadowEnabled;
    map["shadowColor"] = layout.shadowColor.name(QColor::HexArgb);
    map["shadowBlur"] = layout.shadowBlur;
    map["shadowOffsetX"] = layout.shadowOffsetX;
    map["shadowOffsetY"] = layout.shadowOffsetY;
    map["backgroundColor"] = layout.backgroundColor.name(QColor::HexArgb);
    map["alignment"] = static_cast<int>(layout.alignment);
    map["hasNextText"] = layout.hasNextText;
    map["nextTextZOrder"] = layout.nextTextZOrder;
    map["textBoundsX"] = layout.textBounds.x();
    map["textBoundsY"] = layout.textBounds.y();
    map["textBoundsWidth"] = layout.textBounds.width();
    map["textBoundsHeight"] = layout.textBounds.height();
    map["nextTextBoundsX"] = layout.nextTextBounds.x();
    map["nextTextBoundsY"] = layout.nextTextBounds.y();
    map["nextTextBoundsWidth"] = layout.nextTextBounds.width();
    map["nextTextBoundsHeight"] = layout.nextTextBounds.height();
    map["nextFontFamily"] = layout.nextFontFamily;
    map["nextFontSize"] = layout.nextFontSize;
    map["nextFontColor"] = layout.nextFontColor.name(QColor::HexArgb);
    map["nextIsBold"] = layout.nextIsBold;
    map["nextIsItalic"] = layout.nextIsItalic;
    map["nextAllCaps"] = layout.nextAllCaps;
    map["nextAlignment"] = static_cast<int>(layout.nextAlignment);
    map["nextShadowEnabled"] = layout.nextShadowEnabled;
    map["nextShadowColor"] = layout.nextShadowColor.name(QColor::HexArgb);
    map["nextShadowBlur"] = layout.nextShadowBlur;
    map["nextShadowOffsetX"] = layout.nextShadowOffsetX;
    map["nextShadowOffsetY"] = layout.nextShadowOffsetY;
    map["backgroundImage"] = layout.backgroundImage;
    map["allowDeckBackground"] = layout.allowDeckBackground;

    map["hasSlideImage"] = layout.hasSlideImage;
    map["slideImageBoundsX"] = layout.slideImageBounds.x();
    map["slideImageBoundsY"] = layout.slideImageBounds.y();
    map["slideImageBoundsWidth"] = layout.slideImageBounds.width();
    map["slideImageBoundsHeight"] = layout.slideImageBounds.height();
    map["slideImageFitMode"] = layout.slideImageFitMode;
    map["slideImageCornerRadius"] = layout.slideImageCornerRadius;
    map["slideImageBorderWidth"] = layout.slideImageBorderWidth;
    map["slideImageBorderColor"] = layout.slideImageBorderColor.name(QColor::HexArgb);
    map["slideImageZOrder"] = layout.slideImageZOrder;
    
    QVariantList timersList;
    for (const auto& timer : layout.timers) {
        timersList.append(timer.toJson().toVariantMap());
    }
    map["timers"] = timersList;
    
    QVariantList customElementsList;
    for (const auto& element : layout.customElements) {
        customElementsList.append(element.toJson().toVariantMap());
    }
    map["customElements"] = customElementsList;
    
    if (!layout.backgroundImage.isEmpty()) {
        QString bgPath = layout.backgroundImage;
        if (bgPath.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
            bgPath = QUrl(bgPath).toLocalFile();
        } else if (!QFileInfo(bgPath).isAbsolute()) {
            bgPath = mediaDir() + QLatin1Char('/') + bgPath;
        }
        if (QFile::exists(bgPath)) {
            map["backgroundUrl"] = QUrl::fromLocalFile(bgPath).toString();
        }
    }

    cache.insert(cacheKey, CachedLayoutProps{mtimeMs, fileSize, nowMs, map});
    return map;
}

QList<QPair<QString, QString>> listShowsWithTitles() {
    struct CachedShowMeta {
        qint64 mtimeMs = -1;
        qint64 size = -1;
        QString title;
    };
    static QHash<QString, CachedShowMeta> showMetaCache;

    const QString dir = showsDir();
    const QStringList files = listShowFiles();
    QSet<QString> presentKeys;
    presentKeys.reserve(files.size());

    QList<QPair<QString, QString>> result;
    result.reserve(files.size());

    for (const QString& f : files) {
        const QString fullPath = dir + QLatin1Char('/') + f;
        presentKeys.insert(fullPath);

        const QFileInfo fi(fullPath);
        const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        const qint64 fileSize = fi.size();

        const auto it = showMetaCache.constFind(fullPath);
        if (it != showMetaCache.constEnd() && it->mtimeMs == mtimeMs && it->size == fileSize) {
            result.append({it->title, fullPath});
            continue;
        }

        const QString title = getShowTitle(f);
        showMetaCache.insert(fullPath, CachedShowMeta{mtimeMs, fileSize, title});
        result.append({title, fullPath});
    }

    for (auto it = showMetaCache.begin(); it != showMetaCache.end();) {
        if (!presentKeys.contains(it.key())) {
            it = showMetaCache.erase(it);
        } else {
            ++it;
        }
    }

    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
    });
    return result;
}

QList<QPair<QString, QString>> listDecksWithTitles() {
    QList<QPair<QString, QString>> result;
    const QList<DeckMetadata> meta = listDecksWithMetadata();
    result.reserve(meta.size());
    for (const DeckMetadata& m : meta) {
        result.append({m.title, m.path});
    }
    return result;
}

QList<DeckMetadata> listDecksWithMetadata() {
    struct CachedDeckMeta {
        qint64 mtimeMs = -1;
        qint64 size = -1;
        QString title;
        bool isImageDeck = false;
    };
    static QHash<QString, CachedDeckMeta> deckMetaCache;

    const QString dir = slidedecksDir();
    const QStringList files = listSlidedeckFiles();
    QSet<QString> presentKeys;
    presentKeys.reserve(files.size());

    QList<DeckMetadata> result;
    result.reserve(files.size());

    for (const QString& f : files) {
        const QString fullPath = dir + QLatin1Char('/') + f;
        presentKeys.insert(fullPath);

        const QFileInfo fi(fullPath);
        const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        const qint64 fileSize = fi.size();

        auto it = deckMetaCache.constFind(fullPath);
        if (it != deckMetaCache.constEnd() && it->mtimeMs == mtimeMs && it->size == fileSize) {
            result.append({it->title, fullPath, it->isImageDeck});
            continue;
        }

        QString title = f;
        bool isImageDeck = false;
        QFile file(fullPath);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject()) {
                const QJsonObject root = doc.object();
                if (root.value(QLatin1String("metadata")).isObject()) {
                    const QString metaTitle = root.value(QLatin1String("metadata")).toObject().value(QLatin1String("title")).toString();
                    if (!metaTitle.isEmpty()) {
                        title = metaTitle;
                    }
                }
                const QJsonObject comps = root.value(QLatin1String("components")).toObject();
                if (comps.contains(QLatin1String("Images"))) {
                    isImageDeck = true;
                } else {
                    for (auto cit = comps.constBegin(); cit != comps.constEnd() && !isImageDeck; ++cit) {
                        const QJsonArray slides = cit.value().toArray();
                        for (const QJsonValue& sv : slides) {
                            if (!sv.toObject().value(QLatin1String("foreground_image")).toString().isEmpty()) {
                                isImageDeck = true;
                                break;
                            }
                        }
                    }
                }
            }
        }

        deckMetaCache.insert(fullPath, CachedDeckMeta{mtimeMs, fileSize, title, isImageDeck});
        result.append({title, fullPath, isImageDeck});
    }

    // Prune deleted files from cache so it never grows unbounded
    for (auto it = deckMetaCache.begin(); it != deckMetaCache.end(); ) {
        if (!presentKeys.contains(it.key())) {
            it = deckMetaCache.erase(it);
        } else {
            ++it;
        }
    }

    std::sort(result.begin(), result.end(), [](const DeckMetadata& a, const DeckMetadata& b) {
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });
    return result;
}

QString uniqueDestPath(const QString& dir, const QString& filename) {
    QFileInfo info(filename);
    QString baseName = info.completeBaseName();
    QString extension = info.suffix();
    if (!extension.isEmpty()) extension = "." + extension;

    QString destPath = dir + "/" + filename;
    int count = 2;
    while (QFile::exists(destPath)) {
        destPath = QString("%1/%2 (%3)%4").arg(dir, baseName).arg(count++).arg(extension);
    }
    return destPath;
}

QString importSlidedeckFile(const QString& srcPath) {
    QFileInfo srcInfo(srcPath);
    QString destPath = uniqueDestPath(slidedecksDir(), srcInfo.fileName());
    if (QFile::copy(srcPath, destPath)) {
        return destPath;
    }
    return QString();
}

QString importShowFile(const QString& srcPath) {
    QFileInfo srcInfo(srcPath);
    QString destPath = uniqueDestPath(showsDir(), srcInfo.fileName());

    // Minimal YAML parsing to find referenced decks
    QFile file(srcPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }

    QDir srcDir = srcInfo.dir();
    QTextStream in(&file);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        // Look for "- deck: "HoneyInTheRock.fohd"" or similar
        if (line.startsWith("- deck:")) {
            QString deckName;
            int firstQuote = static_cast<int>(line.indexOf('"'));
            int lastQuote = static_cast<int>(line.lastIndexOf('"'));
            if (firstQuote != -1 && lastQuote != -1 && lastQuote > firstQuote) {
                deckName = line.mid(firstQuote + 1, lastQuote - firstQuote - 1);
            } else {
                deckName = line.mid(7).trimmed();
            }

            if (!deckName.isEmpty()) {
                QString srcDeckPath = srcDir.absoluteFilePath(deckName);
                if (QFile::exists(srcDeckPath)) {
                    // Import deck if it doesn't exist in library or just ensure it's there
                    // The requirement says "copies any not yet present in slidedecksDir()"
                    QString destDeckPath = slidedecksDir() + "/" + deckName;
                    if (!QFile::exists(destDeckPath)) {
                        QFile::copy(srcDeckPath, destDeckPath);
                    }
                }
            }
        }
    }
    file.close();

    if (QFile::copy(srcPath, destPath)) {
        return destPath;
    }
    return QString();
}

} // namespace Library
