#include "../inc/Show.h"
#include "../inc/SlideDeck.h"
#include "../inc/ShowViewModel.h"

namespace {
QString normalizeLayoutName(QString name) {
    name = name.trimmed();
    if (name.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive) ||
        name.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        name.chop(5);
    }
    return name;
}

bool isDeckImageDeck(const SlideDeck* deck) {
    if (!deck) return false;
    const auto comps = deck->components();
    if (comps.contains(QStringLiteral("Images"))) return true;
    for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
        for (const auto& s : it.value()) {
            if (!s.foregroundImage.isEmpty()) return true;
        }
    }
    return false;
}
} // namespace

QMap<QString, QString> Show::defaultDisplayLayoutsForDeck(const SlideDeck* deck) {
    QMap<QString, QString> result;
    if (deck) {
        // Migrate any legacy per-slide layouts when loading older .fohd files into a legacy .fohs
        const auto comps = deck->components();
        QStringList searchOrder = deck->componentOrder();
        for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
            if (!searchOrder.contains(it.key())) {
                searchOrder.append(it.key());
            }
        }
        for (const QString& compName : searchOrder) {
            const auto& slides = comps.value(compName);
            if (!slides.isEmpty() && !slides.first().layouts.isEmpty()) {
                for (auto it = slides.first().layouts.constBegin(); it != slides.first().layouts.constEnd(); ++it) {
                    const QString clean = normalizeLayoutName(it.value());
                    if (!it.key().trimmed().isEmpty() && !clean.isEmpty()) {
                        result.insert(it.key().trimmed(), clean);
                    }
                }
                break;
            }
        }
    }

    if (!result.contains(QStringLiteral("Audience")) || result.value(QStringLiteral("Audience")).isEmpty()) {
        result.insert(QStringLiteral("Audience"),
                      isDeckImageDeck(deck) ? QStringLiteral("ImageDefault") : QStringLiteral("Default"));
    }
    if (!result.contains(QStringLiteral("Stage")) || result.value(QStringLiteral("Stage")).isEmpty()) {
        result.insert(QStringLiteral("Stage"), QStringLiteral("StageDefault"));
    }
    return result;
}

Show::Show(QObject* parent)
    : QAbstractListModel(parent)
{
}

Show::Show(const QString& name, QObject* parent)
    : QAbstractListModel(parent)
    , m_name(name)
{
}

int Show::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_decks.size());
}

QVariant Show::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_decks.size())
        return {};

    SlideDeck* deck = m_decks[index.row()];
    if (!deck) return {};

    switch (role) {
        case DeckNameRole:
            return deck->name();
        case IsActiveRole: {
            if (auto* svm = qobject_cast<ShowViewModel*>(parent())) {
                int flatIdx = svm->flatIndexForShowDeck(const_cast<Show*>(this), index.row());
                return (flatIdx == svm->activeIndex());
            }
            return false;
        }
        case HasBackgroundVideoRole:
            return !deck->globalBackgroundMedia().isEmpty();
        case FlatIndexRole: {
            if (auto* svm = qobject_cast<ShowViewModel*>(parent())) {
                return svm->flatIndexForShowDeck(const_cast<Show*>(this), index.row());
            }
            return index.row();
        }
        case DeckIndexRole:
            return index.row();
        case ShowNameRole:
            return m_name;
        default:
            return {};
    }
}

QHash<int, QByteArray> Show::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[DeckNameRole] = "deckName";
    roles[IsActiveRole] = "isActive";
    roles[HasBackgroundVideoRole] = "hasBackgroundVideo";
    roles[FlatIndexRole] = "flatIndex";
    roles[DeckIndexRole] = "deckIndex";
    roles[ShowNameRole] = "showName";
    return roles;
}

void Show::notifyActiveChanged() {
    if (!m_decks.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_decks.size()) - 1, 0), {IsActiveRole, FlatIndexRole});
    }
}

void Show::notifyDeckActiveChanged(int deckIndex) {
    if (deckIndex >= 0 && deckIndex < m_decks.size()) {
        const QModelIndex idx = index(deckIndex, 0);
        emit dataChanged(idx, idx, {IsActiveRole});
    }
}

// ─── Name ───────────────────────────────────────────────────────────────────

void Show::setName(const QString& name) {
    if (m_name != name) {
        m_name = name;
        emit nameChanged(m_name);
        if (!m_decks.isEmpty()) {
            emit dataChanged(index(0, 0), index(static_cast<int>(m_decks.size()) - 1, 0), {ShowNameRole});
        }
    }
}

// ─── Deck Access ────────────────────────────────────────────────────────────

SlideDeck* Show::deckAt(int index) const {
    if (index < 0 || index >= m_decks.size())
        return nullptr;
    return m_decks[index];
}

// ─── Add / Insert ───────────────────────────────────────────────────────────

SlideDeck* Show::appendDeck() {
    return appendDeck(QStringLiteral("Untitled Deck"));
}

