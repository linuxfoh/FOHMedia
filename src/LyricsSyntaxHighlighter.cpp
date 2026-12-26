#include "../inc/LyricsSyntaxHighlighter.h"

#include <QFont>
#include <QMetaObject>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QtGlobal>

namespace {
const QColor kDefaultTagAccent(0xF5, 0xA6, 0x23);        // Warm amber (#F5A623)
const QColor kAchromaticTagColor(0xA0, 0xA8, 0xB4);      // Cool slate (#A0A8B4) for black/neutral tags
const QColor kLyricEvenSlideColor(0xEA, 0xEC, 0xEF);     // Crisp off-white (#EAECEF)
const QColor kLyricOddSlideColor(0xC5, 0xD0, 0xDF);      // Subtle silver-blue (#C5D0DF)
const QColor kParentheticalColor(0x8B, 0xB8, 0xE8);      // Soft cool blue (#8BB8E8)
const QColor kParentheticalDelimColor(0x6E, 0x99, 0xC7); // Slightly softer paren delimiter
const QColor kPunctuationColor(0xD1, 0x9A, 0x66);        // Muted amber (#D19A66)
const QColor kOrphanTextColor(0x8E, 0x86, 0x7B);         // Dim warm gray (#8E867B)
const QColor kDuplicateHeaderColor(0xFF, 0x6B, 0x6B);    // Coral red (#FF6B6B)
const QColor kDuplicateHeaderBg(0xFF, 0x6B, 0x6B, 40);   // Subtle crimson tint
const QColor kDuplicateBodyColor(0x7E, 0x6B, 0x70);      // Muted rose-gray (#7E6B70)
const QColor kMalformedTagColor(0xFF, 0xAB, 0x40);       // Warning orange (#FFAB40)
const QColor kMalformedTagBg(0xFF, 0xAB, 0x40, 32);      // Subtle warning tint
const QColor kBlankLineEvenColor(0x7C, 0x8B, 0xA1);      // Muted cool slate for even-slide ~ marker
const QColor kBlankLineOddColor(0x64, 0x78, 0x94);       // Slightly cooler slate-blue for odd-slide ~ marker
const QColor kBlankLineMarkerBg(0x7C, 0x8B, 0xA1, 28);   // Subtle badge tint behind ~ marker
} // namespace

LyricsSyntaxHighlighter::LyricsSyntaxHighlighter(QObject* parent)
    : QSyntaxHighlighter(parent) {}

LyricsSyntaxHighlighter::LyricsSyntaxHighlighter(QTextDocument* document)
    : QSyntaxHighlighter(document) {}

void LyricsSyntaxHighlighter::setColorResolver(ColorResolver resolver, bool rehighlightNow) {
    m_colorResolver = std::move(resolver);
    if (rehighlightNow && document()) {
        rehighlight();
    }
}

QColor LyricsSyntaxHighlighter::adaptColorForDarkMode(const QColor& rawColor) {
    if (!rawColor.isValid()) {
        return kDefaultTagAccent;
    }

    float h = 0.0f;
    float s = 0.0f;
    float l = 0.0f;
    float a = 1.0f;
    rawColor.getHslF(&h, &s, &l, &a);

    // Near-achromatic / black colors (e.g., [PassThrough], [Blank])
    if (h < 0.0f || s < 0.08f) {
        if (l < 0.35f) {
            return kAchromaticTagColor;
        }
        const float neutralL = qBound(0.65f, l, 0.82f);
        return QColor::fromHslF(0.0f, 0.0f, neutralL, 1.0f);
    }

    const float adaptedS = qBound(0.35f, s, 0.86f);
    // Blues and purples have lower perceived luminance on dark backgrounds, so lift slightly higher
    const float minLightness = (h >= 0.55f && h <= 0.82f) ? 0.68f : 0.64f;
    const float adaptedL = qBound(minLightness, l, 0.78f);

    return QColor::fromHslF(h, adaptedS, adaptedL, 1.0f);
}

