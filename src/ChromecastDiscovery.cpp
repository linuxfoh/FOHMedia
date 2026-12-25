#include "../inc/ChromecastDiscovery.h"

#include <QDateTime>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QSet>
#include <QtEndian>
#include <QVariantMap>

namespace {

constexpr quint16 kMdnsPort = 5353;
const QHostAddress kMdnsMulticastAddr(QStringLiteral("224.0.0.251"));
constexpr quint16 kDnsTypeA   = 1;
constexpr quint16 kDnsTypePtr = 12;
constexpr quint16 kDnsTypeTxt = 16;
constexpr quint16 kDnsTypeSrv = 33;
constexpr qint64 kCacheEntryTtlMs = 5 * 60 * 1000; // 5 minutes
constexpr int kMaxPendingInstances = 256;
constexpr int kMaxHostAddresses = 256;

bool readUint16BE(const QByteArray& data, qsizetype& pos, quint16& out) {
    if (pos + 2 > data.size()) return false;
    out = qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + pos));
    pos += 2;
    return true;
}

bool readUint32BE(const QByteArray& data, qsizetype& pos, quint32& out) {
    if (pos + 4 > data.size()) return false;
    out = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + pos));
    pos += 4;
    return true;
}

/// Parse an RFC 1035 domain name with pointer-compression support and loop protection.
bool readDnsName(const QByteArray& data, qsizetype& pos, QString& outName) {
    outName.clear();
    QStringList labels;
    qsizetype cursor = pos;
    bool jumped = false;
    int jumps = 0;
    constexpr int kMaxJumps = 16;

    while (cursor < data.size()) {
        const auto len = static_cast<uchar>(data[cursor]);
        if (len == 0) {
            if (!jumped) {
                pos = cursor + 1;
            }
            outName = labels.join(QLatin1Char('.'));
            return true;
        }
        if ((len & 0xC0) == 0xC0) {
            if (cursor + 1 >= data.size()) return false;
            const auto offset = static_cast<qsizetype>(((len & 0x3F) << 8) | static_cast<uchar>(data[cursor + 1]));
            if (offset >= data.size() || ++jumps > kMaxJumps) {
                return false;
            }
            if (!jumped) {
                pos = cursor + 2;
                jumped = true;
            }
            cursor = offset;
            continue;
        }
        if ((len & 0xC0) != 0) {
            return false; // Reserved label bits
        }
        ++cursor;
        if (cursor + len > data.size()) return false;
        labels.append(QString::fromUtf8(data.constData() + cursor, static_cast<qsizetype>(len)));
        cursor += len;
    }
    return false;
}

void appendDnsLabel(QByteArray& out, const QByteArray& label) {
    out.append(static_cast<char>(label.size() & 0xFF));
    out.append(label);
}

} // namespace

ChromecastDiscovery::ChromecastDiscovery(QObject* parent)
    : QAbstractListModel(parent)
{
    m_rescanTimer = new QTimer(this);
    m_rescanTimer->setInterval(30000);
    connect(m_rescanTimer, &QTimer::timeout, this, &ChromecastDiscovery::onPeriodicScan);
}

ChromecastDiscovery::~ChromecastDiscovery() {
    stop();
}

int ChromecastDiscovery::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_devices.size());
}

QVariant ChromecastDiscovery::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_devices.size()) {
        return {};
    }
    const auto& dev = m_devices.at(index.row());
    switch (role) {
        case IdRole:           return dev.id;
        case NameRole:         return dev.friendlyName;
        case ModelRole:        return dev.modelName;
        case HostRole:         return dev.host;
        case PortRole:         return dev.port;
        case Qt::DisplayRole:
        case DisplayLabelRole: {
            const QString label = dev.friendlyName.isEmpty() ? dev.host : dev.friendlyName;
            if (!dev.modelName.isEmpty()) {
                return QStringLiteral("%1 (%2 - %3)").arg(label, dev.modelName, dev.host);
            }
            return QStringLiteral("%1 (%2)").arg(label, dev.host);
        }
    }
    return {};
}

QHash<int, QByteArray> ChromecastDiscovery::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[IdRole]           = "id";
    roles[NameRole]         = "name";
    roles[ModelRole]        = "model";
    roles[HostRole]         = "host";
    roles[PortRole]         = "port";
    roles[DisplayLabelRole] = "displayLabel";
    return roles;
}

