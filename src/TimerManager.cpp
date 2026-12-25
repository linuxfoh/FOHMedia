#include "../inc/TimerManager.h"
#include <QDateTime>
#include <QTimeZone>
#include <QDebug>

QJsonObject TimerManager::TimerData::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["type"] = static_cast<int>(type);
    obj["durationMs"] = durationMs;
    obj["targetTime"] = targetTime.toString("HH:mm:ss");
    obj["timezone"] = timezone;
    obj["is24Hour"] = is24Hour;
    obj["applyDST"] = applyDST;
    obj["formatString"] = formatString;
    obj["state"] = static_cast<int>(state);
    obj["accumulatedMs"] = accumulatedMs;
    obj["lastStartTimeEpoch"] = lastStartTimeEpoch;
    return obj;
}

TimerManager::TimerData TimerManager::TimerData::fromJson(const QJsonObject& json) {
    TimerData t;
    t.id = json["id"].toString();
    t.name = json["name"].toString();
    t.type = static_cast<TimerType>(json["type"].toInt(0));
    t.durationMs = json["durationMs"].toVariant().toLongLong();
    t.targetTime = QTime::fromString(json["targetTime"].toString(), "HH:mm:ss");
    t.timezone = json["timezone"].toString("Local");
    t.is24Hour = json["is24Hour"].toBool(false);
    t.applyDST = json["applyDST"].toBool(true);
    t.formatString = json["formatString"].toString("hh:mm:ss AP");
    t.state = static_cast<TimerState>(json["state"].toInt(0));
    t.accumulatedMs = json["accumulatedMs"].toVariant().toLongLong();
    t.lastStartTimeEpoch = json["lastStartTimeEpoch"].toVariant().toLongLong();
    TimerManager::refreshCachedTimeZone(t);
    return t;
}

void TimerManager::refreshCachedTimeZone(TimerData& t) {
    if (t.timezone == QLatin1String("UTC")) {
        t.cachedTimeZone = QTimeZone::utc();
    } else if (t.timezone != QLatin1String("Local") && !t.timezone.isEmpty()) {
        QTimeZone tz(t.timezone.toUtf8());
        t.cachedTimeZone = tz.isValid() ? tz : QTimeZone::systemTimeZone();
    } else {
        t.cachedTimeZone = QTimeZone(); // Invalid -> means Local
    }
}

TimerManager::TimerManager(QObject* parent) : QAbstractListModel(parent) {
    m_tickTimer.setInterval(100);
    connect(&m_tickTimer, &QTimer::timeout, this, &TimerManager::tick);
}

TimerManager::~TimerManager() = default;

void TimerManager::updateTickTimerState() {
    bool needsTick = false;
    for (const auto& t : m_timers) {
        if (t.state == Running || t.type == Clock) {
            needsTick = true;
            break;
        }
    }
    if (needsTick) {
        if (!m_tickTimer.isActive()) {
            m_tickTimer.start();
        }
    } else if (m_tickTimer.isActive()) {
        m_tickTimer.stop();
    }
}

int TimerManager::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_timers.count());
}

QVariant TimerManager::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_timers.count()) return QVariant();

    const auto& t = m_timers[index.row()];
    switch (role) {
        case IdRole: return t.id;
        case NameRole: return t.name;
        case TypeRole: return static_cast<int>(t.type);
        case DurationMsRole: return t.durationMs;
        case TargetTimeRole: return QDateTime(QDate::currentDate(), t.targetTime);
        case TimezoneRole: return t.timezone;
        case Is24HourRole: return t.is24Hour;
        case ApplyDSTRole: return t.applyDST;
        case FormatStringRole: return t.formatString;
        case StateRole: return static_cast<int>(t.state);
        case CurrentStringRole: return t.currentString;
        case IsNegativeRole: return t.isNegative;
    }
    return QVariant();
}

QHash<int, QByteArray> TimerManager::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[IdRole] = "id";
    roles[NameRole] = "name";
    roles[TypeRole] = "type";
    roles[DurationMsRole] = "durationMs";
    roles[TargetTimeRole] = "targetTime";
    roles[TimezoneRole] = "timezone";
    roles[Is24HourRole] = "is24Hour";
    roles[ApplyDSTRole] = "applyDST";
    roles[FormatStringRole] = "formatString";
    roles[StateRole] = "state";
    roles[CurrentStringRole] = "currentString";
    roles[IsNegativeRole] = "isNegative";
    return roles;
}