QColor LyricsSyntaxHighlighter::tagBackgroundForDarkMode(const QColor& adaptedForeground) {
    QColor bg = adaptedForeground.isValid() ? adaptedForeground : kDefaultTagAccent;
    bg.setAlpha(34);
    return bg;
}

void LyricsSyntaxHighlighter::rebuildComponentIndexIfNeeded(const QTextBlock& block, const QString& text) {
    QTextDocument* doc = document();
    if (!doc) {
        return;
    }

    const int rev = doc->revision();
    if (rev == m_cachedRevision) {
        return;
    }

    const int blockCount = doc->blockCount();
    const int curBlockNum = block.blockNumber();
    const QString curTrimmed = text.trimmed();
    const bool curIsHeader = (curTrimmed.size() >= 2 &&
                              curTrimmed.startsWith(QLatin1Char('[')) &&
                              curTrimmed.endsWith(QLatin1Char(']')));

    // Fast O(1) path: typing normal lyric text inside an existing non-header line when line count didn't change
    if (m_cachedRevision != -1 &&
        blockCount == m_cachedBlockCount &&
        !curIsHeader &&
        !m_headerBlockNames.contains(curBlockNum)) {
        m_cachedRevision = rev;
        return;
    }

    QHash<int, QString> newHeaderBlockNames;
    QHash<QString, int> newFirstBlock;
    QSet<int> newDuplicateBlocks;

    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QString trimmed = b.text().trimmed();
        if (trimmed.size() >= 2 && trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            const QString rawComp = trimmed.mid(1, trimmed.size() - 2);
            if (!rawComp.trimmed().isEmpty()) {
                const int blockNum = b.blockNumber();
                newHeaderBlockNames.insert(blockNum, rawComp);
                if (!newFirstBlock.contains(rawComp)) {
                    newFirstBlock.insert(rawComp, blockNum);
                } else {
                    newDuplicateBlocks.insert(blockNum);
                }
            }
        }
    }

    QSet<int> affectedBlocks;
    if (m_cachedRevision != -1 && newDuplicateBlocks != m_duplicateHeaderBlocks) {
        // Only rehighlight headers whose duplicate status actually flipped (Qt propagates state down each section)
        for (int bn : m_duplicateHeaderBlocks) {
            if (!newDuplicateBlocks.contains(bn)) affectedBlocks.insert(bn);
        }
        for (int bn : newDuplicateBlocks) {
            if (!m_duplicateHeaderBlocks.contains(bn)) affectedBlocks.insert(bn);
        }
    }

    m_cachedRevision = rev;
    m_cachedBlockCount = blockCount;
    m_headerBlockNames = std::move(newHeaderBlockNames);
    m_firstBlockForComponent = std::move(newFirstBlock);
    m_duplicateHeaderBlocks = std::move(newDuplicateBlocks);

    if (!affectedBlocks.isEmpty()) {
        m_pendingRehighlightBlocks.unite(affectedBlocks);
        if (!m_rehighlightPending) {
            m_rehighlightPending = true;
            QMetaObject::invokeMethod(
                this,
                [this]() {
                    m_rehighlightPending = false;
                    QTextDocument* d = document();
                    if (!d) {
                        m_pendingRehighlightBlocks.clear();
                        return;
                    }
                    const QSet<int> toUpdate = std::move(m_pendingRehighlightBlocks);
                    m_pendingRehighlightBlocks.clear();
                    for (int bn : toUpdate) {
                        const QTextBlock target = d->findBlockByNumber(bn);
                        if (target.isValid()) {
                            rehighlightBlock(target);
                        }
                    }
                },
                Qt::QueuedConnection);
        }
    }
}