void Show::addDeck(SlideDeck* deck) {
    if (!deck) return;
    int idx = static_cast<int>(m_decks.size());
    beginInsertRows(QModelIndex(), idx, idx);
    emit deckAboutToBeAdded(idx);
    deck->setParent(this);
    m_decks.append(deck);
    m_deckDisplayLayouts.append(defaultDisplayLayoutsForDeck(deck));
    m_deckSlideCardLayouts.append(QString());
    endInsertRows();
    emit deckAdded(idx);
    emit deckCountChanged();
}

SlideDeck* Show::appendDeck(const QString& name) {
    int idx = static_cast<int>(m_decks.size());
    beginInsertRows(QModelIndex(), idx, idx);
    emit deckAboutToBeAdded(idx);
    auto* deck = name.isEmpty()
        ? new SlideDeck(this)
        : new SlideDeck(name, this);

    m_decks.append(deck);
    m_deckDisplayLayouts.append(defaultDisplayLayoutsForDeck(deck));
    m_deckSlideCardLayouts.append(QString());
    endInsertRows();
    emit deckAdded(idx);
    emit deckCountChanged();
    return deck;
}

SlideDeck* Show::insertDeck(int index, const QString& name) {
    index = qBound(0, index, static_cast<int>(m_decks.size()));

    beginInsertRows(QModelIndex(), index, index);
    emit deckAboutToBeAdded(index);
    auto* deck = name.isEmpty()
        ? new SlideDeck(this)
        : new SlideDeck(name, this);

    m_decks.insert(index, deck);
    m_deckDisplayLayouts.insert(index, defaultDisplayLayoutsForDeck(deck));
    m_deckSlideCardLayouts.insert(index, QString());
    endInsertRows();
    emit deckAdded(index);
    emit deckCountChanged();
    return deck;
}

// ─── Remove ─────────────────────────────────────────────────────────────────

void Show::removeDeck(int index) {
    if (index < 0 || index >= m_decks.size())
        return;

    beginRemoveRows(QModelIndex(), index, index);
    emit deckAboutToBeRemoved(index);
    SlideDeck* deck = m_decks.takeAt(index);
    if (index < m_deckDisplayLayouts.size()) {
        m_deckDisplayLayouts.removeAt(index);
    }
    if (index < m_deckSlideCardLayouts.size()) {
        m_deckSlideCardLayouts.removeAt(index);
    }
    endRemoveRows();
    emit deckRemoved(index);
    emit deckCountChanged();
    delete deck;
}

// ─── Reorder ────────────────────────────────────────────────────────────────

void Show::moveDeck(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_decks.size())
        return;
    toIndex = qBound(0, toIndex, static_cast<int>(m_decks.size()) - 1);
    if (fromIndex == toIndex)
        return;

    int dest = (toIndex > fromIndex) ? toIndex + 1 : toIndex;
    beginMoveRows(QModelIndex(), fromIndex, fromIndex, QModelIndex(), dest);
    emit deckAboutToBeMoved(fromIndex, toIndex);
    m_decks.move(fromIndex, toIndex);
    if (fromIndex < m_deckDisplayLayouts.size() && toIndex < m_deckDisplayLayouts.size()) {
        m_deckDisplayLayouts.move(fromIndex, toIndex);
    }
    while (m_deckSlideCardLayouts.size() < m_decks.size()) {
        m_deckSlideCardLayouts.append(QString());
    }
    if (fromIndex < m_deckSlideCardLayouts.size() && toIndex < m_deckSlideCardLayouts.size()) {
        m_deckSlideCardLayouts.move(fromIndex, toIndex);
    }
    endMoveRows();
    emit deckMoved(fromIndex, toIndex);
}

// ─── Replace ────────────────────────────────────────────────────────────────

void Show::replaceDeck(int index, SlideDeck* newDeck) {
    if (index >= 0 && index < m_decks.size() && newDeck) {
        SlideDeck* oldDeck = m_decks[index];
        m_decks[index] = newDeck;
        newDeck->setParent(this);
        while (m_deckDisplayLayouts.size() <= index) {
            m_deckDisplayLayouts.append(defaultDisplayLayoutsForDeck(newDeck));
        }
        while (m_deckSlideCardLayouts.size() <= index) {
            m_deckSlideCardLayouts.append(QString());
        }
        oldDeck->deleteLater();
        emit deckReplaced(index);
        emit dataChanged(this->index(index, 0), this->index(index, 0));
    }
}

QMap<QString, QString> Show::deckDisplayLayouts(int index) const {
    if (index >= 0 && index < m_deckDisplayLayouts.size()) {
        return m_deckDisplayLayouts.at(index);
    }
    return defaultDisplayLayoutsForDeck(deckAt(index));
}