void TimerManager::addTimer(const QString& name, int type, qint64 durationMs, const QDateTime& targetTime) {
    beginInsertRows(QModelIndex(), static_cast<int>(m_timers.count()), static_cast<int>(m_timers.count()));
    TimerData t;
    t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    t.name = name;
    t.type = static_cast<TimerType>(type);
    t.durationMs = durationMs;
    t.targetTime = targetTime.time();
    refreshCachedTimeZone(t);
    calculateCurrentString(t);
    m_timers.append(t);
    endInsertRows();
    updateTickTimerState();
    emit timersChanged();
    emit timerStateChanged();
}

void TimerManager::updateTimer(const QString& id, const QString& name, int type, qint64 durationMs, const QDateTime& targetTime) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            m_timers[i].name = name;
            m_timers[i].type = static_cast<TimerType>(type);
            m_timers[i].durationMs = durationMs;
            m_timers[i].targetTime = targetTime.time();
            
            if (m_timers[i].type != Clock) {
                m_timers[i].state = Stopped;
                m_timers[i].accumulatedMs = 0;
                m_timers[i].currentString = "";
            } else {
                m_timers[i].currentString = "dirty";
            }
            
            calculateCurrentString(m_timers[i]);
            updateTickTimerState();
            emit dataChanged(index(i), index(i), {NameRole, TypeRole, DurationMsRole, TargetTimeRole, CurrentStringRole, StateRole});
            emit timersChanged();
            emit timerStateChanged();
            break;
        }
    }
}

void TimerManager::updateClock(const QString& id, const QString& name, const QString& timezone, bool is24Hour, bool applyDST, const QString& formatString) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            m_timers[i].name = name;
            m_timers[i].type = Clock;
            m_timers[i].timezone = timezone;
            m_timers[i].is24Hour = is24Hour;
            m_timers[i].applyDST = applyDST;
            m_timers[i].formatString = formatString;
            refreshCachedTimeZone(m_timers[i]);
            calculateCurrentString(m_timers[i]);
            updateTickTimerState();
            emit dataChanged(index(i), index(i),
                             {NameRole, TypeRole, TimezoneRole, Is24HourRole, ApplyDSTRole, FormatStringRole, CurrentStringRole});
            emit timersChanged();
            emit timerStateChanged();
            break;
        }
    }
}

void TimerManager::removeTimer(const QString& id) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            beginRemoveRows(QModelIndex(), i, i);
            m_timers.removeAt(i);
            endRemoveRows();
            updateTickTimerState();
            emit timersChanged();
            emit timerStateChanged();
            break;
        }
    }
}

void TimerManager::moveTimer(int from, int to) {
    if (from < 0 || from >= m_timers.count() || to < 0 || to >= m_timers.count() || from == to) {
        return;
    }
    
    int modelTo = to > from ? to + 1 : to;
    beginMoveRows(QModelIndex(), from, from, QModelIndex(), modelTo);
    m_timers.move(from, to);
    endMoveRows();
    emit timersChanged();
}

void TimerManager::startTimer(const QString& id) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            if (m_timers[i].state != Running) {
                m_timers[i].state = Running;
                m_timers[i].lastStartTimeEpoch = QDateTime::currentMSecsSinceEpoch();
                
                if (m_timers[i].type == CountdownToTime) {
                    QDateTime now = QDateTime::currentDateTime();
                    QDateTime target(now.date(), m_timers[i].targetTime);
                    if (target <= now) {
                        target = target.addDays(1);
                    }
                    m_timers[i].targetDateTime = target;
                }
                
                calculateCurrentString(m_timers[i]);
                updateTickTimerState();
                emit dataChanged(index(i), index(i), {StateRole, CurrentStringRole});
                emit timerStateChanged();
            }
            break;
        }
    }
}

void TimerManager::stopTimer(const QString& id) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            if (m_timers[i].state == Running) {
                m_timers[i].state = Stopped;
                qint64 now = QDateTime::currentMSecsSinceEpoch();
                m_timers[i].accumulatedMs += (now - m_timers[i].lastStartTimeEpoch);
                calculateCurrentString(m_timers[i]);
                updateTickTimerState();
                emit dataChanged(index(i), index(i), {StateRole, CurrentStringRole});
                emit timerStateChanged();
            }
            break;
        }
    }
}

void TimerManager::resetTimer(const QString& id) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            m_timers[i].state = Stopped;
            m_timers[i].accumulatedMs = 0;
            m_timers[i].lastStartTimeEpoch = 0;
            if (m_timers[i].type != Clock) {
                m_timers[i].currentString = ""; // Clear string to hide on stage display
            } else {
                calculateCurrentString(m_timers[i]);
            }
            updateTickTimerState();
            emit dataChanged(index(i), index(i), {StateRole, CurrentStringRole});
            emit timerStateChanged();
            break;
        }
    }
}