void LyricsSyntaxHighlighter::highlightLyricLine(const QString& text, const QTextCharFormat& baseFormat) {
    const int fullLen = static_cast<int>(text.size());
    setFormat(0, fullLen, baseFormat);

    // Highlight cleanable punctuation (matches Clean Lyrics button regex, excluding apostrophes)
    static const QRegularExpression kPunctRegex(
        QStringLiteral("[!\"#$%&()*+,\\-./:;<=>?@\\[\\\\\\]^_`{|}~\u201C\u201D\u2026\u00AB\u00BB]+"));
    QTextCharFormat punctFormat = baseFormat;
    punctFormat.setForeground(kPunctuationColor);

    auto punctIt = kPunctRegex.globalMatch(text);
    while (punctIt.hasNext()) {
        const QRegularExpressionMatch m = punctIt.next();
        setFormat(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), punctFormat);
    }

    // Highlight parenthetical cues / backing vocals like (Oh yeah) or (2x)
    static const QRegularExpression kParenRegex(QStringLiteral("\\([^()]*\\)"));
    QTextCharFormat parenContentFormat = baseFormat;
    parenContentFormat.setForeground(kParentheticalColor);
    parenContentFormat.setFontItalic(true);

    QTextCharFormat parenDelimFormat = parenContentFormat;
    parenDelimFormat.setForeground(kParentheticalDelimColor);

    auto parenIt = kParenRegex.globalMatch(text);
    while (parenIt.hasNext()) {
        const QRegularExpressionMatch m = parenIt.next();
        const int start = static_cast<int>(m.capturedStart());
        const int len = static_cast<int>(m.capturedLength());
        if (len >= 2) {
            setFormat(start, 1, parenDelimFormat);
            if (len > 2) {
                setFormat(start + 1, len - 2, parenContentFormat);
            }
            setFormat(start + len - 1, 1, parenDelimFormat);
        }
    }
}

