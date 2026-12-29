#include "../inc/VirtualDisplayOutput.h"

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)

#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <rhi/qrhi.h>

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/type-info.h>
#include <spa/buffer/meta.h>
#include <spa/pod/builder.h>
#include <spa/utils/result.h>

#include <unistd.h>
#include <sys/mman.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

constexpr int64_t kDefaultActiveIntervalNs = 16666667LL; // 60 Hz default during active motion / transitions
constexpr int64_t kStaticKeepaliveNs = 250000000LL;      // 4 Hz gentle keepalive once all ring buffers hold static slide

struct BufferSlot {
    int fd = -1;
    void* mappedPtr = nullptr;
    size_t mappedSize = 0;
    uint32_t stride = 0;
    uint64_t writtenGeneration = 0;
};

class PipeWireFrameSink final : public IVirtualFrameSink {
public:
    PipeWireFrameSink() = default;
    ~PipeWireFrameSink() override {
        shutdown();
    }

    bool initialize(const QString& screenName, int width, int height) override {
        shutdown();

        m_screenName = screenName;
        m_width = width > 0 ? width : 1920;
        m_height = height > 0 ? height : 1080;

        static bool s_pwInitialized = false;
        if (!s_pwInitialized) {
            pw_init(nullptr, nullptr);
            s_pwInitialized = true;
        }

        m_loop = pw_thread_loop_new("fohmedia-pw-out", nullptr);
        if (!m_loop) {
            std::cerr << "PipeWireFrameSink: Failed to create pw_thread_loop" << std::endl;
            return false;
        }

        if (pw_thread_loop_start(m_loop) < 0) {
            std::cerr << "PipeWireFrameSink: Failed to start pw_thread_loop" << std::endl;
            pw_thread_loop_destroy(m_loop);
            m_loop = nullptr;
            return false;
        }

        pw_thread_loop_lock(m_loop);

        QString safeId = screenName.toLower();
        safeId.replace(QRegularExpression("[^a-z0-9_]+"), "_");
        QByteArray nodeNameUtf8 = ("fohmedia_virtual_" + safeId).toUtf8();
        QByteArray nodeDescUtf8 = ("FOHMedia - " + screenName).toUtf8();

        // Do NOT set "node.always-process" = "true": keeping the source node suspended (PAUSED) until a
        // consumer links ensures true 0 Hz idle GPU/CPU overhead, fires onStateChanged(STREAMING) on every
        // OBS connect or scene switch, and recovers cleanly if an earlier OBS stream probed a mismatched format.
        pw_properties* props = pw_properties_new(
            PW_KEY_MEDIA_TYPE, "Video",
            PW_KEY_MEDIA_CATEGORY, "Source",
            PW_KEY_MEDIA_ROLE, "Camera",
            PW_KEY_MEDIA_CLASS, "Video/Source",
            PW_KEY_NODE_NAME, nodeNameUtf8.constData(),
            PW_KEY_NODE_DESCRIPTION, nodeDescUtf8.constData(),
            PW_KEY_NODE_NICK, nodeDescUtf8.constData(),
            PW_KEY_APP_NAME, "FOHMedia",
            PW_KEY_NODE_DRIVER, "true",
            nullptr
        );

        std::memset(&m_streamEvents, 0, sizeof(m_streamEvents));
        m_streamEvents.version = PW_VERSION_STREAM_EVENTS;
        m_streamEvents.state_changed = &PipeWireFrameSink::onStateChanged;
        m_streamEvents.param_changed = &PipeWireFrameSink::onParamChanged;
        m_streamEvents.add_buffer = &PipeWireFrameSink::onAddBuffer;
        m_streamEvents.remove_buffer = &PipeWireFrameSink::onRemoveBuffer;
        m_streamEvents.process = &PipeWireFrameSink::onProcess;

        m_activeSlots.clear();
        m_activeIntervalNs = kDefaultActiveIntervalNs;
        m_currentTimerIntervalNs = 0;
        m_staticTicks = 0;

        // Create timer disarmed at rest (0 Hz wakeups while no PipeWire consumer is connected) BEFORE
        // pw_stream_connect so onStateChanged can never observe a null m_pwTimer.
        m_pwTimer = pw_loop_add_timer(pw_thread_loop_get_loop(m_loop), &PipeWireFrameSink::onPwTimerTick, this);

        m_stream = pw_stream_new_simple(
            pw_thread_loop_get_loop(m_loop),
            nodeDescUtf8.constData(),
            props,
            &m_streamEvents,
            this
        );

        if (!m_stream) {
            pw_thread_loop_unlock(m_loop);
            std::cerr << "PipeWireFrameSink: Failed to create pw_stream" << std::endl;
            shutdown();
            return false;
        }

        uint8_t paramBuffer[2048];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(paramBuffer, sizeof(paramBuffer));

        spa_rectangle rect = SPA_RECTANGLE(static_cast<uint32_t>(m_width), static_cast<uint32_t>(m_height));
        // Offer 60.00 FPS default plus standard broadcast framerates via SPA_CHOICE_Enum (parsed natively
        // by OBS linux-pipewire's Frame Rate dropdown so saved 30 / 59.94 / 50 / 24 FPS profiles link cleanly).
        spa_fraction fps60   = SPA_FRACTION(60, 1);
        spa_fraction fps5994 = SPA_FRACTION(60000, 1001);
        spa_fraction fps50   = SPA_FRACTION(50, 1);
        spa_fraction fps30   = SPA_FRACTION(30, 1);
        spa_fraction fps2997 = SPA_FRACTION(30000, 1001);
        spa_fraction fps25   = SPA_FRACTION(25, 1);
        spa_fraction fps24   = SPA_FRACTION(24, 1);
        spa_fraction fps2398 = SPA_FRACTION(24000, 1001);

        const spa_pod* params[2];
        // Offer SPA_VIDEO_FORMAT_RGBA first so it matches Qt's native QRhiTexture::RGBA8 layout directly
        // with zero CPU RGBA->BGRA conversion (while still offering BGRA as second choice).
        params[0] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b,
            SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
            SPA_FORMAT_mediaType,      SPA_POD_Id(SPA_MEDIA_TYPE_video),
            SPA_FORMAT_mediaSubtype,   SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
            SPA_FORMAT_VIDEO_format,   SPA_POD_Id(SPA_VIDEO_FORMAT_RGBA),
            SPA_FORMAT_VIDEO_size,     SPA_POD_Rectangle(&rect),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_ENUM_Fraction(
                9, &fps60, &fps60, &fps5994, &fps50, &fps30, &fps2997, &fps25, &fps24, &fps2398)
        ));
        params[1] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b,
            SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
            SPA_FORMAT_mediaType,      SPA_POD_Id(SPA_MEDIA_TYPE_video),
            SPA_FORMAT_mediaSubtype,   SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
            SPA_FORMAT_VIDEO_format,   SPA_POD_Id(SPA_VIDEO_FORMAT_BGRA),
            SPA_FORMAT_VIDEO_size,     SPA_POD_Rectangle(&rect),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_ENUM_Fraction(
                9, &fps60, &fps60, &fps5994, &fps50, &fps30, &fps2997, &fps25, &fps24, &fps2398)
        ));

        int res = pw_stream_connect(
            m_stream,
            PW_DIRECTION_OUTPUT,
            PW_ID_ANY,
            static_cast<pw_stream_flags>(PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_ALLOC_BUFFERS),
            params,
            2
        );

        pw_thread_loop_unlock(m_loop);

        if (res < 0) {
            std::cerr << "PipeWireFrameSink: pw_stream_connect failed: " << spa_strerror(res) << std::endl;
            shutdown();
            return false;
        }

        m_active.store(true, std::memory_order_release);
        return true;
    }

    bool hasActiveConsumer() const override {
        return m_streaming.load(std::memory_order_acquire);
    }

    void setConsumerStateCallback(std::function<void(bool)> cb) override {
        QMutexLocker locker(&m_callbackMutex);
        m_consumerCallback = std::move(cb);
    }

    void submitFrame(QRhi* /*rhi*/, QRhiTexture* /*texture*/, const QImage& rgbaImage) override {
        if (!m_active.load(std::memory_order_acquire) || !m_stream || rgbaImage.isNull()) return;

        {
            QMutexLocker locker(&m_frameMutex);
            m_latestFrame = rgbaImage;
            m_hasFrame = true;
            m_frameGeneration++;
        }

        // If a consumer is connected and timer throttled down on a static slide, wake immediately to active rate
        if (m_streaming.load(std::memory_order_acquire) && m_loop) {
            pw_loop_invoke(
                pw_thread_loop_get_loop(m_loop),
                [](spa_loop* /*loop*/, bool /*async*/, uint32_t /*seq*/, const void* /*data*/, size_t /*size*/, void* userData) -> int {
                    auto* self = static_cast<PipeWireFrameSink*>(userData);
                    self->m_staticTicks = 0;
                    self->updateTimerIntervalOnLoop(self->m_activeIntervalNs);
                    if (self->m_stream && self->m_streaming.load(std::memory_order_relaxed)) {
                        pw_stream_trigger_process(self->m_stream);
                    }
                    return 0;
                },
                0, nullptr, 0, false, this);
        }
    }

    void shutdown() override {
        m_active.store(false, std::memory_order_release);
        m_streaming.store(false, std::memory_order_release);

        if (m_loop) {
            pw_thread_loop_lock(m_loop);
            if (m_pwTimer) {
                pw_loop_destroy_source(pw_thread_loop_get_loop(m_loop), m_pwTimer);
                m_pwTimer = nullptr;
            }
            m_currentTimerIntervalNs = 0;
            if (m_stream) {
                pw_stream_disconnect(m_stream);
                pw_stream_destroy(m_stream);
                m_stream = nullptr;
            }
            m_activeSlots.clear();
            pw_thread_loop_unlock(m_loop);
            pw_thread_loop_stop(m_loop);
            pw_thread_loop_destroy(m_loop);
            m_loop = nullptr;
        }
    }

    bool isActive() const override {
        return m_active.load(std::memory_order_acquire);
    }

    QString backendDescription() const override {
        return QString("PipeWire (FOHMedia - %1)").arg(m_screenName);
    }

