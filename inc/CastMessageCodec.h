#pragma once

#include <QByteArray>
#include <QString>
#include <cstdint>

struct CastMessage {
    enum class ProtocolVersion : uint32_t {
        CastV2_1_0 = 0
    };

    enum class PayloadType : uint32_t {
        String = 0,
        Binary = 1
    };

    ProtocolVersion protocolVersion = ProtocolVersion::CastV2_1_0;
    QString sourceId;
    QString destinationId;
    QString namespaceName;
    PayloadType payloadType = PayloadType::String;
    QString payloadUtf8;
    QByteArray payloadBinary;
};

namespace CastMessageCodec {

static constexpr uint32_t kMaxFrameSize = 1024 * 1024; // 1 MiB safety cap

/// Encode CastMessage into raw Protobuf wire bytes (no length prefix).
QByteArray encode(const CastMessage& msg);

/// Decode raw Protobuf wire bytes into a CastMessage.
bool decode(const QByteArray& data, CastMessage& outMsg, QString* error = nullptr);

/// Encode CastMessage and prepend 4-byte big-endian length header for CastV2 TLS framing.
QByteArray framePacket(const CastMessage& msg);

/// Fast-path: frame a pre-serialized UTF-8 JSON payload directly without QByteArray<->QString conversion.
QByteArray frameUtf8Packet(const QByteArray& sourceIdUtf8,
                           const QByteArray& destinationIdUtf8,
                           const QByteArray& namespaceUtf8,
                           const QByteArray& payloadUtf8);

/// Try to extract one complete length-prefixed CastMessage from a streaming receive buffer.
/// Returns true if a complete message was extracted and removed from `buffer`.
/// Returns false if more bytes are needed OR on protocol error (sets `error` non-empty on error).
bool tryUnframePacket(QByteArray& buffer, CastMessage& outMsg, QString* error = nullptr);

} // namespace CastMessageCodec
