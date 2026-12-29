#include "../inc/VirtualDisplayOutput.h"

#include <QQmlEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickItem>
#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <rhi/qrhi.h>
#include <iostream>
#include <vector>

struct VirtualDisplayOutput::ReadbackBufferPool {
    struct Holder {
        QByteArray bytes;
        std::shared_ptr<ReadbackBufferPool> pool;
    };

    QMutex mutex;
    std::vector<QByteArray> freeBuffers;

    QByteArray acquire(qsizetype expectedBytes) {
        QMutexLocker locker(&mutex);
        if (!freeBuffers.empty()) {
            QByteArray buf = std::move(freeBuffers.back());
            freeBuffers.pop_back();
            return buf;
        }
        QByteArray fresh;
        if (expectedBytes > 0) {
            fresh.reserve(expectedBytes);
        }
        return fresh;
    }

    void recycle(QByteArray&& buf) {
        QMutexLocker locker(&mutex);
        if (freeBuffers.size() < 4 && buf.capacity() > 0) {
            freeBuffers.push_back(std::move(buf));
        }
    }
};

VirtualDisplayOutput::VirtualDisplayOutput(QQmlEngine* qmlEngine,
                                           const QString& screenName,
                                           int width,
                                           int height,
                                           bool isStage,
                                           QObject* parent)
    : VirtualDisplayOutput(qmlEngine, screenName, width, height, isStage, nullptr, parent)
{
}

VirtualDisplayOutput::VirtualDisplayOutput(QQmlEngine* qmlEngine,
                                           const QString& screenName,
                                           int width,
                                           int height,
                                           bool isStage,
                                           std::unique_ptr<IVirtualFrameSink> customSink,
                                           QObject* parent)
    : QObject(parent)
    , m_qmlEngine(qmlEngine)
    , m_screenName(screenName)
    , m_width(width > 0 ? width : 1920)
    , m_height(height > 0 ? height : 1080)
    , m_isStage(isStage)
    , m_sink(std::move(customSink))
    , m_hasInjectedSink(m_sink != nullptr)
    , m_readbackPool(std::make_shared<ReadbackBufferPool>())
{
    m_frameTimer = new QTimer(this);
    m_frameTimer->setTimerType(Qt::PreciseTimer);
    m_frameTimer->setSingleShot(true);
    m_frameTimer->setInterval(16); // ~60 FPS demand-driven pacing
    connect(m_frameTimer, &QTimer::timeout, this, &VirtualDisplayOutput::onFrameTick);
}

VirtualDisplayOutput::~VirtualDisplayOutput() {
    stop();
}

bool VirtualDisplayOutput::start() {
    if (m_running) return true;
    if (!m_qmlEngine) {
        std::cerr << "VirtualDisplayOutput::start failed: QQmlEngine is null" << std::endl;
        return false;
    }

    m_renderControl = new QQuickRenderControl(this);
    m_quickWindow = new QQuickWindow(m_renderControl);
    m_quickWindow->setTitle("FOHMedia Virtual - " + m_screenName);
    m_quickWindow->setColor(QColor(0, 0, 0, 0)); // Full 8-bit alpha transparent clear color
    m_quickWindow->setGeometry(0, 0, m_width, m_height);

    connect(m_renderControl, &QQuickRenderControl::sceneChanged,
            this, &VirtualDisplayOutput::onSceneChanged);
    connect(m_renderControl, &QQuickRenderControl::renderRequested,
            this, &VirtualDisplayOutput::onRenderRequested);

    if (!m_renderControl->initialize()) {
        std::cerr << "VirtualDisplayOutput: QQuickRenderControl::initialize() failed for "
                  << m_screenName.toStdString() << std::endl;
        stop();
        return false;
    }

    if (!m_sink) {
        m_sink = createPlatformSink();
        m_hasInjectedSink = false;
    }

    if (!initRhiResources()) {
        std::cerr << "VirtualDisplayOutput: Failed to initialize RHI render target for "
                  << m_screenName.toStdString() << std::endl;
        stop();
        return false;
    }

    m_qmlComponent = new QQmlComponent(m_qmlEngine, QUrl("qrc:/fohmedia/qml/LiveOutputWindow.qml"), this);
    if (m_qmlComponent->isError()) {
        for (const auto& err : m_qmlComponent->errors()) {
            std::cerr << "VirtualDisplayOutput QML Error (" << m_screenName.toStdString()
                      << "): " << err.toString().toStdString() << std::endl;
        }
        stop();
        return false;
    }

    QObject* rootObj = m_qmlComponent->create(m_qmlEngine->rootContext());
    m_rootItem = qobject_cast<QQuickItem*>(rootObj);
    if (!m_rootItem) {
        delete rootObj;
        std::cerr << "VirtualDisplayOutput: Root object is not a QQuickItem" << std::endl;
        stop();
        return false;
    }

    m_rootItem->setParentItem(m_quickWindow->contentItem());
    m_rootItem->setWidth(m_width);
    m_rootItem->setHeight(m_height);
    m_rootItem->setProperty("isStage", m_isStage);
    m_rootItem->setProperty("transparentWhenBlank", true);

    if (m_sink) {
        QPointer<VirtualDisplayOutput> guard(this);
        m_sink->setConsumerStateCallback([guard](bool connected) {
            if (!guard) return;
            QMetaObject::invokeMethod(guard, [guard, connected]() {
                if (!guard || !guard->m_running) return;
                if (!connected) {
                    if (guard->m_frameTimer) {
                        guard->m_frameTimer->stop();
                    }
                    return;
                }
                guard->renderNextFrame(true);
                if (guard->m_sceneDirty && guard->m_frameTimer && !guard->m_frameTimer->isActive()) {
                    guard->m_frameTimer->start();
                }
            }, Qt::QueuedConnection);
        });
        m_sink->initialize(m_screenName, m_width, m_height);
    }

    m_running = true;
    m_sceneDirty = true;
    renderNextFrame(true);
    const bool consumerActive = (!m_sink || m_sink->hasActiveConsumer());
    if (m_sceneDirty && consumerActive && m_frameTimer && !m_frameTimer->isActive()) {
        m_frameTimer->start();
    }
    return true;
}

