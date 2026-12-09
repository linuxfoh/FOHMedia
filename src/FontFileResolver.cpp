#include "../inc/FontFileResolver.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

#if defined(Q_OS_LINUX)
#include <fontconfig/fontconfig.h>
#elif defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>
#elif defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dwrite.h>
#include <wrl/client.h>
#endif

QString FontFileResolver::makeFontId(const QString& family, bool bold, bool italic) {
    return QStringLiteral("%1|%2|%3")
        .arg(family.trimmed())
        .arg(bold ? QStringLiteral("700") : QStringLiteral("400"))
        .arg(italic ? QStringLiteral("italic") : QStringLiteral("normal"));
}

bool FontFileResolver::isSupportedFontExtension(const QString& filePath) {
    const QString lower = filePath.toLower();
    return lower.endsWith(QLatin1String(".ttf")) ||
           lower.endsWith(QLatin1String(".otf")) ||
           lower.endsWith(QLatin1String(".woff")) ||
           lower.endsWith(QLatin1String(".woff2"));
}

QStringList FontFileResolver::chunkFontBase64(const QByteArray& rawBytes, qsizetype maxChunkChars) {
    QStringList chunks;
    if (rawBytes.isEmpty() || maxChunkChars <= 0) {
        return chunks;
    }
    const QByteArray b64 = rawBytes.toBase64();
    for (qsizetype offset = 0; offset < b64.size(); offset += maxChunkChars) {
        const qsizetype len = qMin(maxChunkChars, b64.size() - offset);
        chunks.append(QString::fromLatin1(b64.constData() + offset, len));
    }
    return chunks;
}

ResolvedFont FontFileResolver::resolveFont(const QString& family, bool bold, bool italic) {
    const QString trimmedFamily = family.trimmed();
    const QString key = makeFontId(trimmedFamily, bold, italic);
    if (m_cache.contains(key)) {
        return m_cache.value(key);
    }

    ResolvedFont result;
    result.fontId = key;
    result.family = trimmedFamily;
    result.weight = bold ? QStringLiteral("700") : QStringLiteral("400");
    result.style  = italic ? QStringLiteral("italic") : QStringLiteral("normal");

    if (trimmedFamily.isEmpty()) {
        m_cache.insert(key, result);
        return result;
    }

    // 1. Check FOHMedia's own bundled Bebas Neue resource first
    if (trimmedFamily.compare(QLatin1String("Bebas Neue"), Qt::CaseInsensitive) == 0) {
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList candidates = {
            QStringLiteral(":/fohmedia/fonts/BebasNeue-Regular.ttf"),
            QStringLiteral(":/default_font.ttf"),
            appDir + QStringLiteral("/BebasNeue-Regular.ttf"),
            appDir + QStringLiteral("/../Resources/BebasNeue-Regular.ttf"),
            appDir + QStringLiteral("/Media/BebasNeue-Regular.ttf")
        };
        for (const QString& path : candidates) {
            QFile f(path);
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                const QByteArray data = f.readAll();
                if (!data.isEmpty() && data.size() <= kMaxFontBytes) {
                    result.sourcePath = path;
                    result.rawBytes = data;
                    result.valid = true;
                    m_cache.insert(key, result);
                    return result;
                }
            }
        }
    }

    // 2. OS-native font file resolution
    const QString path = findFontFilePath(trimmedFamily, bold, italic);
    if (!path.isEmpty()) {
        if (!isSupportedFontExtension(path)) {
            std::cerr << "FontFileResolver: Skipping unsupported font container (e.g. .ttc) for '"
                      << trimmedFamily.toStdString() << "': " << path.toStdString() << std::endl;
            m_cache.insert(key, result);
            return result;
        }

        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            if (f.size() > 0 && f.size() <= kMaxFontBytes) {
                result.sourcePath = path;
                result.rawBytes = f.readAll();
                result.valid = !result.rawBytes.isEmpty();
            } else if (f.size() > kMaxFontBytes) {
                std::cerr << "FontFileResolver: Font file exceeds 5 MiB safety cap for '"
                          << trimmedFamily.toStdString() << "': " << path.toStdString() << std::endl;
            }
        }
    }

    m_cache.insert(key, result);
    return result;
}

