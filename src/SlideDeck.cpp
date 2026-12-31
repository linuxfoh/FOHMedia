#include "../inc/SlideDeck.h"
#include "../inc/Slide.h"
#include "../inc/Arrangement.h"
#include <QSignalBlocker>
#include <QStringView>

SlideDeck::SlideDeck(QObject* parent) : QObject(parent) {}

SlideDeck::SlideDeck(const QString& name, QObject* parent)
    : QObject(parent), m_name(name) {}

void SlideDeck::setName(const QString& name) {
    if (m_name != name) {
        m_name = name;
        emit nameChanged(m_name);
    }
}

void SlideDeck::copyFrom(SlideDeck* other) {
    if (!other || other == this) return;
    
    setName(other->name());
    m_components = other->components();
    m_componentOrder = other->componentOrder();
    m_metadata = other->metadata();
    m_defaultArrangementName = other->defaultArrangementName();
    m_globalBackgroundMedia = other->globalBackgroundMedia();
    m_globalBackgroundFitMode = other->globalBackgroundFitMode();
    m_sourceFile = other->sourceFile();
    
    qDeleteAll(m_arrangements);
    m_arrangements.clear();
    
    for (int i = 0; i < other->arrangementCount(); ++i) {
        Arrangement* oldArr = other->arrangementAt(i);
        Arrangement* newArr = new Arrangement(oldArr->name(), this);
        newArr->setSequence(oldArr->sequence());
        m_arrangements.append(newArr);
    }
    
    emit arrangementsChanged();
    emit activeArrangementChanged(m_activeArrangementName);
}

// ─── Components & Arrangements ─────────────────────────────────────────────

void SlideDeck::setComponents(const QMap<QString, QList<SlideData>>& components) {
    m_components = components;
    emit componentsChanged();
}

void SlideDeck::addComponent(const QString& name, const QList<SlideData>& slides) {
    m_components.insert(name, slides);
    emit componentsChanged();
}

void SlideDeck::addComponent(const QString& name, const QList<QStringList>& slideLines) {
    QList<SlideData> slides;
    for (const auto& lines : slideLines) {
        SlideData data;
        data.lines = lines;
        slides.append(data);
    }
    m_components.insert(name, slides);
}

QString SlideDeck::mapRenamedComponentName(const QString& existingName,
                                           const QString& oldBaseName,
                                           const QString& newBaseName) {
    const QStringView sv = QStringView(existingName).trimmed();
    const QStringView oldSv = QStringView(oldBaseName).trimmed();
    const QStringView newSv = QStringView(newBaseName).trimmed();
    if (sv.isEmpty() || oldSv.isEmpty() || newSv.isEmpty()) {
        return existingName;
    }

    if (sv.compare(oldSv, Qt::CaseInsensitive) == 0) {
        return newSv.toString();
    }

    qsizetype digitStart = sv.size();
    while (digitStart > 0 && sv[digitStart - 1].isDigit()) {
        --digitStart;
    }
    if (digitStart > 0 && digitStart < sv.size()) {
        qsizetype sepStart = digitStart;
        while (sepStart > 0 && sv[sepStart - 1].isSpace()) {
            --sepStart;
        }
        const QStringView basePart = sv.left(sepStart);
        if (!basePart.isEmpty() && basePart.compare(oldSv, Qt::CaseInsensitive) == 0) {
            return newSv.toString() + sv.mid(sepStart).toString();
        }
    }

    return existingName;
}

bool SlideDeck::usesComponentType(const QString& typeName) const {
    const QStringView target = QStringView(typeName).trimmed();
    if (target.isEmpty()) return false;

    auto matchesType = [&](const QString& candidate) -> bool {
        const QStringView sv = QStringView(candidate).trimmed();
        if (sv.compare(target, Qt::CaseInsensitive) == 0) return true;
        qsizetype digitStart = sv.size();
        while (digitStart > 0 && sv[digitStart - 1].isDigit()) {
            --digitStart;
        }
        if (digitStart > 0 && digitStart < sv.size()) {
            return sv.left(digitStart).trimmed().compare(target, Qt::CaseInsensitive) == 0;
        }
        return false;
    };

    for (auto it = m_components.constBegin(); it != m_components.constEnd(); ++it) {
        if (matchesType(it.key())) return true;
    }
    for (Arrangement* arr : m_arrangements) {
        for (const QString& s : arr->sequence()) {
            if (matchesType(s)) return true;
        }
    }
    return false;
}

