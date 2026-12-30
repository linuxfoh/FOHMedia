#include <QRegularExpression>
#include <QUrl>
#include <QImageReader>
#include <QDir>
#include <QFileInfo>
#include "../inc/SlideDeckViewModel.h"
#include "../inc/SlideDeck.h"
#include "../inc/Slide.h"
#include "../inc/Library.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include "../inc/Arrangement.h"
#include "../inc/Show.h"
#include "../inc/ShowSerializer.h"
#include "../inc/ScreenModel.h"
#include "../inc/SettingsManager.h"
#include <QJsonObject>

SlideDeckViewModel::SlideDeckViewModel(SlideDeck* deck, QObject* parent)
    : QAbstractListModel(parent), m_deck(nullptr) {
    m_flushTimer = new QTimer(this);
    m_flushTimer->setSingleShot(true);
    m_flushTimer->setInterval(150); // Coalesce rapid Quick Edit keystrokes before flushing components
    connect(m_flushTimer, &QTimer::timeout, this, &SlideDeckViewModel::performFlushAndNotify);

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(500); // 500ms debounce
    connect(m_saveTimer, &QTimer::timeout, this, &SlideDeckViewModel::performSaveDeck);

    connect(this, &QAbstractItemModel::modelReset, this, &SlideDeckViewModel::minimapTypesChanged);
    connect(this, &QAbstractItemModel::rowsInserted, this, &SlideDeckViewModel::minimapTypesChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &SlideDeckViewModel::minimapTypesChanged);
    connect(this, &QAbstractItemModel::rowsMoved, this, &SlideDeckViewModel::minimapTypesChanged);
    
    setDeck(deck);
}

void SlideDeckViewModel::setDeck(SlideDeck* deck) {
    if (m_deck == deck) return;
    
    // Force flush & save any pending edits for the old deck before switching
    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
        flushSlidesToComponents(m_pendingFlushSlideIndex);
        m_pendingFlushSlideIndex = -1;
    }
    if (m_saveTimer && m_saveTimer->isActive()) {
        m_saveTimer->stop();
        performSaveDeck();
    }
    
    if (m_deck) {
        disconnect(m_deck, nullptr, this, nullptr);
    }
    if (m_activeArr) {
        disconnect(m_activeArr, nullptr, this, nullptr);
        m_activeArr = nullptr;
    }
    
    m_deck = deck;
    m_cardLayoutCacheValid = false;
    emit deckChanged();
    
    if (m_deck) {
        connect(m_deck, &SlideDeck::activeArrangementChanged, this, &SlideDeckViewModel::onActiveArrangementChanged);
        connect(m_deck, &SlideDeck::arrangementsChanged, this, &SlideDeckViewModel::onArrangementsChanged);
        connect(m_deck, &SlideDeck::componentsChanged, this, &SlideDeckViewModel::buildActiveSlides);
    }
    
    // Clear existing slides and reset selection to the first slide when switching decks.
    clearRenderedSlides();
    m_selectedSlideIndex = 0;

    m_isDeckSwitching = true;
    buildActiveSlides();
    m_isDeckSwitching = false;
    
    emitSelectedSlideChanged();
}

SlideDeckViewModel::~SlideDeckViewModel() {
    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
        flushSlidesToComponents(m_pendingFlushSlideIndex);
        m_pendingFlushSlideIndex = -1;
    }
    if (m_saveTimer && m_saveTimer->isActive()) {
        m_saveTimer->stop();
        performSaveDeck();
    }
    if (m_activeArr) {
        disconnect(m_activeArr, nullptr, this, nullptr);
        m_activeArr = nullptr;
    }
    clearRenderedSlides();
}

QHash<int, QByteArray> SlideDeckViewModel::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[SlideTextRole] = "slideText";
    roles[ComponentNameRole] = "componentName";
    roles[IsFirstRole] = "isFirst";
    roles[LayoutsRole] = "layouts";
    roles[NextSlideTextRole] = "nextSlideText";
    roles[CardLayoutRole] = "cardLayout";
    roles[ForegroundMediaRole] = "foregroundMedia";
    roles[GroupSlideCountTextRole] = "groupSlideCountText";
    roles[NextComponentNameRole] = "nextComponentName";
    return roles;
}

int SlideDeckViewModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_slides.size());
}

QVariant SlideDeckViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_slides.size() || index.row() < 0) return QVariant();
    Slide* slide = m_slides[index.row()];
    
    if (role == SlideTextRole) {
        return slide->plainText();
    } else if (role == ComponentNameRole) {
        return slide->property("componentName");
    } else if (role == IsFirstRole) {
        return slide->isFirst();
    } else if (role == LayoutsRole) {
        QJsonObject layoutsObj;
        const QMap<QString, QString> effLayouts = effectiveDisplayLayouts();
        for (auto it = effLayouts.constBegin(); it != effLayouts.constEnd(); ++it) {
            QString layout = it.value();
            if (layout.endsWith(".fohl", Qt::CaseInsensitive)) layout.chop(5);
            layoutsObj[it.key()] = layout;
        }
        return layoutsObj;
    } else if (role == NextSlideTextRole) {
        if (index.row() + 1 < m_slides.size()) {
            return m_slides[index.row() + 1]->plainText();
        }
        return "";
    } else if (role == CardLayoutRole) {
        return getCardLayout(index.row());
    } else if (role == ForegroundMediaRole) {
        return slide->foregroundImage();
    } else if (role == GroupSlideCountTextRole) {
        const int row = index.row();
        const int arrIdx = slide->property("arrangementIndex").toInt();
        int start = row;
        while (start > 0 && m_slides[start - 1]->property("arrangementIndex").toInt() == arrIdx) {
            --start;
        }
        int end = row;
        while (end + 1 < m_slides.size() && m_slides[end + 1]->property("arrangementIndex").toInt() == arrIdx) {
            ++end;
        }
        return QStringLiteral("%1 / %2").arg((row - start) + 1).arg((end - start) + 1);
    } else if (role == NextComponentNameRole) {
        if (index.row() + 1 < m_slides.size()) {
            return m_slides[index.row() + 1]->property("componentName").toString();
        }
        return QString();
    }
    return QVariant();
}

void SlideDeckViewModel::onActiveArrangementChanged() {
    buildActiveSlides();
}

void SlideDeckViewModel::onArrangementsChanged() {
    buildActiveSlides();
}

int SlideDeckViewModel::calculateSlideOffsetForArrangementIndex(int arrIndex) const {
    int offset = 0;
    for (int i = 0; i < m_slides.size(); ++i) {
        if (m_slides[i]->property("arrangementIndex").toInt() >= arrIndex) {
            return i;
        }
        offset = i + 1;
    }
    return offset;
}

void SlideDeckViewModel::updateArrangementIndices(int /*startingArrIndex*/) {
    // No-op kept for header compatibility; indices are maintained directly in slots
}