private:
    void notifyConsumerStateChanged(bool nowStreaming) {
        std::function<void(bool)> cbCopy;
        {
            QMutexLocker locker(&m_callbackMutex);
            cbCopy = m_consumerCallback;
        }
        if (cbCopy) {
            cbCopy(nowStreaming);
        }
    }

    void updateTimerIntervalOnLoop(int64_t intervalNs) {
        if (!m_loop || !m_pwTimer || m_currentTimerIntervalNs == intervalNs) return;
        m_currentTimerIntervalNs = intervalNs;
        timespec value{};
        timespec interval{};
        if (intervalNs > 0) {
            value.tv_sec = intervalNs / 1000000000LL;
            value.tv_nsec = intervalNs % 1000000000LL;
            interval = value;
        }
        pw_loop_update_timer(pw_thread_loop_get_loop(m_loop), m_pwTimer, &value, &interval, false);
    }

    static void onPwTimerTick(void* data, uint64_t /*expirations*/) {
        auto* self = static_cast<PipeWireFrameSink*>(data);
        if (self->m_stream && self->m_streaming.load(std::memory_order_relaxed)) {
            pw_stream_trigger_process(self->m_stream);
        }
    }

    static void onStateChanged(void* data, pw_stream_state old, pw_stream_state state, const char* /*error*/) {
        auto* self = static_cast<PipeWireFrameSink*>(data);
        bool nowStreaming = (state == PW_STREAM_STATE_STREAMING);
        // If an already-streaming link has allocated buffers and a second client probes an unsupported
        // format (emitting a transient link ERROR while the first consumer's buffers remain active),
        // keep driving the active consumer until buffers are removed or the node transitions to PAUSED.
        if (state == PW_STREAM_STATE_ERROR && old == PW_STREAM_STATE_STREAMING && !self->m_activeSlots.empty()) {
            nowStreaming = true;
        }

        if (nowStreaming) {
            for (BufferSlot* slot : self->m_activeSlots) {
                if (slot) {
                    slot->writtenGeneration = 0;
                }
            }
        }

        const bool wasStreaming = self->m_streaming.exchange(nowStreaming, std::memory_order_acq_rel);
        self->m_staticTicks = 0;
        self->updateTimerIntervalOnLoop(nowStreaming ? self->m_activeIntervalNs : 0);

        if (nowStreaming && self->m_stream) {
            pw_stream_trigger_process(self->m_stream);
        }

        if (nowStreaming != wasStreaming) {
            self->notifyConsumerStateChanged(nowStreaming);
        }
    }

    static void onParamChanged(void* data, uint32_t id, const spa_pod* param) {
        auto* self = static_cast<PipeWireFrameSink*>(data);
        if (!param || id != SPA_PARAM_Format) return;

        spa_video_info_raw info{};
        if (spa_format_video_raw_parse(param, &info) < 0) return;

        self->m_negotiatedFormat = info.format;
        if (info.framerate.num > 0 && info.framerate.denom > 0) {
            const int64_t intervalNs =
                (1000000000LL * static_cast<int64_t>(info.framerate.denom)) / static_cast<int64_t>(info.framerate.num);
            self->m_activeIntervalNs = std::clamp<int64_t>(intervalNs, 8333333LL, 100000000LL);
        } else {
            self->m_activeIntervalNs = kDefaultActiveIntervalNs;
        }
        if (self->m_streaming.load(std::memory_order_relaxed)) {
            self->m_staticTicks = 0;
            self->updateTimerIntervalOnLoop(self->m_activeIntervalNs);
        }
        self->m_stride = static_cast<uint32_t>(self->m_width * 4);
        const uint32_t frameBytes = self->m_stride * static_cast<uint32_t>(self->m_height);

        uint8_t paramsBuf[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(paramsBuf, sizeof(paramsBuf));

        // Use only SPA_DATA_MemFd / MemPtr for CPU-written frame buffers so that CPU writes are 100% cache-coherent
        // with OBS's GL upload (mmap() directly on a tiled/unflushed GPU GBM DMA-BUF fd causes coherency stalls).
        const uint32_t dataTypes = (1u << SPA_DATA_MemFd) | (1u << SPA_DATA_MemPtr);

        const spa_pod* bufferParams[2];
        bufferParams[0] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b,
            SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
            SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(3, 2, 4),
            SPA_PARAM_BUFFERS_blocks,  SPA_POD_Int(1),
            SPA_PARAM_BUFFERS_size,    SPA_POD_Int(static_cast<int32_t>(frameBytes)),
            SPA_PARAM_BUFFERS_stride,  SPA_POD_Int(static_cast<int32_t>(self->m_stride)),
            SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(dataTypes)
        ));
        bufferParams[1] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b,
            SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
            SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
            SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header))
        ));

        pw_stream_update_params(self->m_stream, bufferParams, 2);
    }

    static void onAddBuffer(void* data, pw_buffer* pwBuf) {
        auto* self = static_cast<PipeWireFrameSink*>(data);
        spa_buffer* buf = pwBuf->buffer;
        spa_data* d = &buf->datas[0];

        auto* slot = new BufferSlot();
        pwBuf->user_data = slot;

        const uint32_t defaultStride = static_cast<uint32_t>(self->m_width * 4);
        const size_t defaultSize = static_cast<size_t>(defaultStride) * static_cast<size_t>(self->m_height);

        // Allocate cache-coherent MemFd shared memory compatible with OBS Studio's PipeWire Video/Source capture
        int memFd = memfd_create("fohmedia-pw-frame", MFD_CLOEXEC | MFD_ALLOW_SEALING);
        if (memFd >= 0 && ftruncate(memFd, static_cast<off_t>(defaultSize)) == 0) {
            void* mapped = mmap(nullptr, defaultSize, PROT_READ | PROT_WRITE, MAP_SHARED, memFd, 0);
            if (mapped != MAP_FAILED) {
                slot->fd = memFd;
                slot->mappedPtr = mapped;
                slot->mappedSize = defaultSize;
                slot->stride = defaultStride;
                self->m_activeSlots.push_back(slot);

                d->type = SPA_DATA_MemFd;
                d->flags = SPA_DATA_FLAG_READWRITE | SPA_DATA_FLAG_MAPPABLE;
                d->fd = memFd;
                d->mapoffset = 0;
                d->maxsize = static_cast<uint32_t>(defaultSize);
                d->data = mapped;
                return;
            }
            close(memFd);
        }
    }

    static void onRemoveBuffer(void* data, pw_buffer* pwBuf) {
        auto* self = static_cast<PipeWireFrameSink*>(data);
        auto* slot = static_cast<BufferSlot*>(pwBuf->user_data);
        if (!slot) return;

        auto& activeSlots = self->m_activeSlots;
        activeSlots.erase(std::remove(activeSlots.begin(), activeSlots.end(), slot), activeSlots.end());

        if (slot->mappedPtr && slot->mappedPtr != MAP_FAILED) {
            munmap(slot->mappedPtr, slot->mappedSize);
        }
        if (slot->fd >= 0) {
            close(slot->fd);
        }
        delete slot;
        pwBuf->user_data = nullptr;

        if (activeSlots.empty() && self->m_stream &&
            pw_stream_get_state(self->m_stream, nullptr) != PW_STREAM_STATE_STREAMING) {
            const bool wasStreaming = self->m_streaming.exchange(false, std::memory_order_acq_rel);
            self->updateTimerIntervalOnLoop(0);
            if (wasStreaming) {
                self->notifyConsumerStateChanged(false);
            }
        }
    }

    static void onProcess(void* data) {
        auto* self = static_cast<PipeWireFrameSink*>(data);
        self->writeNextBufferLocked();
    }

    void writeNextBufferLocked() {
        if (!m_stream || !m_streaming.load(std::memory_order_relaxed)) return;

        pw_buffer* b = pw_stream_dequeue_buffer(m_stream);
        if (!b) return;

        auto* slot = static_cast<BufferSlot*>(b->user_data);
        spa_buffer* buf = b->buffer;
        spa_data* d = &buf->datas[0];
        bool wroteNewContent = false;

        if (slot && slot->mappedPtr) {
            const uint32_t dstStride = slot->stride > 0 ? slot->stride : static_cast<uint32_t>(m_width * 4);
            QImage frameCopy;
            uint64_t gen = 0;
            {
                QMutexLocker locker(&m_frameMutex);
                if (m_hasFrame) {
                    gen = m_frameGeneration;
                    if (slot->writtenGeneration != gen) {
                        if (m_convertedGeneration != gen || m_convertedFormat != m_negotiatedFormat) {
                            if (m_negotiatedFormat == SPA_VIDEO_FORMAT_RGBA) {
                                m_convertedFrame = (m_latestFrame.format() == QImage::Format_RGBA8888_Premultiplied)
                                    ? m_latestFrame
                                    : m_latestFrame.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
                            } else {
                                m_convertedFrame = (m_latestFrame.format() == QImage::Format_ARGB32_Premultiplied)
                                    ? m_latestFrame
                                    : m_latestFrame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                            }
                            m_convertedGeneration = gen;
                            m_convertedFormat = m_negotiatedFormat;
                        }
                        frameCopy = m_convertedFrame;
                    }
                }
            }

            if (gen == 0) {
                if (slot->writtenGeneration == 0) {
                    std::memset(slot->mappedPtr, 0, slot->mappedSize);
                }
            } else if (slot->writtenGeneration != gen && !frameCopy.isNull()) {
                const int copyRows = std::min(m_height, frameCopy.height());
                const size_t rowBytes = static_cast<size_t>(std::min(m_width, frameCopy.width())) * 4;
                auto* dstBase = static_cast<uint8_t*>(slot->mappedPtr);
                if (dstStride == rowBytes) {
                    std::memcpy(dstBase, frameCopy.constBits(), rowBytes * static_cast<size_t>(copyRows));
                } else {
                    for (int y = 0; y < copyRows; ++y) {
                        std::memcpy(dstBase + static_cast<size_t>(y) * dstStride,
                                    frameCopy.constScanLine(y),
                                    rowBytes);
                    }
                }
                slot->writtenGeneration = gen;
                wroteNewContent = true;
            }

            d->chunk->offset = 0;
            d->chunk->size = static_cast<uint32_t>(slot->mappedSize);
            d->chunk->stride = static_cast<int32_t>(dstStride);
            d->chunk->flags = SPA_CHUNK_FLAG_NONE;
        } else {
            d->chunk->offset = 0;
            d->chunk->size = 0;
            d->chunk->stride = 0;
            d->chunk->flags = SPA_CHUNK_FLAG_EMPTY;
        }

        if (wroteNewContent) {
            m_staticTicks = 0;
            updateTimerIntervalOnLoop(m_activeIntervalNs);
        } else if (++m_staticTicks >= 6) {
            // All ring buffers hold the current static frame; throttle to 4 Hz keepalive so OBS doesn't
            // waste GPU bandwidth re-uploading identical 1080p/4K textures 60 times per second.
            updateTimerIntervalOnLoop(kStaticKeepaliveNs);
        }

        if (auto* h = static_cast<spa_meta_header*>(spa_buffer_find_meta_data(buf, SPA_META_Header, sizeof(spa_meta_header)))) {
            timespec ts{};
            clock_gettime(CLOCK_MONOTONIC, &ts);
            h->pts = static_cast<int64_t>(ts.tv_sec) * 1000000000LL + static_cast<int64_t>(ts.tv_nsec);
            h->flags = 0;
            h->seq = m_seq++;
            h->dts_offset = 0;
        }

        b->size = 1;
        pw_stream_queue_buffer(m_stream, b);
    }

    QString m_screenName;
    int m_width = 1920;
    int m_height = 1080;
    uint32_t m_stride = 1920 * 4;
    spa_video_format m_negotiatedFormat = SPA_VIDEO_FORMAT_BGRA;
    uint64_t m_seq = 0;

    pw_thread_loop* m_loop = nullptr;
    pw_stream* m_stream = nullptr;
    spa_source* m_pwTimer = nullptr;
    int64_t m_activeIntervalNs = kDefaultActiveIntervalNs;
    int64_t m_currentTimerIntervalNs = 0;
    int m_staticTicks = 0;
    std::vector<BufferSlot*> m_activeSlots;
    pw_stream_events m_streamEvents{};

    std::atomic<bool> m_active{false};
    std::atomic<bool> m_streaming{false};

    QMutex m_callbackMutex;
    std::function<void(bool)> m_consumerCallback;

    QMutex m_frameMutex;
    QImage m_latestFrame;
    QImage m_convertedFrame;
    uint64_t m_frameGeneration = 0;
    uint64_t m_convertedGeneration = 0;
    spa_video_format m_convertedFormat = SPA_VIDEO_FORMAT_UNKNOWN;
    bool m_hasFrame = false;
};

} // namespace

std::unique_ptr<IVirtualFrameSink> VirtualDisplayOutput::createPlatformSink() {
    return std::make_unique<PipeWireFrameSink>();
}

#endif // Q_OS_LINUX