QString FontFileResolver::findFontFilePath(const QString& family, bool bold, bool italic) const {
#if defined(Q_OS_LINUX)
    if (!FcInit()) {
        return {};
    }

    FcPattern* pat = FcPatternCreate();
    if (!pat) return {};

    const QByteArray famUtf8 = family.toUtf8();
    FcPatternAddString(pat, FC_FAMILY, reinterpret_cast<const FcChar8*>(famUtf8.constData()));
    FcPatternAddInteger(pat, FC_WEIGHT, bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
    FcPatternAddInteger(pat, FC_SLANT, italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);

    FcConfigSubstitute(nullptr, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);

    FcResult fcResult = FcResultNoMatch;
    FcPattern* match = FcFontMatch(nullptr, pat, &fcResult);
    QString resolvedPath;

    if (match && fcResult == FcResultMatch) {
        FcChar8* matchedFamilyRaw = nullptr;
        FcChar8* fileRaw = nullptr;
        QString matchedFamily;
        if (FcPatternGetString(match, FC_FAMILY, 0, &matchedFamilyRaw) == FcResultMatch && matchedFamilyRaw) {
            matchedFamily = QString::fromUtf8(reinterpret_cast<const char*>(matchedFamilyRaw));
        }
        if (FcPatternGetString(match, FC_FILE, 0, &fileRaw) == FcResultMatch && fileRaw) {
            const QString candidate = QString::fromUtf8(reinterpret_cast<const char*>(fileRaw));
            // Accept direct family match, alias match, or known generic fonts
            const bool isGenericAlias =
                family.compare(QLatin1String("Arial"), Qt::CaseInsensitive) == 0 ||
                family.compare(QLatin1String("Helvetica"), Qt::CaseInsensitive) == 0 ||
                family.compare(QLatin1String("Sans"), Qt::CaseInsensitive) == 0 ||
                family.compare(QLatin1String("Monospace"), Qt::CaseInsensitive) == 0;
            if (isGenericAlias ||
                matchedFamily.compare(family, Qt::CaseInsensitive) == 0 ||
                matchedFamily.contains(family, Qt::CaseInsensitive) ||
                family.contains(matchedFamily, Qt::CaseInsensitive)) {
                resolvedPath = candidate;
            }
        }
        FcPatternDestroy(match);
    }

    FcPatternDestroy(pat);
    return resolvedPath;

#elif defined(Q_OS_MACOS)
    CFStringRef cfFamily = CFStringCreateWithCString(
        kCFAllocatorDefault, family.toUtf8().constData(), kCFStringEncodingUTF8);
    if (!cfFamily) return {};

    CTFontSymbolicTraits traits = 0;
    if (bold) traits |= kCTFontTraitBold;
    if (italic) traits |= kCTFontTraitItalic;

    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontFamilyNameAttribute, cfFamily);

    if (traits != 0) {
        CFMutableDictionaryRef traitsDict = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        int32_t traitsInt = static_cast<int32_t>(traits);
        CFNumberRef traitsNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &traitsInt);
        CFDictionarySetValue(traitsDict, kCTFontSymbolicTrait, traitsNum);
        CFDictionarySetValue(attrs, kCTFontTraitsAttribute, traitsDict);
        CFRelease(traitsNum);
        CFRelease(traitsDict);
    }

    CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes(attrs);
    CTFontDescriptorRef matched = CTFontDescriptorCreateMatchingFontDescriptor(desc, nullptr);
    QString resolvedPath;

    if (matched) {
        CFURLRef url = static_cast<CFURLRef>(CTFontDescriptorCopyAttribute(matched, kCTFontURLAttribute));
        if (url) {
            CFStringRef pathStr = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
            if (pathStr) {
                char buf[4096];
                if (CFStringGetCString(pathStr, buf, sizeof(buf), kCFStringEncodingUTF8)) {
                    resolvedPath = QString::fromUtf8(buf);
                }
                CFRelease(pathStr);
            }
            CFRelease(url);
        }
        CFRelease(matched);
    }

    if (desc) CFRelease(desc);
    CFRelease(attrs);
    CFRelease(cfFamily);
    return resolvedPath;

#elif defined(Q_OS_WIN)
    using Microsoft::WRL::ComPtr;
    ComPtr<IDWriteFactory> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory.GetAddressOf())))) {
        return {};
    }

    ComPtr<IDWriteFontCollection> collection;
    if (FAILED(factory->GetSystemFontCollection(&collection))) {
        return {};
    }

    UINT32 familyIndex = 0;
    BOOL exists = FALSE;
    const std::wstring wFamily = family.toStdWString();
    if (FAILED(collection->FindFamilyName(wFamily.c_str(), &familyIndex, &exists)) || !exists) {
        return {};
    }

    ComPtr<IDWriteFontFamily> fontFamily;
    if (FAILED(collection->GetFontFamily(familyIndex, &fontFamily))) {
        return {};
    }

    ComPtr<IDWriteFont> font;
    if (FAILED(fontFamily->GetFirstMatchingFont(
            bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_REGULAR,
            DWRITE_FONT_STRETCH_NORMAL,
            italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
            &font))) {
        return {};
    }

    ComPtr<IDWriteFontFace> face;
    if (FAILED(font->CreateFontFace(&face))) {
        return {};
    }

    UINT32 fileCount = 0;
    if (FAILED(face->GetFiles(&fileCount, nullptr)) || fileCount == 0) {
        return {};
    }

    std::vector<IDWriteFontFile*> rawFiles(fileCount, nullptr);
    UINT32 fetchCount = fileCount;
    if (FAILED(face->GetFiles(&fetchCount, rawFiles.data())) || fetchCount == 0 || !rawFiles[0]) {
        for (IDWriteFontFile* f : rawFiles) {
            if (f) f->Release();
        }
        return {};
    }

    ComPtr<IDWriteFontFile> fontFile;
    fontFile.Attach(rawFiles[0]);
    for (size_t i = 1; i < rawFiles.size(); ++i) {
        if (rawFiles[i]) rawFiles[i]->Release();
    }

    const void* refKey = nullptr;
    UINT32 refKeySize = 0;
    if (FAILED(fontFile->GetReferenceKey(&refKey, &refKeySize))) {
        return {};
    }

    ComPtr<IDWriteFontFileLoader> loader;
    if (FAILED(fontFile->GetLoader(&loader))) {
        return {};
    }

    ComPtr<IDWriteLocalFontFileLoader> localLoader;
    if (FAILED(loader.As(&localLoader))) {
        return {};
    }

    UINT32 pathLen = 0;
    if (FAILED(localLoader->GetFilePathLengthFromKey(refKey, refKeySize, &pathLen)) || pathLen == 0) {
        return {};
    }

    std::wstring pathBuf(pathLen + 1, L'\0');
    if (FAILED(localLoader->GetFilePathFromKey(refKey, refKeySize, pathBuf.data(), pathLen + 1))) {
        return {};
    }

    return QString::fromStdWString(pathBuf.c_str());
#else
    Q_UNUSED(family);
    Q_UNUSED(bold);
    Q_UNUSED(italic);
    return {};
#endif
}
