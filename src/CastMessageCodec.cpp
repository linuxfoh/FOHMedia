#include "../inc/CastMessageCodec.h"

#include <QtEndian>
#include <cstring>

namespace CastMessageCodec {

namespace {

void appendVarint(QByteArray& out, uint64_t value) {
    while (value >= 0x80) {
        out.append(static_cast<char>((value & 0x7F) | 0x80));
        value >>= 7;
    }
    out.append(static_cast<char>(value & 0x7F));
}

void appendKey(QByteArray& out, uint32_t fieldNumber, uint32_t wireType) {
    appendVarint(out, (static_cast<uint64_t>(fieldNumber) << 3) | (wireType & 0x07));
}

void appendLengthDelimited(QByteArray& out, uint32_t fieldNumber, const QByteArray& bytes) {
    appendKey(out, fieldNumber, 2);
    appendVarint(out, static_cast<uint64_t>(bytes.size()));
    out.append(bytes);
}

bool readVarint(const uchar* data, qsizetype size, qsizetype& pos, uint64_t& outValue) {
    outValue = 0;
    int shift = 0;
    while (pos < size) {
        uchar byte = data[pos++];
        outValue |= static_cast<uint64_t>(byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            return true;
        }
        shift += 7;
        if (shift >= 64) {
            return false;
        }
    }
    return false;
}

bool skipField(const uchar* data, qsizetype size, qsizetype& pos, uint32_t wireType) {
    uint64_t val = 0;
    switch (wireType) {
        case 0: // varint
            return readVarint(data, size, pos, val);
        case 1: // 64-bit
            if (size - pos < 8) return false;
            pos += 8;
            return true;
        case 2: // length-delimited
            if (!readVarint(data, size, pos, val)) return false;
            if (val > static_cast<uint64_t>(size - pos)) return false;
            pos += static_cast<qsizetype>(val);
            return true;
        case 5: // 32-bit
            if (size - pos < 4) return false;
            pos += 4;
            return true;
        default:
            return false;
    }
}

} // namespace

QByteArray encode(const CastMessage& msg) {
    QByteArray out;
    out.reserve(128 + msg.payloadUtf8.size() + msg.payloadBinary.size());

    // Field 1: required ProtocolVersion protocol_version = 1 (varint)
    appendKey(out, 1, 0);
    appendVarint(out, static_cast<uint64_t>(msg.protocolVersion));

    // Field 2: required string source_id = 2
    appendLengthDelimited(out, 2, msg.sourceId.toUtf8());

    // Field 3: required string destination_id = 3
    appendLengthDelimited(out, 3, msg.destinationId.toUtf8());

    // Field 4: required string namespace = 4
    appendLengthDelimited(out, 4, msg.namespaceName.toUtf8());

    // Field 5: required PayloadType payload_type = 5 (varint)
    appendKey(out, 5, 0);
    appendVarint(out, static_cast<uint64_t>(msg.payloadType));

    // Field 6 / 7: optional payload
    if (msg.payloadType == CastMessage::PayloadType::String) {
        appendLengthDelimited(out, 6, msg.payloadUtf8.toUtf8());
    } else {
        appendLengthDelimited(out, 7, msg.payloadBinary);
    }

    return out;
}

bool decode(const QByteArray& data, CastMessage& outMsg, QString* error) {
    outMsg = CastMessage{};
    const auto* bytes = reinterpret_cast<const uchar*>(data.constData());
    const qsizetype size = data.size();
    qsizetype pos = 0;

    bool hasProtocolVersion = false;
    bool hasSourceId = false;
    bool hasDestinationId = false;
    bool hasNamespace = false;
    bool hasPayloadType = false;

    while (pos < size) {
        uint64_t tag = 0;
        if (!readVarint(bytes, size, pos, tag)) {
            if (error) *error = "Truncated protobuf tag";
            return false;
        }

        const auto fieldNumber = static_cast<uint32_t>(tag >> 3);
        const auto wireType = static_cast<uint32_t>(tag & 0x07);

        switch (fieldNumber) {
            case 1: { // protocol_version
                if (wireType != 0) {
                    if (error) *error = "Invalid wire type for protocol_version";
                    return false;
                }
                uint64_t v = 0;
                if (!readVarint(bytes, size, pos, v)) {
                    if (error) *error = "Truncated protocol_version";
                    return false;
                }
                outMsg.protocolVersion = static_cast<CastMessage::ProtocolVersion>(v);
                hasProtocolVersion = true;
                break;
            }
            case 2: // source_id
            case 3: // destination_id
            case 4: // namespace
            case 6: // payload_utf8
            case 7: { // payload_binary
                if (wireType != 2) {
                    if (error) *error = QString("Invalid wire type for field %1").arg(fieldNumber);
                    return false;
                }
                uint64_t len = 0;
                if (!readVarint(bytes, size, pos, len) || len > static_cast<uint64_t>(size - pos)) {
                    if (error) *error = QString("Truncated length-delimited field %1").arg(fieldNumber);
                    return false;
                }
                const auto sliceLen = static_cast<qsizetype>(len);
                const char* slicePtr = data.constData() + pos;
                pos += sliceLen;

                if (fieldNumber == 2) {
                    outMsg.sourceId = QString::fromUtf8(slicePtr, sliceLen);
                    hasSourceId = true;
                } else if (fieldNumber == 3) {
                    outMsg.destinationId = QString::fromUtf8(slicePtr, sliceLen);
                    hasDestinationId = true;
                } else if (fieldNumber == 4) {
                    outMsg.namespaceName = QString::fromUtf8(slicePtr, sliceLen);
                    hasNamespace = true;
                } else if (fieldNumber == 6) {
                    outMsg.payloadUtf8 = QString::fromUtf8(slicePtr, sliceLen);
                } else if (fieldNumber == 7) {
                    outMsg.payloadBinary = QByteArray(slicePtr, sliceLen);
                }
                break;
            }
            case 5: { // payload_type
                if (wireType != 0) {
                    if (error) *error = "Invalid wire type for payload_type";
                    return false;
                }
                uint64_t v = 0;
                if (!readVarint(bytes, size, pos, v)) {
                    if (error) *error = "Truncated payload_type";
                    return false;
                }
                outMsg.payloadType = static_cast<CastMessage::PayloadType>(v);
                hasPayloadType = true;
                break;
            }
            default: {
                if (!skipField(bytes, size, pos, wireType)) {
                    if (error) *error = QString("Failed to skip unknown field %1").arg(fieldNumber);
                    return false;
                }
                break;
            }
        }
    }

    if (!hasProtocolVersion || !hasSourceId || !hasDestinationId || !hasNamespace || !hasPayloadType) {
        if (error) *error = "Missing required CastMessage fields";
        return false;
    }

    return true;
}

QByteArray framePacket(const CastMessage& msg) {
    QByteArray payload = encode(msg);
    QByteArray framed;
    framed.resize(4 + payload.size());
    qToBigEndian<quint32>(static_cast<quint32>(payload.size()), reinterpret_cast<uchar*>(framed.data()));
    if (!payload.isEmpty()) {
        std::memcpy(framed.data() + 4, payload.constData(), static_cast<size_t>(payload.size()));
    }
    return framed;
}

QByteArray frameUtf8Packet(const QByteArray& sourceIdUtf8,
                           const QByteArray& destinationIdUtf8,
                           const QByteArray& namespaceUtf8,
                           const QByteArray& payloadUtf8) {
    QByteArray body;
    body.reserve(32 + sourceIdUtf8.size() + destinationIdUtf8.size() + namespaceUtf8.size() + payloadUtf8.size());

    appendKey(body, 1, 0);
    appendVarint(body, static_cast<uint64_t>(CastMessage::ProtocolVersion::CastV2_1_0));
    appendLengthDelimited(body, 2, sourceIdUtf8);
    appendLengthDelimited(body, 3, destinationIdUtf8);
    appendLengthDelimited(body, 4, namespaceUtf8);
    appendKey(body, 5, 0);
    appendVarint(body, static_cast<uint64_t>(CastMessage::PayloadType::String));
    appendLengthDelimited(body, 6, payloadUtf8);

    QByteArray framed;
    framed.resize(4 + body.size());
    qToBigEndian<quint32>(static_cast<quint32>(body.size()), reinterpret_cast<uchar*>(framed.data()));
    if (!body.isEmpty()) {
        std::memcpy(framed.data() + 4, body.constData(), static_cast<size_t>(body.size()));
    }
    return framed;
}

bool tryUnframePacket(QByteArray& buffer, CastMessage& outMsg, QString* error) {
    if (error) error->clear();
    if (buffer.size() < 4) {
        return false;
    }

    const quint32 frameLen = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(buffer.constData()));
    if (frameLen == 0 || frameLen > kMaxFrameSize) {
        if (error) *error = QString("Invalid CastV2 frame length: %1").arg(frameLen);
        return false;
    }

    const qsizetype totalLen = 4 + static_cast<qsizetype>(frameLen);
    if (buffer.size() < totalLen) {
        return false;
    }

    const QByteArray payload = buffer.mid(4, static_cast<qsizetype>(frameLen));
    buffer.remove(0, totalLen);

    return decode(payload, outMsg, error);
}

} // namespace CastMessageCodec