void SlideDeckViewModel::onComponentInserted(int index, const QString& name) {
    if (!m_deck || !m_activeArr) return;
    
    disconnect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
    
    int slideOffset = static_cast<int>(m_slides.size());
    for (int i = 0; i < m_slides.size(); ++i) {
        if (m_slides[i]->property("arrangementIndex").toInt() >= index) {
            slideOffset = i;
            break;
        }
    }
    
    // Shift arrangementIndex for existing slides from slideOffset onwards
    for (int i = slideOffset; i < m_slides.size(); ++i) {
        int currentArrIdx = m_slides[i]->property("arrangementIndex").toInt();
        m_slides[i]->setProperty("arrangementIndex", currentArrIdx + 1);
    }
    
    const auto& comps = m_deck->components();
    QList<SlideData> newSlides;
    if (comps.contains(name) && !comps.value(name).isEmpty()) {
        newSlides = comps.value(name);
    } else {
        SlideData emptySlide;
        emptySlide.lines.append("");
        newSlides.append(emptySlide);
    }
    
    int numSlides = static_cast<int>(newSlides.size());
    if (numSlides > 0) {
        beginInsertRows(QModelIndex(), slideOffset, slideOffset + numSlides - 1);
        
        for (int i = 0; i < numSlides; ++i) {
            const SlideData& slideData = newSlides[i];
            bool isfirst = (i == 0);
            Slide* slide = new Slide(this, isfirst);
            slide->setPlainText(slideData.lines.join('\n'));
            slide->setForegroundImage(slideData.foregroundImage);
            slide->setProperty("componentName", name);
            slide->setProperty("arrangementIndex", index);
            
            m_slides.insert(slideOffset + i, slide);
        }
        
        endInsertRows();
        
        if (slideOffset <= m_selectedSlideIndex) {
            m_selectedSlideIndex += numSlides;
            emitSelectedSlideChanged();
        }
        
        if (slideOffset > 0) {
            const QModelIndex prevIdx = this->index(slideOffset - 1, 0);
            emit dataChanged(prevIdx, prevIdx, {NextSlideTextRole, NextComponentNameRole});
        }
        emit dataChanged(this->index(slideOffset, 0), this->index(static_cast<int>(m_slides.size()) - 1, 0),
                         {SlideTextRole, ComponentNameRole, IsFirstRole, LayoutsRole, NextSlideTextRole, CardLayoutRole, ForegroundMediaRole, GroupSlideCountTextRole, NextComponentNameRole});
        emit slidesInserted(slideOffset, numSlides);
        emit slidesUpdated();
    }
    
    connect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
}

void SlideDeckViewModel::onComponentRemoved(int index, const QString& /*name*/) {
    if (!m_deck || !m_activeArr) return;
    
    disconnect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
    
    int oldSlideStart = -1;
    int slideCount = 0;
    for (int i = 0; i < m_slides.size(); ++i) {
        if (m_slides[i]->property("arrangementIndex").toInt() == index) {
            if (oldSlideStart == -1) oldSlideStart = i;
            slideCount++;
        }
    }
    
    if (slideCount > 0 && oldSlideStart != -1) {
        beginRemoveRows(QModelIndex(), oldSlideStart, oldSlideStart + slideCount - 1);
        for (int i = 0; i < slideCount; ++i) {
            Slide* slide = m_slides.takeAt(oldSlideStart);
            slide->deleteLater();
        }
        endRemoveRows();
        
        if (oldSlideStart <= m_selectedSlideIndex) {
            if (m_selectedSlideIndex < oldSlideStart + slideCount) {
                m_selectedSlideIndex = qBound(0, oldSlideStart, static_cast<int>(m_slides.size()) - 1);
            } else {
                m_selectedSlideIndex -= slideCount;
            }
            emitSelectedSlideChanged();
        }
        
        // Update arrangementIndex for remaining slides
        for (int i = oldSlideStart; i < m_slides.size(); ++i) {
            int currentArrIdx = m_slides[i]->property("arrangementIndex").toInt();
            if (currentArrIdx > index) {
                m_slides[i]->setProperty("arrangementIndex", currentArrIdx - 1);
            }
        }
        
        if (m_slides.isEmpty()) {
            // Failsafe so deck is never empty
            appendSlide();
        } else {
            if (oldSlideStart > 0 && oldSlideStart - 1 < m_slides.size()) {
                const QModelIndex prevIdx = this->index(oldSlideStart - 1, 0);
                emit dataChanged(prevIdx, prevIdx, {NextSlideTextRole, NextComponentNameRole});
            }
            if (oldSlideStart < m_slides.size()) {
                emit dataChanged(this->index(oldSlideStart, 0), this->index(static_cast<int>(m_slides.size()) - 1, 0),
                                 {SlideTextRole, ComponentNameRole, IsFirstRole, LayoutsRole, NextSlideTextRole, CardLayoutRole, ForegroundMediaRole, GroupSlideCountTextRole, NextComponentNameRole});
            }
        }
        
        emit slidesRemovedEvent(oldSlideStart, slideCount);
        emit slidesUpdated();
    }
    
    connect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
}

void SlideDeckViewModel::onComponentMoved(int fromIndex, int toIndex) {
    if (!m_deck || !m_activeArr) return;
    if (fromIndex == toIndex) return;
    
    disconnect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
    
    int oldSlideStart = -1;
    int slideCount = 0;
    for (int i = 0; i < m_slides.size(); ++i) {
        if (m_slides[i]->property("arrangementIndex").toInt() == fromIndex) {
            if (oldSlideStart == -1) oldSlideStart = i;
            slideCount++;
        }
    }
    
    if (slideCount > 0 && oldSlideStart != -1) {
        Slide* selectedSlide = (m_selectedSlideIndex >= 0 && m_selectedSlideIndex < m_slides.size()) ? m_slides[m_selectedSlideIndex] : nullptr;

        // Collect moved slides
        QList<Slide*> movedSlides;
        for (int i = 0; i < slideCount; ++i) {
            movedSlides.append(m_slides.takeAt(oldSlideStart));
        }
        
        // Update arrangementIndex on remaining slides
        for (Slide* s : m_slides) {
            int arrIdx = s->property("arrangementIndex").toInt();
            if (fromIndex < toIndex) {
                if (arrIdx > fromIndex && arrIdx <= toIndex) {
                    s->setProperty("arrangementIndex", arrIdx - 1);
                }
            } else {
                if (arrIdx >= toIndex && arrIdx < fromIndex) {
                    s->setProperty("arrangementIndex", arrIdx + 1);
                }
            }
        }
        
        // Determine insertion position in m_slides
        int insertPos = static_cast<int>(m_slides.size());
        for (int i = 0; i < m_slides.size(); ++i) {
            if (m_slides[i]->property("arrangementIndex").toInt() > toIndex) {
                insertPos = i;
                break;
            }
        }
        if (toIndex == 0) insertPos = 0;
        
        // Set new arrangementIndex for moved slides
        for (Slide* s : movedSlides) {
            s->setProperty("arrangementIndex", toIndex);
        }
        
        int destRow = (insertPos > oldSlideStart) ? (insertPos + slideCount) : insertPos;
        beginMoveRows(QModelIndex(), oldSlideStart, oldSlideStart + slideCount - 1, QModelIndex(), destRow);
        for (int i = 0; i < slideCount; ++i) {
            m_slides.insert(insertPos + i, movedSlides[i]);
        }
        endMoveRows();
        
        if (selectedSlide) {
            int newIdx = static_cast<int>(m_slides.indexOf(selectedSlide));
            if (newIdx != -1 && newIdx != m_selectedSlideIndex) {
                m_selectedSlideIndex = newIdx;
                emitSelectedSlideChanged();
            }
        }

        emit dataChanged(this->index(0, 0), this->index(static_cast<int>(m_slides.size()) - 1, 0),
                         {SlideTextRole, ComponentNameRole, IsFirstRole, LayoutsRole, NextSlideTextRole, CardLayoutRole, ForegroundMediaRole, GroupSlideCountTextRole, NextComponentNameRole});
        emit slidesUpdated();
    }
    
    connect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
}