void Show::setDeckDisplayLayouts(int index, const QMap<QString, QString>& layouts) {
    if (index < 0 || index >= m_decks.size()) return;
    while (m_deckDisplayLayouts.size() <= index) {
        m_deckDisplayLayouts.append(defaultDisplayLayoutsForDeck(deckAt(index)));
    }
    QMap<QString, QString> normalized;
    for (auto it = layouts.constBegin(); it != layouts.constEnd(); ++it) {
        const QString key = it.key().trimmed();
        const QString val = normalizeLayoutName(it.value());
        if (!key.isEmpty() && !val.isEmpty()) {
            normalized.insert(key, val);
        }
    }
    const QMap<QString, QString> defaults = defaultDisplayLayoutsForDeck(deckAt(index));
    if (!normalized.contains(QStringLiteral("Audience"))) {
        normalized.insert(QStringLiteral("Audience"), defaults.value(QStringLiteral("Audience"), QStringLiteral("Default")));
    }
    if (!normalized.contains(QStringLiteral("Stage"))) {
        normalized.insert(QStringLiteral("Stage"), defaults.value(QStringLiteral("Stage"), QStringLiteral("StageDefault")));
    }
    if (m_deckDisplayLayouts[index] != normalized) {
        m_deckDisplayLayouts[index] = normalized;
        emit deckDisplayLayoutsChanged(index);
    }
}

QString Show::deckLayoutForScreen(int index, const QString& screenName) const {
    if (index >= 0 && index < m_deckDisplayLayouts.size()) {
        const QMap<QString, QString>& map = m_deckDisplayLayouts.at(index);
        auto it = map.constFind(screenName);
        if (it != map.constEnd()) {
            return it.value();
        }
        for (auto cit = map.constBegin(); cit != map.constEnd(); ++cit) {
            if (cit.key().compare(screenName, Qt::CaseInsensitive) == 0) {
                return cit.value();
            }
        }
        return {};
    }
    const QMap<QString, QString> map = defaultDisplayLayoutsForDeck(deckAt(index));
    auto it = map.constFind(screenName);
    if (it != map.constEnd()) {
        return it.value();
    }
    for (auto cit = map.constBegin(); cit != map.constEnd(); ++cit) {
        if (cit.key().compare(screenName, Qt::CaseInsensitive) == 0) {
            return cit.value();
        }
    }
    return {};
}

void Show::setDeckLayoutForScreen(int index, const QString& screenName, const QString& layoutName) {
    if (index < 0 || index >= m_decks.size()) return;
    const QString key = screenName.trimmed();
    const QString clean = normalizeLayoutName(layoutName);
    if (key.isEmpty() || clean.isEmpty()) return;

    while (m_deckDisplayLayouts.size() <= index) {
        m_deckDisplayLayouts.append(defaultDisplayLayoutsForDeck(deckAt(index)));
    }
    if (m_deckDisplayLayouts[index].value(key) != clean) {
        m_deckDisplayLayouts[index].insert(key, clean);
        emit deckDisplayLayoutsChanged(index);
    }
}

void Show::removeDeckLayoutForScreen(int index, const QString& screenName) {
    if (index < 0 || index >= m_deckDisplayLayouts.size()) return;
    if (screenName.compare(QLatin1String("Audience"), Qt::CaseInsensitive) == 0 ||
        screenName.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0) {
        return;
    }
    if (m_deckDisplayLayouts[index].remove(screenName.trimmed()) > 0) {
        emit deckDisplayLayoutsChanged(index);
    }
}

QString Show::deckSlideCardLayout(int index) const {
    if (index >= 0 && index < m_deckSlideCardLayouts.size()) {
        return m_deckSlideCardLayouts.at(index);
    }
    return {};
}

void Show::setDeckSlideCardLayout(int index, const QString& layoutName) {
    if (index < 0 || index >= m_decks.size()) return;
    while (m_deckSlideCardLayouts.size() <= index) {
        m_deckSlideCardLayouts.append(QString());
    }
    QString clean = normalizeLayoutName(layoutName);
    if (clean.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0 ||
        clean.compare(QLatin1String("Background Only"), Qt::CaseInsensitive) == 0) {
        clean.clear();
    }
    if (m_deckSlideCardLayouts[index] != clean) {
        m_deckSlideCardLayouts[index] = clean;
        emit deckDisplayLayoutsChanged(index);
    }
}

void Show::setDefaultTransitionType(const QString& type) {
    if (m_defaultTransitionType != type) {
        m_defaultTransitionType = type;
        emit defaultTransitionTypeChanged(m_defaultTransitionType);
    }
}

void Show::setDefaultTransitionDurationMs(int duration) {
    if (m_defaultTransitionDurationMs != duration) {
        m_defaultTransitionDurationMs = duration;
        emit defaultTransitionDurationMsChanged(m_defaultTransitionDurationMs);
    }
}

void Show::setServiceDate(const QDate& date) {
    if (m_serviceDate != date) {
        m_serviceDate = date;
        emit serviceDateChanged(m_serviceDate);
    }
}

void Show::setLeaderName(const QString& leaderName) {
    if (m_leaderName != leaderName) {
        m_leaderName = leaderName;
        emit leaderNameChanged(m_leaderName);
    }
}