QStringList ChromecastDiscovery::displayLabels() const {
    QStringList labels;
    labels.reserve(m_devices.size());
    for (const auto& dev : m_devices) {
        const QString label = dev.friendlyName.isEmpty() ? dev.host : dev.friendlyName;
        if (!dev.modelName.isEmpty()) {
            labels.append(QStringLiteral("%1 (%2 - %3)").arg(label, dev.modelName, dev.host));
        } else {
            labels.append(QStringLiteral("%1 (%2)").arg(label, dev.host));
        }
    }
    return labels;
}

QVariantMap ChromecastDiscovery::deviceAt(int index) const {
    QVariantMap map;
    if (index < 0 || index >= m_devices.size()) return map;
    const auto& dev = m_devices.at(index);
    map[QStringLiteral("id")]    = dev.id;
    map[QStringLiteral("name")]  = dev.friendlyName.isEmpty() ? dev.host : dev.friendlyName;
    map[QStringLiteral("model")] = dev.modelName;
    map[QStringLiteral("host")]  = dev.host;
    map[QStringLiteral("port")]  = static_cast<int>(dev.port);
    return map;
}

QByteArray ChromecastDiscovery::buildGoogleCastPtrQuery() {
    QByteArray pkt;
    pkt.reserve(64);
    // DNS Header: ID=0, Flags=0 (standard query), QDCOUNT=1, ANCOUNT=0, NSCOUNT=0, ARCOUNT=0
    const char header[12] = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
    pkt.append(header, 12);

    // QNAME: _googlecast._tcp.local.
    appendDnsLabel(pkt, QByteArrayLiteral("_googlecast"));
    appendDnsLabel(pkt, QByteArrayLiteral("_tcp"));
    appendDnsLabel(pkt, QByteArrayLiteral("local"));
    pkt.append('\0');

    // QTYPE = PTR (12), QCLASS = IN | QU unicast-response bit (0x8001)
    char tail[4];
    qToBigEndian<quint16>(kDnsTypePtr, reinterpret_cast<uchar*>(tail));
    qToBigEndian<quint16>(0x8001, reinterpret_cast<uchar*>(tail + 2));
    pkt.append(tail, 4);
    return pkt;
}

void ChromecastDiscovery::start() {
    if (m_scanning) {
        scanNow();
        return;
    }

    // 1. Multicast listener socket on 224.0.0.251:5353
    m_multicastSocket = new QUdpSocket(this);
    if (m_multicastSocket->bind(QHostAddress::AnyIPv4, kMdnsPort,
                                QAbstractSocket::ShareAddress | QAbstractSocket::ReuseAddressHint)) {
        m_multicastSocket->setSocketOption(QAbstractSocket::MulticastTtlOption, 255);
        bool joinedAny = false;
        const auto ifaces = QNetworkInterface::allInterfaces();
        for (const QNetworkInterface& iface : ifaces) {
            if (!iface.isValid()) continue;
            const auto flags = iface.flags();
            if (!(flags & QNetworkInterface::IsUp) ||
                !(flags & QNetworkInterface::IsRunning) ||
                !(flags & QNetworkInterface::CanMulticast) ||
                (flags & QNetworkInterface::IsLoopBack)) {
                continue;
            }
            if (m_multicastSocket->joinMulticastGroup(kMdnsMulticastAddr, iface)) {
                joinedAny = true;
            }
        }
        if (!joinedAny) {
            m_multicastSocket->joinMulticastGroup(kMdnsMulticastAddr);
        }
        connect(m_multicastSocket, &QIODevice::readyRead, this, &ChromecastDiscovery::onReadyRead);
    } else {
        m_multicastSocket->deleteLater();
        m_multicastSocket = nullptr;
    }

    // 2. Ephemeral-port unicast query socket (receives QU unicast replies reliably even if :5353 is busy)
    m_querySocket = new QUdpSocket(this);
    if (m_querySocket->bind(QHostAddress::AnyIPv4, 0)) {
        m_querySocket->setSocketOption(QAbstractSocket::MulticastTtlOption, 255);
        connect(m_querySocket, &QIODevice::readyRead, this, &ChromecastDiscovery::onReadyRead);
    } else {
        m_querySocket->deleteLater();
        m_querySocket = nullptr;
    }

    m_scanning = true;
    emit scanningChanged();
    m_rescanTimer->start();
    scanNow();
}