void SlideDeckViewModel::buildActiveSlides() {
    if (m_isFlushing) return;

    QString prevCompName;
    QString prevSlideText;
    int prevCompSlideIdx = 0;
    int prevArrIdx = -1;
    int prevInstanceIdx = 0;
    int prevSelectedIdx = m_selectedSlideIndex;
    bool hadSelection = !m_isDeckSwitching && (m_selectedSlideIndex >= 0 && m_selectedSlideIndex < m_slides.size());
    if (hadSelection) {
        Slide* cur = m_slides[m_selectedSlideIndex];
        prevCompName = cur->property("componentName").toString();
        prevArrIdx = cur->property("arrangementIndex").toInt();
        prevSlideText = cur->plainText();

        // Calculate which slide within this component instance
        for (int i = 0; i < m_selectedSlideIndex; ++i) {
            if (m_slides[i]->property("arrangementIndex").toInt() == prevArrIdx) {
                prevCompSlideIdx++;
            }
        }

        // Calculate which instance of this component name in the deck (0-based)
        QSet<int> seenArrIndices;
        for (int i = 0; i < m_selectedSlideIndex; ++i) {
            if (m_slides[i]->property("componentName").toString() == prevCompName) {
                int arrI = m_slides[i]->property("arrangementIndex").toInt();
                if (!seenArrIndices.contains(arrI)) {
                    seenArrIndices.insert(arrI);
                    if (arrI != prevArrIdx) {
                        prevInstanceIdx++;
                    }
                }
            }
        }
    }

    beginResetModel();
    m_cardLayoutCacheValid = false;
    clearRenderedSlides();
    
    if (!m_deck) {
        endResetModel();
        refreshAvailableComponentNames(true);
        emit slidesRebuilt();
        return;
    }
    Arrangement* activeArr = m_deck->arrangement(m_deck->activeArrangementName());
    
    if (m_activeArr != activeArr) {
        if (m_activeArr) {
            disconnect(m_activeArr, nullptr, this, nullptr);
        }
        m_activeArr = activeArr;
        if (m_activeArr) {
            connect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
            connect(m_activeArr, &Arrangement::componentInserted, this, &SlideDeckViewModel::onComponentInserted);
            connect(m_activeArr, &Arrangement::componentRemoved, this, &SlideDeckViewModel::onComponentRemoved);
            connect(m_activeArr, &Arrangement::componentMoved, this, &SlideDeckViewModel::onComponentMoved);
        }
    }

    QStringList sequence = activeArr ? activeArr->sequence() : m_deck->components().keys();

    const auto& comps = m_deck->components();

    int arrIndex = 0;
    for (const QString& compName : sequence) {
        bool isfirst = true;
        if (comps.contains(compName)) {
            const auto& slidesList = comps.value(compName);
            for (const SlideData& slideData : slidesList) {
                Slide* slide = nullptr;
                if (slideData.lines.isEmpty()) {
                    slide = new Slide(this, isfirst);
                } else {
                    slide = new Slide(slideData.lines.join('\n'), this, isfirst);
                }
                if (slide) {
                    slide->setForegroundImage(slideData.foregroundImage);
                    slide->setProperty("componentName", compName);
                    slide->setProperty("arrangementIndex", arrIndex);
                    m_slides.append(slide);
                }
                isfirst = false;
            }
        } else {
            Slide* slide = new Slide(this, isfirst);
            if (slide) {
                slide->setProperty("componentName", compName);
                slide->setProperty("arrangementIndex", arrIndex);
                m_slides.append(slide);
            }
        }
        arrIndex++;
    }

    // Failsafe so the UI never crashes on an empty deck
    // if (m_slides.isEmpty()) {
    //     Slide* slide = new Slide(this, true);
    //     slide->setProperty("componentName", "Slide");
    //     slide->setProperty("arrangementIndex", 0);
    //     m_slides.append(slide);
    // }

    if (hadSelection) {
        int matchedIndex = -1;

        // Stage 1: Exact match on arrangementIndex + compSlideIdx + compName
        int curCompSlide = 0;
        for (int i = 0; i < m_slides.size(); ++i) {
            if (m_slides[i]->property("arrangementIndex").toInt() == prevArrIdx &&
                m_slides[i]->property("componentName").toString() == prevCompName) {
                if (curCompSlide == prevCompSlideIdx) {
                    matchedIndex = i;
                    break;
                }
                curCompSlide++;
            }
        }

        // Stage 2: Match by same componentName instance index (e.g. 2nd Chorus) + compSlideIdx
        if (matchedIndex == -1) {
            int currentInstance = 0;
            int lastArrIdx = -1;
            curCompSlide = 0;
            for (int i = 0; i < m_slides.size(); ++i) {
                if (m_slides[i]->property("componentName").toString() == prevCompName) {
                    int arrI = m_slides[i]->property("arrangementIndex").toInt();
                    if (arrI != lastArrIdx) {
                        if (lastArrIdx != -1) currentInstance++;
                        lastArrIdx = arrI;
                        curCompSlide = 0;
                    }
                    if (currentInstance == prevInstanceIdx && curCompSlide == prevCompSlideIdx) {
                        matchedIndex = i;
                        break;
                    }
                    curCompSlide++;
                }
            }
        }

        // Stage 3: Match by componentName + compSlideIdx + slideText, picking closest to prevSelectedIdx
        if (matchedIndex == -1) {
            int bestDist = std::numeric_limits<int>::max();
            int lastArrIdx = -1;
            curCompSlide = 0;
            for (int i = 0; i < m_slides.size(); ++i) {
                int arrI = m_slides[i]->property("arrangementIndex").toInt();
                if (arrI != lastArrIdx) {
                    lastArrIdx = arrI;
                    curCompSlide = 0;
                }
                if (m_slides[i]->property("componentName").toString() == prevCompName &&
                    curCompSlide == prevCompSlideIdx &&
                    m_slides[i]->plainText() == prevSlideText) {
                    int dist = std::abs(i - prevSelectedIdx);
                    if (dist < bestDist) {
                        bestDist = dist;
                        matchedIndex = i;
                    }
                }
                curCompSlide++;
            }
        }

        // Stage 4: Match by componentName + compSlideIdx, picking closest to prevSelectedIdx
        if (matchedIndex == -1) {
            int bestDist = std::numeric_limits<int>::max();
            int lastArrIdx = -1;
            curCompSlide = 0;
            for (int i = 0; i < m_slides.size(); ++i) {
                int arrI = m_slides[i]->property("arrangementIndex").toInt();
                if (arrI != lastArrIdx) {
                    lastArrIdx = arrI;
                    curCompSlide = 0;
                }
                if (m_slides[i]->property("componentName").toString() == prevCompName &&
                    curCompSlide == prevCompSlideIdx) {
                    int dist = std::abs(i - prevSelectedIdx);
                    if (dist < bestDist) {
                        bestDist = dist;
                        matchedIndex = i;
                    }
                }
                curCompSlide++;
            }
        }

        // Stage 5: Match by componentName + plainText
        if (matchedIndex == -1) {
            int bestDist = std::numeric_limits<int>::max();
            for (int i = 0; i < m_slides.size(); ++i) {
                if (m_slides[i]->property("componentName").toString() == prevCompName &&
                    m_slides[i]->plainText() == prevSlideText) {
                    int dist = std::abs(i - prevSelectedIdx);
                    if (dist < bestDist) {
                        bestDist = dist;
                        matchedIndex = i;
                    }
                }
            }
        }

        if (matchedIndex != -1) {
            m_selectedSlideIndex = matchedIndex;
        } else if (!m_slides.isEmpty()) {
            m_selectedSlideIndex = qBound(0, prevSelectedIdx, static_cast<int>(m_slides.size()) - 1);
        } else {
            m_selectedSlideIndex = -1;
        }
    } else {
        m_selectedSlideIndex = m_slides.isEmpty() ? -1 : 0;
    }

    endResetModel();
    
    emit slidesRebuilt();
    emitSelectedSlideChanged();
    refreshAvailableComponentNames(true);
}