void VirtualDisplayOutput::stop() {
    if (m_frameTimer) {
        m_frameTimer->stop();
    }
    m_running = false;

    if (m_sink) {
        m_sink->shutdown();
        if (!m_hasInjectedSink) {
            m_sink.reset();
        }
    }

    if (m_rootItem) {
        delete m_rootItem.data();
        m_rootItem.clear();
    }
    if (m_qmlComponent) {
        delete m_qmlComponent;
        m_qmlComponent = nullptr;
    }

    releaseRhiResources();

    if (m_quickWindow) {
        delete m_quickWindow;
        m_quickWindow = nullptr;
    }
    if (m_renderControl) {
        delete m_renderControl;
        m_renderControl = nullptr;
    }
}

bool VirtualDisplayOutput::initRhiResources() {
    m_rhi = m_renderControl ? m_renderControl->rhi() : nullptr;
    if (!m_rhi) return false;

    const QSize pixelSize(m_width, m_height);
    QRhiTexture::Format texFormat = QRhiTexture::RGBA8;
    if (m_sink && m_sink->preferredPixelFormat() == IVirtualFrameSink::PreferredPixelFormat::BGRA8 &&
        m_rhi->isTextureFormatSupported(QRhiTexture::BGRA8)) {
        texFormat = QRhiTexture::BGRA8;
    }
    m_colorTexture.reset(m_rhi->newTexture(texFormat,
                                           pixelSize,
                                           1,
                                           QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!m_colorTexture->create()) {
        return false;
    }

    m_depthStencilBuffer.reset(m_rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, pixelSize, 1));
    if (!m_depthStencilBuffer->create()) {
        return false;
    }

    QRhiTextureRenderTargetDescription rtDesc(QRhiColorAttachment(m_colorTexture.get()));
    rtDesc.setDepthStencilBuffer(m_depthStencilBuffer.get());

    m_renderTarget.reset(m_rhi->newTextureRenderTarget(rtDesc));
    m_renderPassDesc.reset(m_renderTarget->newCompatibleRenderPassDescriptor());
    m_renderTarget->setRenderPassDescriptor(m_renderPassDesc.get());
    if (!m_renderTarget->create()) {
        return false;
    }

    QQuickRenderTarget qrt = QQuickRenderTarget::fromRhiRenderTarget(m_renderTarget.get());
    if (m_rhi->isYUpInFramebuffer()) {
        // Let the GPU projection matrix render the frame upright so we never do a CPU vertical flip
        qrt.setMirrorVertically(true);
    }
    m_quickWindow->setRenderTarget(qrt);
    return true;
}

void VirtualDisplayOutput::releaseRhiResources() {
    m_renderTarget.reset();
    m_renderPassDesc.reset();
    m_depthStencilBuffer.reset();
    m_colorTexture.reset();
    m_rhi = nullptr;
}

void VirtualDisplayOutput::onSceneChanged() {
    m_sceneDirty = true;
    const bool consumerActive = (!m_sink || m_sink->hasActiveConsumer() || m_renderedFrameCount == 0);
    if (m_running && consumerActive && m_frameTimer && !m_frameTimer->isActive()) {
        m_frameTimer->start();
    }
}

