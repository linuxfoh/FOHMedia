#pragma once

#include <QColor>
#include <QHash>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <functional>

class QTextDocument;

class LyricsSyntaxHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    using ColorResolver = std::function<QColor(const QString& name, const QColor& fallback)>;

    enum BlockState {
        StateNoComponent = 0,
        StateAfterHeader = 1,
        StateInComponentEven = 2,
        StateInComponentEvenBreak = 3,
        StateInComponentOdd = 4,
        StateInComponentOddBreak = 5,
        StateInDuplicate = 6
    };

    explicit LyricsSyntaxHighlighter(QObject* parent = nullptr);
    explicit LyricsSyntaxHighlighter(QTextDocument* document);
    ~LyricsSyntaxHighlighter() override = default;

    void setColorResolver(ColorResolver resolver, bool rehighlightNow = true);

    // Public helpers for dark-mode contrast normalization
    static QColor adaptColorForDarkMode(const QColor& rawColor);
    static QColor tagBackgroundForDarkMode(const QColor& adaptedForeground);

protected:
    void highlightBlock(const QString& text) override;

private:
    void rebuildComponentIndexIfNeeded(const QTextBlock& currentBlock, const QString& currentText);
    void highlightLyricLine(const QString& text, const QTextCharFormat& baseFormat);

    ColorResolver m_colorResolver;

    int m_cachedRevision = -1;
    int m_cachedBlockCount = -1;
    QHash<int, QString> m_headerBlockNames;
    QHash<QString, int> m_firstBlockForComponent;
    QSet<int> m_duplicateHeaderBlocks;
    QSet<int> m_pendingRehighlightBlocks;
    bool m_rehighlightPending = false;
};