void SlideDeckViewModel::flushSlidesToComponents(int lastEditedSlideIndex) {
    if (!m_deck) return;

    struct Instance {
        QList<SlideData> slides;
        bool containsLastEdited = false;
    };

    QMap<QString, QList<Instance>> allInstances; // comp name → ordered list of instances
    QMap<QString, int> preferredInstance;         // comp name → index of instance to use

    Instance currentInstance;
    QString currentComp;
    int slidePos = 0;

    auto commitInstance = [&]() {
        if (currentComp.isEmpty()) return;
        int instanceIdx = static_cast<int>(allInstances[currentComp].size());
        if (currentInstance.containsLastEdited)
            preferredInstance[currentComp] = instanceIdx;
        allInstances[currentComp].append(currentInstance);
        currentInstance = Instance();
    };

    for (Slide* slide : m_slides) {
        QString compName = slide->property("componentName").toString();
        if (compName.isEmpty()) { ++slidePos; continue; }

        if (slide->isFirst()) {
            commitInstance();
            currentComp = compName;
        }

        if (slidePos == lastEditedSlideIndex)
            currentInstance.containsLastEdited = true;

        SlideData data;
        data.lines = slide->plainText().split(QLatin1Char('\n'));
        data.foregroundImage = slide->foregroundImage();
        
        currentInstance.slides.append(data);
        ++slidePos;
    }
    commitInstance();

    // Write the preferred instance for each component
    auto comps = m_deck->components();
    for (auto it = allInstances.constBegin(); it != allInstances.constEnd(); ++it) {
        const QString& compName = it.key();
        const QList<Instance>& instances = it.value();
        if (instances.isEmpty()) continue;
        int useIdx = preferredInstance.value(compName, 0); // default to first
        comps[compName] = instances[useIdx].slides;
    }
    m_isFlushing = true;
    m_cardLayoutCacheValid = false;
    m_deck->setComponents(comps);
    m_isFlushing = false;
}

void SlideDeckViewModel::clearRenderedSlides() {
    for (int i = static_cast<int>(m_slides.size()) - 1; i >= 0; --i) {
        Slide* slide = m_slides.takeAt(i);
        emit slideRemoved(i);
        delete slide;
    }
}

Slide* SlideDeckViewModel::slideAt(int index) const {
    if (index < 0 || index >= m_slides.size()) {
        return nullptr;
    }
    return m_slides[index];
}

Slide* SlideDeckViewModel::appendSlide(const QString& text, bool isfirst) {
    beginInsertRows(QModelIndex(), static_cast<int>(m_slides.size()), static_cast<int>(m_slides.size()));
    auto* slide = text.isEmpty() ? new Slide(this, isfirst) : new Slide(text, this, isfirst);
    m_slides.append(slide);
    endInsertRows();
    emit slideAdded(static_cast<int>(m_slides.size()) - 1);
    return slide;
}

Slide* SlideDeckViewModel::insertSlide(int index, const QString& text) {
    index = qBound(0, index, static_cast<int>(m_slides.size()));
    beginInsertRows(QModelIndex(), index, index);
    auto* slide = text.isEmpty() ? new Slide(this) : new Slide(text, this);
    m_slides.insert(index, slide);
    endInsertRows();
    emit slideAdded(index);
    return slide;
}

void SlideDeckViewModel::removeSlide(int index) {
    if (index < 0 || index >= m_slides.size()) return;
    beginRemoveRows(QModelIndex(), index, index);
    Slide* slide = m_slides.takeAt(index);
    endRemoveRows();
    emit slideRemoved(index);
    delete slide;
}

void SlideDeckViewModel::moveSlide(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_slides.size() || toIndex < 0 || toIndex >= m_slides.size() || fromIndex == toIndex) return;

    beginMoveRows(QModelIndex(), fromIndex, fromIndex, QModelIndex(), toIndex > fromIndex ? toIndex + 1 : toIndex);
    m_slides.move(fromIndex, toIndex);
    endMoveRows();
    emit slideMoved(fromIndex, toIndex);
}

void SlideDeckViewModel::setSlideText(int index, const QString& text) {
    if (index >= 0 && index < m_slides.size()) {
        QString sanitized = text;
        sanitized.replace(QChar(0x2028), '\n'); // QML Line Separator
        sanitized.replace(QChar(0x2029), '\n'); // QML Paragraph Separator
        if (m_slides[index]->plainText() == sanitized) {
            return;
        }

        m_slides[index]->setPlainText(sanitized);
        emit dataChanged(this->index(index, 0), this->index(index, 0), {SlideTextRole});
        if (index > 0) {
            emit dataChanged(this->index(index - 1, 0), this->index(index - 1, 0), {NextSlideTextRole});
        }
        if (m_selectedSlideIndex == index || m_selectedSlideIndex == index - 1) {
            emitSelectedSlideChanged();
        }
        m_pendingFlushSlideIndex = index;
        if (m_flushTimer) {
            m_flushTimer->start();
        } else {
            flushSlidesToComponents(index);
            emit slidesUpdated();
        }
        saveDeck();
    }
}

void SlideDeckViewModel::performFlushAndNotify() {
    const int editedIdx = m_pendingFlushSlideIndex;
    m_pendingFlushSlideIndex = -1;
    flushSlidesToComponents(editedIdx);
    emit slidesUpdated();
}

void SlideDeckViewModel::saveAllEdits() {
    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
    }
    const int editedIdx = m_pendingFlushSlideIndex;
    m_pendingFlushSlideIndex = -1;
    flushSlidesToComponents(editedIdx);
    if (m_saveTimer) {
        m_saveTimer->stop();
    }
    performSaveDeck();
    emit slidesUpdated();
}

void SlideDeckViewModel::insertBlankSlideAfter(int index) {
    if (!m_deck || index < 0 || index >= m_slides.size()) return;

    QString compName = m_slides[index]->property("componentName").toString();

    int arrIndex = m_slides[index]->property("arrangementIndex").toInt();

    // Insert a blank slide in the view model
    int newIndex = index + 1;
    beginInsertRows(QModelIndex(), newIndex, newIndex);
    Slide* slide = new Slide(this, false);
    slide->setProperty("componentName", compName);
    slide->setProperty("arrangementIndex", arrIndex);
    m_slides.insert(newIndex, slide);
    endInsertRows();

    // Persist immediately (cancel any pending debounced flush first)
    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
    }
    m_pendingFlushSlideIndex = -1;
    flushSlidesToComponents(newIndex);
    setSelectedSlideIndex(newIndex);
    saveDeck();
    emit slideAdded(newIndex);
    emit slidesUpdated();
}

void SlideDeckViewModel::removeSlideAndSave(int index) {
    if (!m_deck || index < 0 || index >= m_slides.size()) return;

    beginRemoveRows(QModelIndex(), index, index);
    Slide* slide = m_slides.takeAt(index);
    endRemoveRows();
    delete slide;

    if (m_slides.isEmpty()) {
        setSelectedSlideIndex(0);
    } else if (m_selectedSlideIndex >= m_slides.size()) {
        setSelectedSlideIndex(static_cast<int>(m_slides.size()) - 1);
    }

    // Persist immediately (cancel any pending debounced flush first)
    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
    }
    m_pendingFlushSlideIndex = -1;
    flushSlidesToComponents(-1);
    saveDeck();
    emit slideRemoved(index);
    emit slidesUpdated();
}

void SlideDeckViewModel::setEditingArrangement(bool editing) {
    if (m_isEditingArrangement != editing) {
        m_isEditingArrangement = editing;
        emit editingArrangementChanged();
    }
}

namespace {
QList<SlideData> extractSlideSlice(const QList<Slide*>& slides, int from, int to) {
    QList<SlideData> out;
    if (to <= from) return out;
    out.reserve(to - from);
    for (int i = from; i < to; ++i) {
        SlideData d;
        d.lines = slides[i]->plainText().split(QLatin1Char('\n'));
        d.foregroundImage = slides[i]->foregroundImage();
        out.append(d);
    }
    return out;
}

bool slideDefinitionsMatch(const QList<SlideData>& a, const QList<SlideData>& b) {
    if (a.size() != b.size()) return false;
    for (qsizetype i = 0; i < a.size(); ++i) {
        if (a[i].foregroundImage != b[i].foregroundImage) return false;
        if (a[i].lines.join(QLatin1Char('\n')) != b[i].lines.join(QLatin1Char('\n'))) return false;
    }
    return true;
}

QString formatSlideDefinitionPreview(const QList<SlideData>& slides) {
    if (slides.isEmpty()) return QStringLiteral("(No slides)");
    QStringList blocks;
    blocks.reserve(slides.size());
    for (qsizetype i = 0; i < slides.size(); ++i) {
        QString body = slides[i].lines.join(QLatin1Char('\n'));
        if (body.trimmed().isEmpty()) {
            if (!slides[i].foregroundImage.isEmpty()) {
                body = QStringLiteral("[Image: %1]").arg(QFileInfo(slides[i].foregroundImage).fileName());
            } else {
                body = QStringLiteral("(Blank slide)");
            }
        }
        if (slides.size() > 1) {
            blocks.append(QStringLiteral("Slide %1:\n%2").arg(i + 1).arg(body));
        } else {
            blocks.append(body);
        }
    }
    return blocks.join(QStringLiteral("\n\n"));
}
} // namespace