bool SlideDeck::renameComponentType(const QString& oldTypeName, const QString& newTypeName) {
    const QString trimmedOld = oldTypeName.trimmed();
    const QString trimmedNew = newTypeName.trimmed();
    if (trimmedOld.isEmpty() || trimmedNew.isEmpty() || trimmedOld == trimmedNew) {
        return false;
    }

    auto slidesEqual = [](const QList<SlideData>& a, const QList<SlideData>& b) -> bool {
        if (a.size() != b.size()) return false;
        for (qsizetype i = 0; i < a.size(); ++i) {
            if (a[i].foregroundImage != b[i].foregroundImage) return false;
            if (a[i].lines.join(QLatin1Char('\n')) != b[i].lines.join(QLatin1Char('\n'))) return false;
        }
        return true;
    };

    QHash<QString, QString> acceptedRenames;
    QMap<QString, QList<SlideData>> updatedComponents;
    bool changed = false;

    // First pass: evaluate renames on m_components without silently clobbering a distinct target definition
    for (auto it = m_components.constBegin(); it != m_components.constEnd(); ++it) {
        const QString& key = it.key();
        const QString mapped = mapRenamedComponentName(key, trimmedOld, trimmedNew);
        if (mapped == key) {
            updatedComponents.insert(key, it.value());
            continue;
        }

        const bool targetPreExistedDistinct =
            (mapped != key) &&
            m_components.contains(mapped) &&
            (key.compare(mapped, Qt::CaseInsensitive) != 0);

        if (targetPreExistedDistinct && !slidesEqual(it.value(), m_components.value(mapped))) {
            // Keep conflicting definition untouched rather than overwriting different lyrics
            updatedComponents.insert(key, it.value());
            continue;
        }

        acceptedRenames.insert(key, mapped);
        if (!targetPreExistedDistinct) {
            updatedComponents.insert(mapped, it.value());
        }
        changed = true;
    }

    // Compute updated componentOrder
    QStringList updatedOrder;
    for (const QString& k : m_componentOrder) {
        const QString mapped = acceptedRenames.contains(k)
            ? acceptedRenames.value(k)
            : mapRenamedComponentName(k, trimmedOld, trimmedNew);
        const QString effective = (mapped != k && m_components.contains(k) && !acceptedRenames.contains(k))
            ? k
            : mapped;
        if (effective != k) {
            changed = true;
        }
        if (!updatedOrder.contains(effective)) {
            updatedOrder.append(effective);
        }
    }

    // Compute updated arrangement sequences BEFORE mutating m_components so conflict checks remain exact
    QList<QPair<Arrangement*, QStringList>> pendingArrUpdates;
    for (Arrangement* arr : m_arrangements) {
        QStringList seq = arr->sequence();
        bool arrChanged = false;
        for (QString& s : seq) {
            const QString mapped = acceptedRenames.contains(s)
                ? acceptedRenames.value(s)
                : mapRenamedComponentName(s, trimmedOld, trimmedNew);
            if (mapped != s && m_components.contains(s) && !acceptedRenames.contains(s)) {
                continue;
            }
            if (mapped != s) {
                s = mapped;
                arrChanged = true;
                changed = true;
            }
        }
        if (arrChanged) {
            pendingArrUpdates.append({arr, std::move(seq)});
        }
    }

    if (!changed) {
        return false;
    }

    // Commit components & order FIRST, update arrangement sequences with signals blocked, then emit ONCE
    m_componentOrder = std::move(updatedOrder);
    m_components = std::move(updatedComponents);
    for (auto& pair : pendingArrUpdates) {
        const QSignalBlocker blocker(pair.first);
        pair.first->setSequence(pair.second);
    }
    emit componentsChanged();
    return true;
}

