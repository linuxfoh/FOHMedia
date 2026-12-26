#ifndef LIBRARY_H
#define LIBRARY_H

#include <QString>
#include <QStringList>

namespace Library {
    QString rootDir();
    QString showsDir();
    QString slidedecksDir();
    QString layoutsDir();
    QString mediaDir();

    QStringList listShowFiles();
    QStringList listSlidedeckFiles();

    QString getShowTitle(const QString& filename);
    QString getDeckTitle(const QString& filename);

    struct DeckMetadata {
        QString title;
        QString path;
        bool isImageDeck = false;
    };

    QList<QPair<QString, QString>> listShowsWithTitles();
    QList<QPair<QString, QString>> listDecksWithTitles();
    QList<DeckMetadata> listDecksWithMetadata();

    QString importShowFile(const QString& srcPath);
    QString importSlidedeckFile(const QString& srcPath);

    QStringList listLayoutFiles();
    QVariantMap getLayoutProperties(const QString& layoutName);
    void invalidateLayoutCache(const QString& layoutName = QString());
    quint64 layoutCacheGeneration();
    QString ensureDefaultImageLayout();

    void ensureDirectories();

    QString uniqueDestPath(const QString& dir, const QString& filename);
}

#endif // LIBRARY_H