QStringList SlideDeckViewModel::computeAvailableComponentNames() const {
    if (!m_deck) return {};

    QStringList available = m_settingsManager
        ? m_settingsManager->masterComponentNames()
        : SettingsManager::defaultMasterComponentNames();

    for (const QString& deckComp : m_deck->componentNames()) {
        if (deckComp.compare(QLatin1String("Images"), Qt::CaseInsensitive) == 0) {
            continue;
        }
        bool exists = false;
        for (const QString& item : available) {
            if (item.compare(deckComp, Qt::CaseInsensitive) == 0) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            available.append(deckComp);
        }
    }
    return available;
}

void SlideDeckViewModel::refreshAvailableComponentNames(bool emitIfChanged) {
    QStringList next = computeAvailableComponentNames();
    if (m_cachedAvailableComponentNames != next) {
        m_cachedAvailableComponentNames = std::move(next);
        if (emitIfChanged) {
            emit availableComponentNamesChanged();
        }
    }
}

QStringList SlideDeckViewModel::availableComponentNames() const {
    return m_cachedAvailableComponentNames;
}

void SlideDeckViewModel::setSettingsManager(SettingsManager* settingsManager) {
    if (m_settingsManager == settingsManager) return;
    if (m_settingsManager) {
        disconnect(m_settingsManager, &SettingsManager::customComponentNamesChanged,
                   this, nullptr);
    }
    m_settingsManager = settingsManager;
    if (m_settingsManager) {
        connect(m_settingsManager, &SettingsManager::customComponentNamesChanged,
                this, [this]() { refreshAvailableComponentNames(true); });
    }
    refreshAvailableComponentNames(true);
}

QVariantMap SlideDeckViewModel::checkComponentAssignment(int slideIndex, const QString& newComponent) {
    QVariantMap result;
    if (!m_deck || slideIndex < 0 || slideIndex >= m_slides.size() || newComponent.isEmpty()) {
        result.insert(QStringLiteral("status"), QStringLiteral("noop"));
        return result;
    }

    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
        const int editedIdx = m_pendingFlushSlideIndex;
        m_pendingFlushSlideIndex = -1;
        flushSlidesToComponents(editedIdx);
    }

    const QString oldComp = m_slides[slideIndex]->property("componentName").toString();
    const bool replacingEntireGroup = m_slides[slideIndex]->isFirst();

    if (replacingEntireGroup && oldComp == newComponent) {
        result.insert(QStringLiteral("status"), QStringLiteral("noop"));
        return result;
    }

    int groupStart = slideIndex;
    while (groupStart > 0 && !m_slides[groupStart]->isFirst() &&
           m_slides[groupStart - 1]->property("componentName").toString() == oldComp) {
        --groupStart;
    }
    int groupEnd = slideIndex + 1;
    while (groupEnd < m_slides.size() &&
           !m_slides[groupEnd]->isFirst() &&
           m_slides[groupEnd]->property("componentName").toString() == oldComp) {
        ++groupEnd;
    }

    const auto& comps = m_deck->components();
    QString existingKey;
    if (comps.contains(newComponent)) {
        existingKey = newComponent;
    } else {
        for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
            if (it.key().compare(newComponent, Qt::CaseInsensitive) == 0) {
                if (!(replacingEntireGroup && it.key() == oldComp)) {
                    existingKey = it.key();
                }
                break;
            }
        }
    }

    if (existingKey.isEmpty()) {
        result.insert(QStringLiteral("status"), QStringLiteral("ok"));
        return result;
    }

    const QList<SlideData> candidateSlides = extractSlideSlice(m_slides, slideIndex, groupEnd);
    const QList<SlideData> existingSlides = (!replacingEntireGroup && existingKey == oldComp)
        ? extractSlideSlice(m_slides, groupStart, slideIndex)
        : comps.value(existingKey);

    if (slideDefinitionsMatch(candidateSlides, existingSlides)) {
        result.insert(QStringLiteral("status"), QStringLiteral("ok"));
        return result;
    }

    result.insert(QStringLiteral("status"), QStringLiteral("conflict"));
    result.insert(QStringLiteral("oldComponent"), oldComp);
    result.insert(QStringLiteral("newComponent"), existingKey);
    result.insert(QStringLiteral("currentPreview"), formatSlideDefinitionPreview(candidateSlides));
    result.insert(QStringLiteral("existingPreview"), formatSlideDefinitionPreview(existingSlides));
    result.insert(QStringLiteral("currentSlideCount"), static_cast<int>(candidateSlides.size()));
    result.insert(QStringLiteral("existingSlideCount"), static_cast<int>(existingSlides.size()));
    return result;
}