QStringList SlideDeck::componentNames() const {
    QStringList result;

    for (const QString& name : m_componentOrder) {
        if (m_components.contains(name) && !result.contains(name)) {
            result.append(name);
        }
    }

    for (auto it = m_components.constBegin(); it != m_components.constEnd(); ++it) {
        if (!result.contains(it.key())) {
            result.append(it.key());
        }
    }

    for (Arrangement* arr : m_arrangements) {
        for (const QString& name : arr->sequence()) {
            if (!result.contains(name)) {
                result.append(name);
            }
        }
    }

    return result;
}
Arrangement* SlideDeck::arrangementAt(int index) const {
    if (index < 0 || index >= m_arrangements.size()) return nullptr;
    return m_arrangements[index];
}

Arrangement* SlideDeck::arrangement(const QString& name) const {
    for (auto* arr : m_arrangements) {
        if (arr->name() == name)
            return arr;
    }
    return nullptr;
}

QStringList SlideDeck::arrangementNames() const {
    QStringList names;
    for (auto* arr : m_arrangements) {
        names << arr->name();
    }
    return names;
}

Arrangement* SlideDeck::appendArrangement(const QString& name) {
    auto* arr = new Arrangement(name.isEmpty() ? QStringLiteral("New Arrangement") : name, this);
    m_arrangements.append(arr);
    emit arrangementsChanged();
    return arr;
}

void SlideDeck::cloneArrangement(const QString& sourceName, const QString& newName) {
    if (sourceName.isEmpty() || newName.isEmpty()) return;
    Arrangement* source = arrangement(sourceName);
    if (!source) return;
    Arrangement* newArr = appendArrangement(newName);
    newArr->setSequence(source->sequence());
}

void SlideDeck::renameArrangement(const QString& oldName, const QString& newName) {
    if (oldName == newName || newName.isEmpty()) return;
    Arrangement* arr = arrangement(oldName);
    if (!arr) return;
    
    // Do not rename if an arrangement with the new name already exists
    if (arrangement(newName)) return;
    
    arr->setName(newName);
    
    if (m_activeArrangementName == oldName) {
        m_activeArrangementName = newName;
        emit activeArrangementChanged(newName);
    }
    if (m_defaultArrangementName == oldName) {
        m_defaultArrangementName = newName;
        emit defaultArrangementChanged(newName);
    }
    emit arrangementsChanged();
}

void SlideDeck::removeArrangement(int index) {
    if (index < 0 || index >= m_arrangements.size()) return;
    Arrangement* arr = m_arrangements.takeAt(index);
    emit arrangementsChanged();
    delete arr;
}

void SlideDeck::setActiveArrangement(const QString& name) {
    if (m_activeArrangementName != name) {
        m_activeArrangementName = name;
        emit activeArrangementChanged(m_activeArrangementName);
    }
}

void SlideDeck::setDefaultArrangement(const QString& name) {
    if (m_defaultArrangementName != name) {
        m_defaultArrangementName = name;
        emit defaultArrangementChanged(m_defaultArrangementName);
    }
}

void SlideDeck::setGlobalBackgroundMedia(const QString& mediaPath) {
    if (m_globalBackgroundMedia != mediaPath) {
        m_globalBackgroundMedia = mediaPath;
        emit globalBackgroundMediaChanged(m_globalBackgroundMedia);
    }
}

void SlideDeck::setGlobalBackgroundFitMode(const QString& mode) {
    const QString normalized = (mode.trimmed().compare(QLatin1String("fit"), Qt::CaseInsensitive) == 0)
        ? QStringLiteral("fit")
        : QStringLiteral("fill");
    if (m_globalBackgroundFitMode != normalized) {
        m_globalBackgroundFitMode = normalized;
        emit globalBackgroundFitModeChanged(m_globalBackgroundFitMode);
    }
}