void LyricsSyntaxHighlighter::highlightBlock(const QString& text) {
    rebuildComponentIndexIfNeeded(currentBlock(), text);

    const int rawPrevState = previousBlockState();
    const int prevState = (rawPrevState < 0) ? StateNoComponent : rawPrevState;

    const QString trimmed = text.trimmed();

    // 1. Blank / whitespace-only line
    if (trimmed.isEmpty()) {
        switch (prevState) {
        case StateInComponentEven:
        case StateInComponentEvenBreak:
            setCurrentBlockState(StateInComponentEvenBreak);
            break;
        case StateInComponentOdd:
        case StateInComponentOddBreak:
            setCurrentBlockState(StateInComponentOddBreak);
            break;
        default:
            setCurrentBlockState(prevState);
            break;
        }
        return;
    }

    const qsizetype firstNonSpace = text.indexOf(trimmed);
    const int trimStart = static_cast<int>(firstNonSpace >= 0 ? firstNonSpace : 0);
    const int trimLen = static_cast<int>(trimmed.size());

    // 2. Bracketed component header line: [...]
    if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
        const QString rawComp = trimmed.mid(1, trimmed.size() - 2);

        // Empty tag like [] or [   ] -> breaks component attachment in parser
        if (rawComp.trimmed().isEmpty()) {
            QTextCharFormat emptyTagFmt;
            emptyTagFmt.setForeground(kDuplicateHeaderColor);
            emptyTagFmt.setBackground(kDuplicateHeaderBg);
            emptyTagFmt.setFontWeight(QFont::Bold);
            emptyTagFmt.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            emptyTagFmt.setUnderlineColor(kDuplicateHeaderColor);
            setFormat(trimStart, trimLen, emptyTagFmt);
            setCurrentBlockState(StateNoComponent);
            return;
        }

        const int blockNum = currentBlock().blockNumber();
        const bool isDuplicate = m_duplicateHeaderBlocks.contains(blockNum);

        if (isDuplicate) {
            QTextCharFormat dupFmt;
            dupFmt.setForeground(kDuplicateHeaderColor);
            dupFmt.setBackground(kDuplicateHeaderBg);
            dupFmt.setFontWeight(QFont::Bold);
            dupFmt.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            dupFmt.setUnderlineColor(kDuplicateHeaderColor);
            setFormat(trimStart, trimLen, dupFmt);
            setCurrentBlockState(StateInDuplicate);
            return;
        }

        QColor resolvedColor = kDefaultTagAccent;
        if (m_colorResolver) {
            resolvedColor = m_colorResolver(rawComp, kDefaultTagAccent);
        }
        const QColor tagFg = adaptColorForDarkMode(resolvedColor);
        const QColor tagBg = tagBackgroundForDarkMode(tagFg);

        QColor bracketFg = tagFg;
        bracketFg.setAlpha(180);

        QTextCharFormat bracketFmt;
        bracketFmt.setForeground(bracketFg);
        bracketFmt.setBackground(tagBg);
        bracketFmt.setFontWeight(QFont::Bold);

        QTextCharFormat nameFmt;
        nameFmt.setForeground(tagFg);
        nameFmt.setBackground(tagBg);
        nameFmt.setFontWeight(QFont::Bold);

        setFormat(trimStart, 1, bracketFmt);
        if (trimLen > 2) {
            setFormat(trimStart + 1, trimLen - 2, nameFmt);
        }
        setFormat(trimStart + trimLen - 1, 1, bracketFmt);

        setCurrentBlockState(StateAfterHeader);
        return;
    }

    // 3. Malformed / unclosed tag line (e.g., "[Verse 1" or "[Chorus" missing closing "]")
    if (trimmed.startsWith(QLatin1Char('[')) && !trimmed.contains(QLatin1Char(']'))) {
        QTextCharFormat warnFmt;
        warnFmt.setForeground(kMalformedTagColor);
        warnFmt.setBackground(kMalformedTagBg);
        warnFmt.setFontWeight(QFont::Bold);
        warnFmt.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        warnFmt.setUnderlineColor(kMalformedTagColor);
        setFormat(trimStart, trimLen, warnFmt);

        // Treat subsequent lines as unattached/warning until the next valid [Component] header
        setCurrentBlockState(StateNoComponent);
        return;
    }

    // 4. Lines inside a duplicate component section (ignored by parser)
    if (prevState == StateInDuplicate) {
        QTextCharFormat dupBodyFmt;
        dupBodyFmt.setForeground(kDuplicateBodyColor);
        dupBodyFmt.setFontItalic(true);
        setFormat(0, static_cast<int>(text.size()), dupBodyFmt);
        setCurrentBlockState(StateInDuplicate);
        return;
    }

    // 5. Orphaned lines before any component header (ignored on save)
    if (prevState == StateNoComponent) {
        QTextCharFormat orphanFmt;
        orphanFmt.setForeground(kOrphanTextColor);
        orphanFmt.setFontItalic(true);
        setFormat(0, static_cast<int>(text.size()), orphanFmt);
        setCurrentBlockState(StateNoComponent);
        return;
    }

    // 6. Regular lyric line (or standalone '~' intentional blank-line marker) inside a valid component
    int nextState = StateInComponentEven;
    if (prevState == StateAfterHeader || prevState == StateInComponentEven || prevState == StateInComponentOddBreak) {
        nextState = StateInComponentEven;
    } else if (prevState == StateInComponentEvenBreak || prevState == StateInComponentOdd) {
        nextState = StateInComponentOdd;
    }

    if (trimmed == QLatin1String("~")) {
        QTextCharFormat blankMarkerFmt;
        blankMarkerFmt.setForeground(nextState == StateInComponentEven ? kBlankLineEvenColor : kBlankLineOddColor);
        blankMarkerFmt.setBackground(kBlankLineMarkerBg);
        blankMarkerFmt.setFontWeight(QFont::Bold);
        setFormat(trimStart, trimLen, blankMarkerFmt);
        setCurrentBlockState(nextState);
        return;
    }

    QTextCharFormat lyricFmt;
    lyricFmt.setForeground(nextState == StateInComponentEven ? kLyricEvenSlideColor : kLyricOddSlideColor);
    highlightLyricLine(text, lyricFmt);
    setCurrentBlockState(nextState);
}