void SlideDeckViewModel::splitComponentGroup(int slideIndex, const QString& newComponent) {
    if (!m_deck || slideIndex < 0 || slideIndex >= m_slides.size() || newComponent.isEmpty()) return;

    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
        const int editedIdx = m_pendingFlushSlideIndex;
        m_pendingFlushSlideIndex = -1;
        flushSlidesToComponents(editedIdx);
    }

    const QString oldComp = m_slides[slideIndex]->property("componentName").toString();
    const int arrIndex = m_slides[slideIndex]->property("arrangementIndex").toInt();
    const bool replacingEntireGroup = m_slides[slideIndex]->isFirst();

    if (replacingEntireGroup && oldComp == newComponent) {
        return;
    }

    int groupStart = slideIndex;
    while (groupStart > 0 && !m_slides[groupStart]->isFirst() &&
           m_slides[groupStart - 1]->property("componentName").toString() == oldComp) {
        --groupStart;
    }
    int groupEnd = slideIndex + 1;
    while (groupEnd < m_slides.size() &&
           !m_slides[groupEnd]->isFirst() &&
           m_slides[groupEnd]->property("componentName").toString() == oldComp) {
        ++groupEnd;
    }

    auto comps = m_deck->components();

    QString targetComp = newComponent;
    bool targetAlreadyDefined = false;
    if (comps.contains(newComponent)) {
        targetAlreadyDefined = true;
    } else {
        for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
            if (it.key().compare(newComponent, Qt::CaseInsensitive) == 0) {
                if (!(replacingEntireGroup && it.key() == oldComp)) {
                    targetComp = it.key();
                    targetAlreadyDefined = true;
                }
                break;
            }
        }
    }

    if (!replacingEntireGroup) {
        comps[oldComp] = extractSlideSlice(m_slides, groupStart, slideIndex);
        if (!targetAlreadyDefined) {
            comps[targetComp] = extractSlideSlice(m_slides, slideIndex, groupEnd);
        }
    } else {
        if (!targetAlreadyDefined) {
            comps[targetComp] = extractSlideSlice(m_slides, slideIndex, groupEnd);
        }
    }

    // Ensure an active arrangement exists before mutating sequence
    if (!m_activeArr) {
        if (m_deck->arrangementCount() == 0) {
            Arrangement* defArr = m_deck->appendArrangement(QStringLiteral("Default"));
            QStringList initialSeq;
            for (int i = 0; i < m_slides.size(); ++i) {
                if (m_slides[i]->isFirst()) {
                    initialSeq.append(m_slides[i]->property("componentName").toString());
                }
            }
            defArr->setSequence(initialSeq);
            m_deck->setDefaultArrangement(QStringLiteral("Default"));
            m_deck->setActiveArrangement(QStringLiteral("Default"));
        }
        m_activeArr = m_deck->arrangement(m_deck->activeArrangementName());
    }

    const int targetArrIndex = replacingEntireGroup ? arrIndex : (arrIndex + 1);
    if (m_activeArr) {
        disconnect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
        disconnect(m_activeArr, &Arrangement::componentInserted, this, &SlideDeckViewModel::onComponentInserted);

        if (replacingEntireGroup) {
            m_activeArr->replaceComponentAt(arrIndex, targetComp);
        } else {
            m_activeArr->insertComponentAt(arrIndex + 1, targetComp);
        }

        connect(m_activeArr, &Arrangement::sequenceChanged, this, &SlideDeckViewModel::buildActiveSlides);
        connect(m_activeArr, &Arrangement::componentInserted, this, &SlideDeckViewModel::onComponentInserted);
    }

    // Determine whether oldComp is still referenced by any arrangement in the deck
    bool oldStillUsed = false;
    if (replacingEntireGroup && oldComp != targetComp) {
        for (int a = 0; a < m_deck->arrangementCount(); ++a) {
            if (m_deck->arrangementAt(a)->sequence().contains(oldComp)) {
                oldStillUsed = true;
                break;
            }
        }
    } else {
        oldStillUsed = true;
    }

    QStringList order = m_deck->componentOrder();
    if (order.isEmpty()) {
        for (auto it = m_deck->components().constBegin(); it != m_deck->components().constEnd(); ++it) {
            order.append(it.key());
        }
    }

    if (!order.contains(targetComp)) {
        const qsizetype oldOrderIdx = order.indexOf(oldComp);
        if (oldOrderIdx >= 0) {
            if (!oldStillUsed) {
                order[oldOrderIdx] = targetComp;
            } else {
                order.insert(oldOrderIdx + 1, targetComp);
            }
        } else {
            order.append(targetComp);
        }
    }
    if (!oldStillUsed && oldComp != targetComp) {
        order.removeAll(oldComp);
        comps.remove(oldComp);
    }

    m_deck->setComponentOrder(order);

    // Surgical in-place m_slides update so GridView NEVER resets its scroll position or selection
    const QList<SlideData> targetSlides = comps.value(targetComp);
    const int oldCount = groupEnd - slideIndex;
    const int newCount = static_cast<int>(targetSlides.size());
    const int commonCount = std::min(oldCount, newCount);
    bool contentModified = (newCount != oldCount);

    for (int k = 0; k < commonCount; ++k) {
        Slide* s = m_slides[slideIndex + k];
        const QString nextText = targetSlides[k].lines.join(QLatin1Char('\n'));
        if (s->plainText() != nextText) {
            s->setPlainText(nextText);
            contentModified = true;
        }
        if (s->foregroundImage() != targetSlides[k].foregroundImage) {
            s->setForegroundImage(targetSlides[k].foregroundImage);
            contentModified = true;
        }
        s->setProperty("componentName", targetComp);
        s->setIsFirst(k == 0);
    }

    if (newCount > oldCount) {
        beginInsertRows(QModelIndex(), slideIndex + oldCount, slideIndex + newCount - 1);
        for (int k = oldCount; k < newCount; ++k) {
            const QString slideText = targetSlides[k].lines.join(QLatin1Char('\n'));
            Slide* s = slideText.isEmpty() ? new Slide(this, k == 0) : new Slide(slideText, this, k == 0);
            s->setForegroundImage(targetSlides[k].foregroundImage);
            s->setProperty("componentName", targetComp);
            s->setProperty("arrangementIndex", targetArrIndex);
            m_slides.insert(slideIndex + k, s);
        }
        endInsertRows();
    } else if (newCount < oldCount) {
        beginRemoveRows(QModelIndex(), slideIndex + newCount, slideIndex + oldCount - 1);
        for (int r = oldCount - 1; r >= newCount; --r) {
            delete m_slides.takeAt(slideIndex + r);
        }
        endRemoveRows();
    }

    for (int k = 0; k < newCount; ++k) {
        m_slides[slideIndex + k]->setProperty("arrangementIndex", targetArrIndex);
    }
    bool trimmedOtherInstances = false;
    if (!replacingEntireGroup) {
        for (int i = slideIndex + newCount; i < m_slides.size(); ++i) {
            const int curArrIdx = m_slides[i]->property("arrangementIndex").toInt();
            m_slides[i]->setProperty("arrangementIndex", curArrIdx + 1);
        }

        // If other instances of oldComp exist in the active arrangement, trim their tail slides in-place too
        const int keptOldCount = slideIndex - groupStart;
        if (oldComp != targetComp && keptOldCount > 0) {
            int i = static_cast<int>(m_slides.size()) - 1;
            while (i >= 0) {
                const int instArrIdx = m_slides[i]->property("arrangementIndex").toInt();
                if (instArrIdx != arrIndex && m_slides[i]->property("componentName").toString() == oldComp) {
                    int instStart = i;
                    while (instStart > 0 &&
                           m_slides[instStart - 1]->property("arrangementIndex").toInt() == instArrIdx &&
                           m_slides[instStart - 1]->property("componentName").toString() == oldComp) {
                        --instStart;
                    }
                    const int instLen = i - instStart + 1;
                    if (instLen > keptOldCount) {
                        const int remStart = instStart + keptOldCount;
                        beginRemoveRows(QModelIndex(), remStart, i);
                        for (int r = i; r >= remStart; --r) {
                            delete m_slides.takeAt(r);
                        }
                        endRemoveRows();
                        trimmedOtherInstances = true;
                    }
                    i = instStart - 1;
                } else {
                    --i;
                }
            }
        }
    }

    if (!m_slides.isEmpty() && newCount > 0) {
        const int lastIdx = static_cast<int>(m_slides.size()) - 1;
        if (trimmedOtherInstances) {
            emit dataChanged(
                index(0, 0),
                index(lastIdx, 0),
                {SlideTextRole, ComponentNameRole, IsFirstRole, NextSlideTextRole, CardLayoutRole, ForegroundMediaRole});
        } else if (contentModified) {
            const int dirtyFrom = qBound(0, slideIndex - 1, lastIdx);
            const int dirtyTo = qBound(dirtyFrom, slideIndex + newCount - 1, lastIdx);
            emit dataChanged(
                index(dirtyFrom, 0),
                index(dirtyTo, 0),
                {SlideTextRole, ComponentNameRole, IsFirstRole, NextSlideTextRole, CardLayoutRole, ForegroundMediaRole});
        } else {
            // Common path: only the decorator bar component badge & isFirst flag changed on this single group
            const int dirtyFrom = qBound(0, slideIndex, lastIdx);
            const int dirtyTo = qBound(dirtyFrom, slideIndex + newCount - 1, lastIdx);
            emit dataChanged(index(dirtyFrom, 0), index(dirtyTo, 0), {ComponentNameRole, IsFirstRole});
        }
    }

    m_isFlushing = true;
    m_deck->setComponents(comps);
    m_isFlushing = false;

    const int newSelectedSlide = firstSlideIndexOfArrangementIndex(targetArrIndex);
    if (newSelectedSlide >= 0) {
        setSelectedSlideIndex(newSelectedSlide);
    }

    refreshAvailableComponentNames(true);
    saveDeck();
    emit slidesUpdated();
}

int SlideDeckViewModel::firstSlideIndexOfComponent(const QString& componentName) const {
    for (int i = 0; i < m_slides.size(); ++i) {
        if (m_slides[i]->property("componentName").toString() == componentName) {
            return i;
        }
    }
    return -1;
}

int SlideDeckViewModel::firstSlideIndexOfArrangementIndex(int arrIndex) const {
    for (int i = 0; i < m_slides.size(); ++i) {
        if (m_slides[i]->property("arrangementIndex").toInt() == arrIndex) {
            return i;
        }
    }
    return -1;
}