bool TimerManager::adjustTimerDuration(const QString& id, qint64 deltaMs) {
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].id == id) {
            if (m_timers[i].type != CountdownDuration) {
                return false;
            }
            TimerData& t = m_timers[i];
            t.durationMs = std::max<qint64>(0, t.durationMs + deltaMs);
            if (t.state == Stopped) {
                t.accumulatedMs = std::min(t.accumulatedMs, t.durationMs);
            } else if (t.state == Expired) {
                if (t.durationMs > t.accumulatedMs) {
                    t.state = Stopped;
                    // Force calculateCurrentString to format the newly added remaining extension (e.g. 01:00)
                    t.currentString = QStringLiteral("dirty");
                } else {
                    t.accumulatedMs = t.durationMs;
                }
            }
            calculateCurrentString(t);
            updateTickTimerState();
            emit dataChanged(index(i), index(i), {DurationMsRole, StateRole, CurrentStringRole, IsNegativeRole});
            emit timersChanged();
            emit timerStateChanged();
            return true;
        }
    }
    return false;
}

QString TimerManager::getTimerString(const QString& id) const {
    for (const auto& t : m_timers) {
        if (t.id == id) {
            return t.currentString;
        }
    }
    return "";
}

void TimerManager::loadFromJson(const QJsonArray& json) {
    beginResetModel();
    m_timers.clear();
    for (const QJsonValue& val : json) {
        TimerData t = TimerData::fromJson(val.toObject());
        calculateCurrentString(t);
        m_timers.append(t);
    }
    endResetModel();
    updateTickTimerState();
    emit timerStateChanged();
}

QJsonArray TimerManager::saveToJson() const {
    QJsonArray arr;
    for (const auto& t : m_timers) {
        arr.append(t.toJson());
    }
    return arr;
}

QJsonArray TimerManager::toChromecastTimersJson() const {
    QJsonArray arr;
    const QDateTime nowLocal = QDateTime::currentDateTime();

    for (const auto& t : m_timers) {
        QJsonObject obj;
        obj[QStringLiteral("id")] = t.id;
        obj[QStringLiteral("name")] = t.name;

        QString stateStr = QStringLiteral("stopped");
        if (t.state == Running) stateStr = QStringLiteral("running");
        else if (t.state == Expired) stateStr = QStringLiteral("expired");
        obj[QStringLiteral("state")] = stateStr;

        if (t.type == Clock) {
            obj[QStringLiteral("type")] = QStringLiteral("clock");
            QDateTime zonedNow = nowLocal;
            QString resolvedTz;
            if (t.timezone == QLatin1String("UTC")) {
                zonedNow = QDateTime::currentDateTimeUtc();
                resolvedTz = QStringLiteral("UTC");
            } else if (t.cachedTimeZone.isValid()) {
                zonedNow = nowLocal.toTimeZone(t.cachedTimeZone);
                resolvedTz = QString::fromUtf8(t.cachedTimeZone.id());
            } else {
                resolvedTz = QString::fromUtf8(QTimeZone::systemTimeZoneId());
            }
            obj[QStringLiteral("timezone")] = resolvedTz;
            obj[QStringLiteral("utcOffsetSec")] = zonedNow.offsetFromUtc();
            obj[QStringLiteral("formatString")] = t.formatString.isEmpty() ? QStringLiteral("hh:mm:ss AP") : t.formatString;
            obj[QStringLiteral("is24Hour")] = t.is24Hour;
        } else if (t.type == Stopwatch) {
            obj[QStringLiteral("type")] = QStringLiteral("stopwatch");
            obj[QStringLiteral("accumulatedMs")] = static_cast<double>(t.accumulatedMs);
            obj[QStringLiteral("lastStartTimeEpoch")] = static_cast<double>(t.lastStartTimeEpoch);
            obj[QStringLiteral("visibleWhenStopped")] = !t.currentString.isEmpty();
        } else if (t.type == CountdownDuration) {
            obj[QStringLiteral("type")] = QStringLiteral("countdownDuration");
            obj[QStringLiteral("durationMs")] = static_cast<double>(t.durationMs);
            obj[QStringLiteral("accumulatedMs")] = static_cast<double>(t.accumulatedMs);
            obj[QStringLiteral("lastStartTimeEpoch")] = static_cast<double>(t.lastStartTimeEpoch);
            const qint64 remainingAtStart = t.durationMs - t.accumulatedMs;
            obj[QStringLiteral("endEpochMs")] = static_cast<double>(t.lastStartTimeEpoch + remainingAtStart);
            obj[QStringLiteral("visibleWhenStopped")] = !t.currentString.isEmpty();
        } else if (t.type == CountdownToTime) {
            obj[QStringLiteral("type")] = QStringLiteral("countdownToTime");
            obj[QStringLiteral("endEpochMs")] = static_cast<double>(t.targetDateTime.isValid()
                ? t.targetDateTime.toMSecsSinceEpoch()
                : 0);
            obj[QStringLiteral("visibleWhenStopped")] = false;
        }

        arr.append(obj);
    }
    return arr;
}

