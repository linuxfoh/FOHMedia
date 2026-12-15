#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QString>
#include <QTimer>
#include <QUdpSocket>

struct DiscoveredChromecast {
    QString id;
    QString friendlyName;
    QString modelName;
    QString host;
    quint16 port = 8009;
    qint64 lastSeenMs = 0;
};

class ChromecastDiscovery : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool scanning READ isScanning NOTIFY scanningChanged)
    Q_PROPERTY(int count READ count NOTIFY devicesChanged)
    Q_PROPERTY(QStringList displayLabels READ displayLabels NOTIFY devicesChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        ModelRole,
        HostRole,
        PortRole,
        DisplayLabelRole
    };

    explicit ChromecastDiscovery(QObject* parent = nullptr);
    ~ChromecastDiscovery() override;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool isScanning() const { return m_scanning; }
    int count() const { return static_cast<int>(m_devices.size()); }
    QStringList displayLabels() const;
    QList<DiscoveredChromecast> devices() const { return m_devices; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void scanNow();
    Q_INVOKABLE QVariantMap deviceAt(int index) const;

    /// Parse a raw mDNS DNS response datagram (exposed for deterministic unit testing).
    void processDatagram(const QByteArray& datagram);

    /// Build a standard RFC 6762 PTR query packet for _googlecast._tcp.local.
    static QByteArray buildGoogleCastPtrQuery();

signals:
    void scanningChanged();
    void devicesChanged();
    void deviceDiscovered(const DiscoveredChromecast& device);

private slots:
    void onReadyRead();
    void onPeriodicScan();

private:
    struct PendingInstance {
        QString instanceName;
        QString targetHost;
        quint16 port = 8009;
        QString id;
        QString friendlyName;
        QString modelName;
        qint64 lastSeenMs = 0;
    };

    struct HostAddressEntry {
        QString ip;
        qint64 lastSeenMs = 0;
    };

    void readPendingFromSocket(QUdpSocket* socket);
    void resolveAndUpsert(const PendingInstance& inst);
    void upsertDevice(const DiscoveredChromecast& dev);
    void pruneStaleEntries(qint64 nowMs);

    QUdpSocket* m_multicastSocket = nullptr;
    QUdpSocket* m_querySocket = nullptr;
    QTimer* m_rescanTimer = nullptr;
    bool m_scanning = false;

    QList<DiscoveredChromecast> m_devices;
    QHash<QString, PendingInstance> m_instances;        // key: lowercase instanceName
    QHash<QString, HostAddressEntry> m_hostAddresses;   // key: lowercase targetHost -> IPv4 + timestamp
};