int SlideDeckViewModel::arrangementIndexForSlideIndex(int slideIndex) const {
    if (slideIndex >= 0 && slideIndex < m_slides.size()) {
        return m_slides[slideIndex]->property("arrangementIndex").toInt();
    }
    return -1;
}

QMap<QString, QString> SlideDeckViewModel::effectiveDisplayLayouts() const {
    if (!m_displayLayouts.isEmpty()) {
        return m_displayLayouts;
    }
    return Show::defaultDisplayLayoutsForDeck(m_deck);
}

void SlideDeckViewModel::setDisplayLayouts(const QMap<QString, QString>& layouts, bool emitUpdate) {
    QMap<QString, QString> normalized;
    for (auto it = layouts.constBegin(); it != layouts.constEnd(); ++it) {
        QString val = it.value().trimmed();
        if (val.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive) ||
            val.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
            val.chop(5);
        }
        const QString key = it.key().trimmed();
        if (!key.isEmpty() && !val.isEmpty()) {
            normalized.insert(key, val);
        }
    }
    if (m_displayLayouts == normalized) {
        return;
    }
    m_displayLayouts = std::move(normalized);
    m_cardLayoutCacheValid = false;
    if (!m_slides.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_slides.size()) - 1, 0),
                         {LayoutsRole, CardLayoutRole});
    }
    if (emitUpdate) {
        emit slidesUpdated();
    }
}

void SlideDeckViewModel::setSlideCardLayout(const QString& layoutName, bool emitUpdate) {
    QString clean = layoutName.trimmed();
    if (clean.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive) ||
        clean.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        clean.chop(5);
    }
    if (clean.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
        clean.clear();
    }
    if (m_slideCardLayout == clean) {
        return;
    }
    m_slideCardLayout = std::move(clean);
    m_cardLayoutCacheValid = false;
    if (emitUpdate && !m_slides.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_slides.size()) - 1, 0),
                         {CardLayoutRole});
    }
}

void SlideDeckViewModel::refreshCardLayouts() {
    m_cardLayoutCacheValid = false;
    if (!m_slides.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_slides.size()) - 1, 0), {CardLayoutRole});
    }
}

QVariantMap SlideDeckViewModel::getSlideDataForPreview(int index) const {
    QVariantMap map;
    if (index >= 0 && index < m_slides.size()) {
        Slide* slide = m_slides[index];
        map["slideText"] = slide->plainText();
        QVariantMap layouts;
        const QMap<QString, QString> effLayouts = effectiveDisplayLayouts();
        for (auto it = effLayouts.constBegin(); it != effLayouts.constEnd(); ++it) {
            QString layout = it.value();
            if (layout.endsWith(".fohl", Qt::CaseInsensitive)) layout.chop(5);
            layouts[it.key()] = layout;
        }
        map["layouts"] = layouts;
        map["foregroundMedia"] = slide->foregroundImage();
        
        if (index + 1 < m_slides.size()) {
            map["nextSlideText"] = m_slides[index + 1]->plainText();
        } else {
            map["nextSlideText"] = "";
        }
    } else {
        map["slideText"] = "";
        map["layouts"] = QVariantMap();
        map["foregroundMedia"] = "";
        map["nextSlideText"] = "";
    }
    return map;
}

QList<SlideData> SlideDeckViewModel::toSlideDataList() const {
    const int count = static_cast<int>(m_slides.size());
    QList<SlideData> dataList;
    dataList.reserve(count);
    const QMap<QString, QString> effLayouts = effectiveDisplayLayouts();

    // Single-pass O(N) run-length grouping by arrangementIndex
    int runStart = 0;
    while (runStart < count) {
        const int arrIdx = m_slides[runStart]->property("arrangementIndex").toInt();
        int runEnd = runStart + 1;
        while (runEnd < count && m_slides[runEnd]->property("arrangementIndex").toInt() == arrIdx) {
            ++runEnd;
        }
        const int runLen = runEnd - runStart;
        for (int i = runStart; i < runEnd; ++i) {
            SlideData data;
            data.lines = m_slides[i]->plainText().split(QLatin1Char('\n'));
            data.layouts = effLayouts;
            data.foregroundImage = m_slides[i]->foregroundImage();
            data.componentName = m_slides[i]->property("componentName").toString();
            data.groupSlideCount = runLen;
            data.groupSlideIndex = i - runStart;
            dataList.append(std::move(data));
        }
        runStart = runEnd;
    }
    return dataList;
}

void SlideDeckViewModel::setSelectedSlideIndex(int index) {
    if (m_selectedSlideIndex != index) {
        m_selectedSlideIndex = index;
        emitSelectedSlideChanged();
    }
}

QString SlideDeckViewModel::selectedSlideText() const {
    if (m_selectedSlideIndex >= 0 && m_selectedSlideIndex < m_slides.size()) {
        return m_slides[m_selectedSlideIndex]->plainText();
    }
    return "";
}

QStringList SlideDeckViewModel::minimapTypes() const {
    QStringList types;
    types.reserve(m_slides.size());
    for (const Slide* s : m_slides) {
        types.append(s ? s->property("componentName").toString() : QString());
    }
    return types;
}

QString SlideDeckViewModel::getLayoutForScreen(int /*index*/, const QString& screenName) const {
    const QMap<QString, QString> effLayouts = effectiveDisplayLayouts();
    QString layout = effLayouts.value(screenName);
    if (layout.isEmpty()) {
        for (auto it = effLayouts.constBegin(); it != effLayouts.constEnd(); ++it) {
            if (it.key().compare(screenName, Qt::CaseInsensitive) == 0) {
                layout = it.value();
                break;
            }
        }
    }
    if (layout.endsWith(".fohl", Qt::CaseInsensitive)) layout.chop(5);
    if (layout.isEmpty()) {
        return (screenName.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0)
            ? QStringLiteral("StageDefault")
            : QStringLiteral("Default");
    }
    return layout;
}

void SlideDeckViewModel::setScreenModel(ScreenModel* model) {
    if (m_screenModel == model) return;
    if (m_screenModel) {
        disconnect(m_screenModel, nullptr, this, nullptr);
    }
    m_screenModel = model;
    m_cardLayoutCacheValid = false;
    if (m_screenModel) {
        connect(m_screenModel, &ScreenModel::rowsInserted, this, &SlideDeckViewModel::refreshCardLayouts);
        connect(m_screenModel, &ScreenModel::rowsRemoved, this, &SlideDeckViewModel::refreshCardLayouts);
        connect(m_screenModel, &ScreenModel::modelReset, this, &SlideDeckViewModel::refreshCardLayouts);
        connect(m_screenModel, &ScreenModel::dataChanged, this,
                [this](const QModelIndex&, const QModelIndex&, const QList<int>& roles) {
                    if (roles.isEmpty() ||
                        roles.contains(ScreenModel::NameRole) ||
                        roles.contains(ScreenModel::DisabledRole) ||
                        roles.contains(ScreenModel::HardwareDisplayIndexRole)) {
                        refreshCardLayouts();
                    }
                });
    }
}