void ChromecastDiscovery::stop() {
    m_rescanTimer->stop();
    if (m_multicastSocket) {
        m_multicastSocket->close();
        m_multicastSocket->deleteLater();
        m_multicastSocket = nullptr;
    }
    if (m_querySocket) {
        m_querySocket->close();
        m_querySocket->deleteLater();
        m_querySocket = nullptr;
    }
    if (m_scanning) {
        m_scanning = false;
        emit scanningChanged();
    }
}

void ChromecastDiscovery::scanNow() {
    if (!m_scanning) {
        start();
        return;
    }

    const QByteArray query = buildGoogleCastPtrQuery();
    const auto ifaces = QNetworkInterface::allInterfaces();
    bool sentPerIface = false;

    auto sendOnSocket = [&](QUdpSocket* sock) {
        if (!sock) return;
        for (const QNetworkInterface& iface : ifaces) {
            if (!iface.isValid()) continue;
            const auto flags = iface.flags();
            if (!(flags & QNetworkInterface::IsUp) ||
                !(flags & QNetworkInterface::IsRunning) ||
                !(flags & QNetworkInterface::CanMulticast) ||
                (flags & QNetworkInterface::IsLoopBack)) {
                continue;
            }
            sock->setMulticastInterface(iface);
            sock->writeDatagram(query, kMdnsMulticastAddr, kMdnsPort);
            sentPerIface = true;
        }
        if (!sentPerIface) {
            sock->writeDatagram(query, kMdnsMulticastAddr, kMdnsPort);
        }
    };

    sendOnSocket(m_querySocket);
    sendOnSocket(m_multicastSocket);
}

void ChromecastDiscovery::onPeriodicScan() {
    if (m_scanning) {
        pruneStaleEntries(QDateTime::currentMSecsSinceEpoch());
        scanNow();
    }
}