void TimerManager::calculateCurrentString(TimerData& t) {
    if (t.state == Stopped && t.currentString == "" && t.type != Clock && t.type != CountdownToTime) {
        // If it's stopped and cleared (reset or expired), stay cleared
        return;
    }

    if (t.type == Clock) {
        QDateTime now = (t.timezone == QLatin1String("UTC"))
            ? QDateTime::currentDateTimeUtc()
            : QDateTime::currentDateTime();
        if (t.timezone != QLatin1String("UTC") && t.cachedTimeZone.isValid()) {
            now = now.toTimeZone(t.cachedTimeZone);
        }
        QString newString = now.toString(t.formatString);
        if (t.currentString != newString) {
            t.currentString = newString;
        }
        return;
    }

    qint64 totalElapsedMs = t.accumulatedMs;
    if (t.state == Running && t.type != CountdownToTime) {
        totalElapsedMs += (QDateTime::currentMSecsSinceEpoch() - t.lastStartTimeEpoch);
    }

    qint64 timeMs = 0;
    t.isNegative = false;

    if (t.type == Stopwatch) {
        timeMs = totalElapsedMs;
    } else if (t.type == CountdownDuration) {
        timeMs = t.durationMs - totalElapsedMs;
        if (timeMs <= 0) {
            t.state = Expired;
            t.accumulatedMs = t.durationMs;
            t.lastStartTimeEpoch = 0;
            t.currentString = ""; // Hide when expired
            return;
        }
    } else if (t.type == CountdownToTime) {
        if (t.state == Stopped || t.state == Expired) {
            t.currentString = "";
            return;
        }

        QDateTime now = QDateTime::currentDateTime();
        qint64 secsTo = now.secsTo(t.targetDateTime);
        if (secsTo <= 0) {
            t.state = Expired;
            t.currentString = ""; // Hide when expired
            return;
        } else {
            timeMs = secsTo * 1000;
        }
    }

    qint64 totalSecs = timeMs / 1000;
    qint64 hours = totalSecs / 3600;
    qint64 mins = (totalSecs % 3600) / 60;
    qint64 secs = totalSecs % 60;

    QString newString;
    if (t.isNegative) newString += "-";
    
    if (hours > 0) {
        newString += QString::asprintf("%02lld:%02lld:%02lld", hours, mins, secs);
    } else {
        newString += QString::asprintf("%02lld:%02lld", mins, secs);
    }

    if (timeMs == 0 && t.type != Clock) {
        newString = "";
    }

    if (t.currentString != newString) {
        t.currentString = newString;
    }
}

void TimerManager::tick() {
    bool anyTicked = false;
    bool anyStateChanged = false;
    for (int i = 0; i < m_timers.count(); ++i) {
        if (m_timers[i].state == Running || m_timers[i].type == Clock) {
            const QString oldString = m_timers[i].currentString;
            const bool oldNegative = m_timers[i].isNegative;
            const TimerState oldState = m_timers[i].state;
            calculateCurrentString(m_timers[i]);

            QList<int> changedRoles;
            if (oldString != m_timers[i].currentString) changedRoles.append(CurrentStringRole);
            if (oldNegative != m_timers[i].isNegative) changedRoles.append(IsNegativeRole);
            if (oldState != m_timers[i].state) {
                changedRoles.append(StateRole);
                anyStateChanged = true;
            }
            if (!changedRoles.isEmpty()) {
                emit dataChanged(index(i), index(i), changedRoles);
                anyTicked = true;
            }
        }
    }
    if (anyTicked) {
        emit timerTicked();
    }
    if (anyStateChanged) {
        updateTickTimerState();
        emit timerStateChanged();
    }
}



QJsonObject TimerManager::getTimer(const QString& id) const {
    for (const auto& t : m_timers) {
        if (t.id == id) {
            return t.toJson();
        }
    }
    return QJsonObject();
}