void SlideDeckViewModel::ensureCardLayoutCache() const {
    const quint64 curGen = Library::layoutCacheGeneration();
    if (m_cardLayoutCacheValid && m_cachedCardLayoutGen == curGen) {
        return;
    }
    m_cachedCardLayoutGen = curGen;
    m_cardLayoutCacheValid = true;

    // 0. If an explicit Slide Card layout is configured for this deck in the Show, honor it when present on disk
    if (!m_slideCardLayout.isEmpty()) {
        QString explicitLayout = m_slideCardLayout;
        if (explicitLayout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
            explicitLayout.chop(5);
        }
        if (!explicitLayout.isEmpty() &&
            explicitLayout.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) != 0) {
            const QVariantMap expProps = Library::getLayoutProperties(explicitLayout);
            if (!expProps.isEmpty() &&
                (expProps.value(QStringLiteral("hasMainText"), false).toBool() ||
                 expProps.value(QStringLiteral("hasSlideImage"), false).toBool())) {
                m_cachedCardLayoutText = explicitLayout;
                m_cachedCardLayoutMixed = explicitLayout;
                m_cachedCardLayoutPureImage = explicitLayout;
                return;
            }
        }
    }

    const QMap<QString, QString> layouts = effectiveDisplayLayouts();

    bool audienceDisabled = false;
    if (m_screenModel) {
        for (const auto& s : m_screenModel->screens()) {
            if (s.name.compare(QLatin1String("Audience"), Qt::CaseInsensitive) == 0) {
                if (s.disabled || s.hardwareDisplayIndex == -2) {
                    audienceDisabled = true;
                }
                break;
            }
        }
    }

    auto resolveForKind = [&](bool hasFgImage, bool slideIsPureImage) -> QString {
        auto isUsableCardLayout = [&](QString candidate) -> bool {
            if (candidate.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
                candidate.chop(5);
            }
            if (candidate.isEmpty() ||
                candidate.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
                return false;
            }
            const QVariantMap props = Library::getLayoutProperties(candidate);
            if (props.isEmpty()) {
                return false;
            }
            const bool hasMain = props.value(QStringLiteral("hasMainText"), true).toBool();
            const bool hasImgBox = props.value(QStringLiteral("hasSlideImage"), false).toBool();
            if (slideIsPureImage) {
                return hasImgBox || hasMain;
            }
            return hasMain;
        };

        // 1. Check "Audience" screen layout first (if Audience is not disabled and shows slide content)
        if (!audienceDisabled) {
            QString audLayout = layouts.value(QStringLiteral("Audience"));
            if (audLayout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) audLayout.chop(5);
            if (isUsableCardLayout(audLayout)) {
                return audLayout;
            }
        }

        // 2. Check other non-Stage screens that are enabled and show slide content
        for (auto it = layouts.constBegin(); it != layouts.constEnd(); ++it) {
            if (it.key().compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0 ||
                it.key().compare(QLatin1String("Audience"), Qt::CaseInsensitive) == 0) {
                continue;
            }
            if (m_screenModel) {
                bool isScDisabled = false;
                for (const auto& s : m_screenModel->screens()) {
                    if (s.name.compare(it.key(), Qt::CaseInsensitive) == 0) {
                        if (s.disabled || s.hardwareDisplayIndex == -2) {
                            isScDisabled = true;
                        }
                        break;
                    }
                }
                if (isScDisabled) continue;
            }

            QString l = it.value();
            if (l.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) l.chop(5);
            if (isUsableCardLayout(l)) {
                return l;
            }
        }

        // 3. Fallback to clean content layout ("ImageDefault" for image slides if available, otherwise "Default")
        if (hasFgImage && !Library::getLayoutProperties(QStringLiteral("ImageDefault")).isEmpty()) {
            return QStringLiteral("ImageDefault");
        }
        return QStringLiteral("Default");
    };

    m_cachedCardLayoutText = resolveForKind(false, false);
    m_cachedCardLayoutMixed = resolveForKind(true, false);
    m_cachedCardLayoutPureImage = resolveForKind(true, true);
}

QString SlideDeckViewModel::getCardLayout(int index) const {
    if (index < 0 || index >= m_slides.size()) return QStringLiteral("Default");
    ensureCardLayoutCache();
    const Slide* slide = m_slides[index];
    if (!slide || slide->foregroundImage().isEmpty()) {
        return m_cachedCardLayoutText;
    }
    if (slide->plainText().trimmed().isEmpty()) {
        return m_cachedCardLayoutPureImage;
    }
    return m_cachedCardLayoutMixed;
}

void SlideDeckViewModel::setLayoutForScreen(int /*index*/, const QString& screenName, const QString& layoutFile) {
    QMap<QString, QString> updated = effectiveDisplayLayouts();
    QString clean = layoutFile.trimmed();
    if (clean.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        clean.chop(5);
    }
    if (!screenName.trimmed().isEmpty() && !clean.isEmpty()) {
        updated.insert(screenName.trimmed(), clean);
        setDisplayLayouts(updated, true);
    }
}

QJsonObject SlideDeckViewModel::getLayoutsForSlide(int /*index*/) const {
    QJsonObject obj;
    const QMap<QString, QString> map = effectiveDisplayLayouts();
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        QString layout = it.value();
        if (layout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) layout.chop(5);
        obj[it.key()] = layout;
    }
    return obj;
}

QString SlideDeckViewModel::selectedNextSlideText() const {
    if (m_selectedSlideIndex >= 0 && m_selectedSlideIndex + 1 < m_slides.size()) {
        return m_slides[m_selectedSlideIndex + 1]->plainText();
    }
    return "";
}

void SlideDeckViewModel::emitSelectedSlideChanged() {
    emit selectedSlideChanged();
}

void SlideDeckViewModel::saveDeck() {
    if (m_saveTimer) {
        m_saveTimer->start();
    }
}

void SlideDeckViewModel::performSaveDeck() {
    if (m_flushTimer && m_flushTimer->isActive()) {
        m_flushTimer->stop();
        const int editedIdx = m_pendingFlushSlideIndex;
        m_pendingFlushSlideIndex = -1;
        flushSlidesToComponents(editedIdx);
    }
    if (m_deck) {
        ShowSerializer::saveDeckToFile(m_deck);
    }
}

void SlideDeckViewModel::addImagesToDeck(const QVariantList& urls) {
    if (!m_deck) return;

    QString safeDeckName = m_deck->name();
    safeDeckName.replace(QRegularExpression("[^a-zA-Z0-9 -]"), "");
    if (safeDeckName.isEmpty()) safeDeckName = "Deck";
    QString destDirStr = Library::mediaDir() + "/" + safeDeckName;
    QDir destDir(destDirStr);

    QList<SlideData> newSlides;
    QString compName = "Images";
    auto comps = m_deck->components();
    QList<SlideData> compSlides = comps.value(compName);
    Library::ensureDefaultImageLayout();

    for (const QVariant& var : urls) {
        QUrl url = var.toUrl();
        if (!url.isValid() || !url.isLocalFile()) continue;

        QString localFile = url.toLocalFile();
        QFileInfo srcInfo(localFile);
        if (!srcInfo.exists() || !srcInfo.isFile()) continue;

        QString suffix = srcInfo.suffix().toLower();
        if (suffix != "jpg" && suffix != "jpeg" && suffix != "png" && suffix != "bmp" && suffix != "webp") {
            continue;
        }

        if (!destDir.exists()) QDir().mkpath(destDirStr);
        QString destPath = Library::uniqueDestPath(destDir.absolutePath(), srcInfo.fileName());
        
        if (QFile::copy(srcInfo.absoluteFilePath(), destPath)) {
            SlideData data;
            data.lines = {""};
            QDir mediaDir(Library::mediaDir());
            data.foregroundImage = mediaDir.relativeFilePath(destPath);
            newSlides.append(data);
        }
    }

    if (newSlides.isEmpty()) return;

    compSlides.append(newSlides);
    comps[compName] = compSlides;
    
    if (m_deck->arrangementCount() == 0) {
        Arrangement* arr = m_deck->appendArrangement("Default");
        arr->setSequence({compName});
        m_deck->setActiveArrangement("Default");
    } else {
        Arrangement* arr = m_deck->arrangement(m_deck->activeArrangementName());
        if (arr && !arr->sequence().contains(compName)) {
            QStringList seq = arr->sequence();
            seq.append(compName);
            arr->setSequence(seq);
        }
    }
    
    m_deck->setComponents(comps);
    
    QStringList order = m_deck->componentOrder();
    if (!order.contains(compName)) {
        order.append(compName);
        m_deck->setComponentOrder(order);
    }
    
    saveDeck();
}