void VirtualDisplayOutput::onRenderRequested() {
    m_sceneDirty = true;
    const bool consumerActive = (!m_sink || m_sink->hasActiveConsumer() || m_renderedFrameCount == 0);
    if (m_running && consumerActive && m_frameTimer && !m_frameTimer->isActive()) {
        m_frameTimer->start();
    }
}

void VirtualDisplayOutput::onFrameTick() {
    if (!m_running) return;
    if (m_sink && !m_sink->hasActiveConsumer() && m_renderedFrameCount > 0) {
        // Keep m_sceneDirty = true so consumerStateCallback(true) renders immediately on connect
        m_sceneDirty = true;
        return;
    }
    renderNextFrame(false);
    const bool consumerActive = (!m_sink || m_sink->hasActiveConsumer());
    if (m_running && m_sceneDirty && consumerActive && m_frameTimer && !m_frameTimer->isActive()) {
        m_frameTimer->start();
    }
}

void VirtualDisplayOutput::renderNextFrame(bool forceRender) {
    if (!m_running || !m_renderControl || !m_rhi || !m_colorTexture) return;

    if (m_rootItem) {
        if (static_cast<int>(m_rootItem->width()) != m_width) m_rootItem->setWidth(m_width);
        if (static_cast<int>(m_rootItem->height()) != m_height) m_rootItem->setHeight(m_height);
    }

    if (forceRender || m_sceneDirty || m_renderedFrameCount == 0 ||
        (m_cpuReadbackStale && (!m_sink || m_sink->hasActiveConsumer()))) {
        m_sceneDirty = false;

        m_renderControl->polishItems();
        m_renderControl->beginFrame();
        m_renderControl->sync();
        m_renderControl->render();

        const bool consumerActive = (!m_sink || m_sink->hasActiveConsumer());
        const bool sinkUsesCpuImage = (!m_sink || m_sink->requiresCpuReadback());
        bool needCpuReadback = sinkUsesCpuImage && (consumerActive || m_renderedFrameCount == 0);
#if defined(Q_OS_WIN)
        if (m_rhi->backend() != QRhi::D3D11) {
            needCpuReadback = (consumerActive || m_renderedFrameCount == 0);
        }
#elif defined(Q_OS_MACOS)
        if (m_rhi->backend() != QRhi::Metal) {
            needCpuReadback = (consumerActive || m_renderedFrameCount == 0);
        }
#endif
        QRhiReadbackResult readback;
        if (needCpuReadback) {
            if (m_readbackPool) {
                readback.data = m_readbackPool->acquire(static_cast<qsizetype>(m_width) * m_height * 4);
            }
            QRhiResourceUpdateBatch* batch = m_rhi->nextResourceUpdateBatch();
            batch->readBackTexture(QRhiReadbackDescription(m_colorTexture.get()), &readback);
            m_renderControl->commandBuffer()->resourceUpdate(batch);
        }

        m_renderControl->endFrame();

        bool updatedCpuFrame = false;
        if (needCpuReadback && !readback.data.isEmpty() &&
            readback.pixelSize.width() == m_width && readback.pixelSize.height() == m_height) {
            // Wrap the pooled QByteArray directly (zero-copy) and recycle its backing allocation
            // back to m_readbackPool once the last QImage reference across all threads drops.
            auto* holder = new ReadbackBufferPool::Holder{std::move(readback.data), m_readbackPool};
            uchar* rawPtr = reinterpret_cast<uchar*>(const_cast<char*>(holder->bytes.constData()));
            const QImage::Format imgFormat =
                (m_colorTexture->format() == QRhiTexture::BGRA8)
                    ? QImage::Format_ARGB32_Premultiplied
                    : QImage::Format_RGBA8888_Premultiplied;
            m_lastFrame = QImage(
                rawPtr,
                m_width,
                m_height,
                m_width * 4,
                imgFormat,
                [](void* info) {
                    auto* h = static_cast<ReadbackBufferPool::Holder*>(info);
                    if (h->pool) {
                        h->pool->recycle(std::move(h->bytes));
                    }
                    delete h;
                },
                holder
            );
            m_cpuReadbackStale = false;
            updatedCpuFrame = true;
        } else if (sinkUsesCpuImage) {
            // GPU texture advanced while CPU readback was skipped (no active consumer); mark m_lastFrame stale
            // so we never submit an outdated startup/blank QImage and force a fresh readback on consumer connect.
            m_cpuReadbackStale = true;
        }
        m_renderedFrameCount++;

        if (m_sink && (!sinkUsesCpuImage || updatedCpuFrame)) {
            m_sink->submitFrame(m_rhi, m_colorTexture.get(), m_lastFrame);
        }
    }
}