void ChromecastDiscovery::pruneStaleEntries(qint64 nowMs) {
    for (auto it = m_instances.begin(); it != m_instances.end();) {
        if (nowMs - it.value().lastSeenMs > kCacheEntryTtlMs) {
            it = m_instances.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = m_hostAddresses.begin(); it != m_hostAddresses.end();) {
        if (nowMs - it.value().lastSeenMs > kCacheEntryTtlMs) {
            it = m_hostAddresses.erase(it);
        } else {
            ++it;
        }
    }
}

void ChromecastDiscovery::onReadyRead() {
    readPendingFromSocket(m_multicastSocket);
    readPendingFromSocket(m_querySocket);
}

void ChromecastDiscovery::readPendingFromSocket(QUdpSocket* socket) {
    if (!socket) return;
    while (socket->hasPendingDatagrams()) {
        QByteArray datagram;
        datagram.resize(static_cast<qsizetype>(socket->pendingDatagramSize()));
        socket->readDatagram(datagram.data(), datagram.size());
        processDatagram(datagram);
    }
}

void ChromecastDiscovery::processDatagram(const QByteArray& datagram) {
    if (datagram.size() < 12) return;

    qsizetype pos = 0;
    quint16 id = 0, flags = 0, qdCount = 0, anCount = 0, nsCount = 0, arCount = 0;
    if (!readUint16BE(datagram, pos, id) ||
        !readUint16BE(datagram, pos, flags) ||
        !readUint16BE(datagram, pos, qdCount) ||
        !readUint16BE(datagram, pos, anCount) ||
        !readUint16BE(datagram, pos, nsCount) ||
        !readUint16BE(datagram, pos, arCount)) {
        return;
    }

    // Only parse responses (QR bit 0x8000 set)
    if ((flags & 0x8000) == 0) return;

    // Skip questions
    for (quint16 i = 0; i < qdCount; ++i) {
        QString qName;
        quint16 qType = 0, qClass = 0;
        if (!readDnsName(datagram, pos, qName) ||
            !readUint16BE(datagram, pos, qType) ||
            !readUint16BE(datagram, pos, qClass)) {
            return;
        }
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const int totalRecords = static_cast<int>(anCount) + static_cast<int>(nsCount) + static_cast<int>(arCount);
    QList<QString> touchedInstances;
    QHash<QString, QString> packetARecords;

    for (int i = 0; i < totalRecords; ++i) {
        QString rrName;
        quint16 rrType = 0, rrClass = 0, rdLength = 0;
        quint32 ttl = 0;
        if (!readDnsName(datagram, pos, rrName) ||
            !readUint16BE(datagram, pos, rrType) ||
            !readUint16BE(datagram, pos, rrClass) ||
            !readUint32BE(datagram, pos, ttl) ||
            !readUint16BE(datagram, pos, rdLength)) {
            break;
        }
        if (pos + rdLength > datagram.size()) break;

        const qsizetype rdataStart = pos;
        const qsizetype rdataEnd = pos + rdLength;
        const QString lowerName = rrName.toLower();

        if (rrType == kDnsTypePtr && lowerName == QLatin1String("_googlecast._tcp.local")) {
            QString instanceName;
            qsizetype rpos = rdataStart;
            if (readDnsName(datagram, rpos, instanceName) && !instanceName.isEmpty()) {
                const QString key = instanceName.toLower();
                if (m_instances.contains(key) || m_instances.size() < kMaxPendingInstances) {
                    PendingInstance& inst = m_instances[key];
                    inst.instanceName = instanceName;
                    inst.lastSeenMs = nowMs;
                    touchedInstances.append(key);
                }
            }
        } else if (rrType == kDnsTypeSrv && lowerName.endsWith(QLatin1String("._googlecast._tcp.local"))) {
            qsizetype rpos = rdataStart;
            quint16 priority = 0, weight = 0, port = 0;
            QString targetHost;
            if (readUint16BE(datagram, rpos, priority) &&
                readUint16BE(datagram, rpos, weight) &&
                readUint16BE(datagram, rpos, port) &&
                readDnsName(datagram, rpos, targetHost)) {
                if (m_instances.contains(lowerName) || m_instances.size() < kMaxPendingInstances) {
                    PendingInstance& inst = m_instances[lowerName];
                    if (inst.instanceName.isEmpty()) inst.instanceName = rrName;
                    inst.targetHost = targetHost;
                    inst.port = (port == 0 ? 8009 : port);
                    inst.lastSeenMs = nowMs;
                    touchedInstances.append(lowerName);
                }
            }
        } else if (rrType == kDnsTypeTxt && lowerName.endsWith(QLatin1String("._googlecast._tcp.local"))) {
            if (m_instances.contains(lowerName) || m_instances.size() < kMaxPendingInstances) {
                PendingInstance& inst = m_instances[lowerName];
                if (inst.instanceName.isEmpty()) inst.instanceName = rrName;
                inst.lastSeenMs = nowMs;

                qsizetype rpos = rdataStart;
                while (rpos < rdataEnd) {
                    const auto txtLen = static_cast<uchar>(datagram[rpos++]);
                    if (rpos + txtLen > rdataEnd) break;
                    const QString entry = QString::fromUtf8(datagram.constData() + rpos, static_cast<qsizetype>(txtLen));
                    rpos += txtLen;
                    const qsizetype eq = entry.indexOf(QLatin1Char('='));
                    if (eq > 0) {
                        const QString k = entry.left(eq);
                        const QString v = entry.mid(eq + 1);
                        if (k == QLatin1String("id")) {
                            inst.id = v;
                        } else if (k == QLatin1String("fn")) {
                            inst.friendlyName = v;
                        } else if (k == QLatin1String("md")) {
                            inst.modelName = v;
                        }
                    }
                }
                touchedInstances.append(lowerName);
            }
        } else if (rrType == kDnsTypeA && rdLength == 4) {
            const quint32 ipv4 = qFromBigEndian<quint32>(
                reinterpret_cast<const uchar*>(datagram.constData() + rdataStart));
            const QString ipStr = QHostAddress(ipv4).toString();
            if (!ipStr.isEmpty()) {
                packetARecords.insert(lowerName, ipStr);
            }
        }

        pos = rdataEnd;
    }

    // Only retain A-records belonging to known Google Cast target hosts (or carried alongside a Google Cast record),
    // preventing unrelated LAN mDNS chatter (AirPlay, printers, etc.) from growing m_hostAddresses unboundedly.
    bool aRecordUpdated = false;
    if (!packetARecords.isEmpty()) {
        const bool packetHasCastRecord = !touchedInstances.isEmpty();
        for (auto it = packetARecords.constBegin(); it != packetARecords.constEnd(); ++it) {
            bool relevant = packetHasCastRecord;
            if (!relevant) {
                for (const auto& inst : m_instances) {
                    if (inst.targetHost.compare(it.key(), Qt::CaseInsensitive) == 0) {
                        relevant = true;
                        break;
                    }
                }
            }
            if (!relevant) {
                continue;
            }
            // Evict any stale hostname previously cached at this unicast IPv4 address (DHCP reassignment)
            for (auto hIt = m_hostAddresses.begin(); hIt != m_hostAddresses.end();) {
                if (hIt.key() != it.key() && hIt.value().ip == it.value()) {
                    hIt = m_hostAddresses.erase(hIt);
                } else {
                    ++hIt;
                }
            }
            if (m_hostAddresses.contains(it.key()) || m_hostAddresses.size() < kMaxHostAddresses) {
                m_hostAddresses.insert(it.key(), HostAddressEntry{it.value(), nowMs});
                aRecordUpdated = true;
            }
        }
    }

    QSet<QString> keysToResolve(touchedInstances.constBegin(), touchedInstances.constEnd());
    if (aRecordUpdated) {
        for (auto it = m_instances.constBegin(); it != m_instances.constEnd(); ++it) {
            if (packetARecords.contains(it.value().targetHost.toLower())) {
                keysToResolve.insert(it.key());
            }
        }
    }
    for (const QString& key : keysToResolve) {
        if (m_instances.contains(key)) {
            resolveAndUpsert(m_instances.value(key));
        }
    }
}

void ChromecastDiscovery::resolveAndUpsert(const PendingInstance& inst) {
    if (inst.targetHost.isEmpty()) return;
    const auto hostIt = m_hostAddresses.constFind(inst.targetHost.toLower());
    if (hostIt == m_hostAddresses.constEnd() || hostIt->ip.isEmpty()) return;
    const QString& ip = hostIt->ip;

    DiscoveredChromecast dev;
    dev.id = inst.id.isEmpty() ? QStringLiteral("%1:%2").arg(ip).arg(inst.port) : inst.id;
    dev.friendlyName = inst.friendlyName;
    if (dev.friendlyName.isEmpty()) {
        // Fallback: strip "._googlecast._tcp.local" from instanceName
        const qsizetype suffixIdx = inst.instanceName.indexOf(QLatin1String("._googlecast"), 0, Qt::CaseInsensitive);
        dev.friendlyName = (suffixIdx > 0) ? inst.instanceName.left(suffixIdx) : ip;
    }
    dev.modelName = inst.modelName;
    dev.host = ip;
    dev.port = inst.port == 0 ? 8009 : inst.port;
    dev.lastSeenMs = inst.lastSeenMs;

    upsertDevice(dev);
}

void ChromecastDiscovery::upsertDevice(const DiscoveredChromecast& dev) {
    int idIdx = -1;
    int epIdx = -1;
    for (int i = 0; i < m_devices.size(); ++i) {
        if (idIdx < 0 && !dev.id.isEmpty() && m_devices[i].id == dev.id) {
            idIdx = i;
        }
        if (epIdx < 0 && m_devices[i].host == dev.host && m_devices[i].port == dev.port) {
            epIdx = i;
        }
    }

    if (idIdx >= 0 && epIdx >= 0 && idIdx != epIdx) {
        beginRemoveRows(QModelIndex(), epIdx, epIdx);
        m_devices.removeAt(epIdx);
        endRemoveRows();
        if (epIdx < idIdx) {
            --idIdx;
        }
        m_devices[idIdx] = dev;
        emit dataChanged(index(idIdx, 0), index(idIdx, 0));
        emit devicesChanged();
        return;
    }

    const int matchIdx = (idIdx >= 0) ? idIdx : epIdx;
    if (matchIdx >= 0) {
        const bool changed = (m_devices[matchIdx].id != dev.id ||
                              m_devices[matchIdx].friendlyName != dev.friendlyName ||
                              m_devices[matchIdx].modelName != dev.modelName ||
                              m_devices[matchIdx].host != dev.host ||
                              m_devices[matchIdx].port != dev.port);
        m_devices[matchIdx] = dev;
        if (changed) {
            emit dataChanged(index(matchIdx, 0), index(matchIdx, 0));
            emit devicesChanged();
        }
        return;
    }

    const int row = static_cast<int>(m_devices.size());
    beginInsertRows(QModelIndex(), row, row);
    m_devices.append(dev);
    endInsertRows();
    emit devicesChanged();
    emit deviceDiscovered(dev);
}
