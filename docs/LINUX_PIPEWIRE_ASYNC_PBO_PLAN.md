# Agent Implementation Spec: Linux PipeWire Asynchronous OpenGL PBO Readback

**Target Platform:** Linux only (`#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)`)  
**Primary File Modified:** `src/PipeWireFrameSink.cpp`  
**Secondary Guard Files:** `src/VirtualDisplayOutput.cpp` (RHI backend fallback guard), `tests/GUITests.cpp`  
**Cross-Platform Impact:** **Zero** — macOS (`src/SyphonFrameSink.cpp` + `third_party/Syphon/`) and Windows (`src/SpoutFrameSink.cpp`) must remain untouched.

---

## 1. Objective & Architectural Constraints (Read Before Coding)

### 1.1 Goal
Eliminate the synchronous `QRhiResourceUpdateBatch::readBackTexture()` (`glReadPixels`) GPU-to-CPU pipeline stall on the Qt GUI thread during active 60 FPS motion (video playback, shader cross-dissolves, live timers) when streaming a headless `VirtualDisplayOutput` to OBS Studio on Linux via `PipeWireFrameSink`.

Instead of `VirtualDisplayOutput::renderNextFrame()` blocking inside `m_renderControl->endFrame()` waiting for synchronous `glReadPixels`, `PipeWireFrameSink` will:
1. Override `IVirtualFrameSink::requiresCpuReadback() const` to return `false`.
2. Accept `QRhi* rhi` and `QRhiTexture* texture` directly inside `PipeWireFrameSink::submitFrame(QRhi* rhi, QRhiTexture* texture, const QImage& rgbaImage)` (matching the existing zero-readback `VirtualDisplayOutput` contract already used by macOS `SyphonFrameSink` and Windows `SpoutFrameSink`).
3. When `rhi->backend() == QRhi::OpenGLES2` (Qt 6's OpenGL / EGL backend on Linux), issue a **non-blocking asynchronous GPU DMA transfer** from `texture->nativeTexture().object` into a ring of `GL_PIXEL_PACK_BUFFER` (PBO) objects paired with `GLsync` fences (`glFenceSync`), harvesting completed PBOs asynchronously once their fence signals.

### 1.2 Upstream OBS 32.1+ Constraint (Why `SPA_DATA_MemFd` Must Be Retained)
Do **NOT** attempt to switch `PipeWireFrameSink` to `SPA_DATA_DmaBuf` or CPU-`mmap()`ped `gbm_bo` buffers for OBS's `Video Capture Device (PipeWire)` (`pipewire-camera-source`):
- Binary audit of `/usr/lib/x86_64-linux-gnu/obs-plugins/linux-pipewire.so` (OBS 32.1.0) confirmed that `pipewire-camera-source` registers with `OBS_SOURCE_ASYNC_VIDEO` (`OBS_SOURCE_VIDEO | OBS_SOURCE_ASYNC = 0x5`), routing frames through `libobs`'s CPU-pointer `obs_source_output_video()` API.
- In `linux-pipewire.so`, whenever `OBS_SOURCE_ASYNC` (`0x4`) is set on the source, OBS explicitly skips `gs_query_dmabuf_capabilities()`, omits `SPA_FORMAT_VIDEO_modifier` pods, connects with `PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS`, and hardcodes `SPA_PARAM_BUFFERS_dataType = SPA_POD_Int(1 << SPA_DATA_MemPtr)`.
- CPU-mapping a GPU `gbm_bo` DMA-BUF fd causes uncached WC coherency stalls that are slower than `MemFd`.
- Therefore, the optimal pipeline for `pipewire-camera-source` is:
  **Qt RHI GPU Texture (`RGBA8`) -> Async OpenGL PBO (`GL_PIXEL_PACK_BUFFER` DMA) -> `glMapBufferRange(GL_MAP_READ_BIT)` -> `SPA_DATA_MemFd` ring buffer (`SPA_VIDEO_FORMAT_RGBA`, zero swizzle, zero Y-flip)**.
- *(Future Note)*: Only OBS's non-async `Screen Capture / Window Capture (PipeWire)` source (`org.freedesktop.portal.ScreenCast`) uses `gs_texture_create_from_dmabuf()`. If a second non-headless / portal-backed `SPA_DATA_DmaBuf` mode is ever added in the future, it must be offered as a separate opt-in mode rather than replacing `pipewire-camera-source`.

### 1.3 Existing PipeWire Invariants That MUST NOT Regress
Preserve all of the following behaviors in `src/PipeWireFrameSink.cpp`:
1. **Never set `"node.always-process" = "true"`** in `pw_properties_new`:
   - Keeping the node suspended (`PW_STREAM_STATE_PAUSED`) when no consumer is linked guarantees 0 Hz idle GPU/CPU usage, ensures `onStateChanged(PW_STREAM_STATE_STREAMING)` fires on every OBS connect / scene switch, and allows clean recovery if OBS probes a mismatched saved resolution (`-22 no more input formats`).
2. **Create `m_pwTimer` before `pw_stream_connect()`** under `pw_thread_loop_lock(m_loop)`.
3. **Preserve `SPA_POD_CHOICE_ENUM_Fraction` broadcast framerates** (`60/1` default, `60000/1001`, `50/1`, `30/1`, `30000/1001`, `25/1`, `24/1`, `24000/1001`) on both `SPA_VIDEO_FORMAT_RGBA` (first) and `SPA_VIDEO_FORMAT_BGRA` (second) `SPA_PARAM_EnumFormat` pods.
4. **Preserve explicit `spa_chunk` & `pw_buffer` fields** in `writeNextBufferLocked()`:
   - `d->chunk->offset = 0`, `d->chunk->size`, `d->chunk->stride`, `d->chunk->flags = SPA_CHUNK_FLAG_NONE` (or `SPA_CHUNK_FLAG_EMPTY` if unmapped), and `b->size = 1`.
5. **Preserve active-consumer resilience in `onStateChanged` / `onRemoveBuffer`** (`m_activeSlots` tracking and `writtenGeneration = 0` reset + immediate `pw_stream_trigger_process` when entering `PW_STREAM_STATE_STREAMING`).

---

## 2. Exact Changes in `src/VirtualDisplayOutput.cpp`

`VirtualDisplayOutput::renderNextFrame()` (`src/VirtualDisplayOutput.cpp:308-371`) already supports `requiresCpuReadback() == false` for macOS (`QRhi::Metal`) and Windows (`QRhi::D3D11`), with a fallback to CPU readback if Qt is running on a non-native RHI backend (e.g., Vulkan or software rasterizer).

Add the matching 4-line Linux non-OpenGL fallback right after the `#elif defined(Q_OS_MACOS)` block (`src/VirtualDisplayOutput.cpp:315-319`):

```cpp
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        if (m_rhi->backend() != QRhi::OpenGLES2) {
            needCpuReadback = (consumerActive || m_renderedFrameCount == 0);
        }
#endif
```

**Important Behavioral Interaction to Account For:**
- When `m_sink->requiresCpuReadback()` returns `false`, `sinkUsesCpuImage` in `VirtualDisplayOutput::renderNextFrame()` is `false`.
- Consequently, `VirtualDisplayOutput::renderNextFrame()` will invoke `m_sink->submitFrame(m_rhi, m_colorTexture.get(), m_lastFrame)` whenever a frame is rendered, and when `rhi->backend() == QRhi::OpenGLES2`, `m_lastFrame` will be empty (`QImage()`).
- If `rhi->backend() != QRhi::OpenGLES2` (e.g., Vulkan), `needCpuReadback` becomes `true` (when `consumerActive || m_renderedFrameCount == 0`), populating `m_lastFrame` and passing it into `submitFrame()`.
- However, note line 367 of `src/VirtualDisplayOutput.cpp`:
  ```cpp
  if (m_sink && (!sinkUsesCpuImage || updatedCpuFrame)) {
      m_sink->submitFrame(m_rhi, m_colorTexture.get(), m_lastFrame);
  }
  ```
  If `rhi->backend() != QRhi::OpenGLES2` on Linux AND `!consumerActive && m_renderedFrameCount > 0`, `updatedCpuFrame` is `false` while `!sinkUsesCpuImage` is `true`, so `submitFrame` would receive a stale `m_lastFrame`. Guard against this cleanly in **both** places:
  1. In `VirtualDisplayOutput.cpp`: compute `const bool sinkUsesCpuImage = (!m_sink || m_sink->requiresCpuReadback())` **or** merge the backend check into `sinkUsesCpuImage`:
     ```cpp
     bool sinkUsesCpuImage = (!m_sink || m_sink->requiresCpuReadback());
     #if defined(Q_OS_WIN)
     if (m_rhi->backend() != QRhi::D3D11) sinkUsesCpuImage = true;
     #elif defined(Q_OS_MACOS)
     if (m_rhi->backend() != QRhi::Metal) sinkUsesCpuImage = true;
     #elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
     if (m_rhi->backend() != QRhi::OpenGLES2) sinkUsesCpuImage = true;
     #endif
     const bool needCpuReadback = sinkUsesCpuImage && (consumerActive || m_renderedFrameCount == 0);
     ```
     Folding the RHI backend check directly into `sinkUsesCpuImage` makes `m_cpuReadbackStale` and `(!sinkUsesCpuImage || updatedCpuFrame)` 100% consistent across all 3 OSes!

---

## 3. Exact Design Inside `src/PipeWireFrameSink.cpp`

### 3.1 Required Qt Headers (Already Linked via `Qt6::Gui` / `Qt6::GuiPrivate`)
No `CMakeLists.txt` library changes are required (`Qt6::Gui` and `Qt6::GuiPrivate` are already linked to `fohmedia_core`). Include inside `#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)`:

```cpp
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QPointer>
#include <QScopeGuard>
#include <QThread>
#include <QTimer>
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
```

### 3.2 `submitFrame` Routing & Idle Gating Rules
Inside `PipeWireFrameSink::submitFrame(QRhi* rhi, QRhiTexture* texture, const QImage& rgbaImage)`:
1. Check `if (!m_active.load(std::memory_order_acquire) || !m_stream) return;`.
2. **Fallback Path (Unit Tests / Non-OpenGL RHI):**
   - If `(rhi == nullptr || texture == nullptr || rhi->backend() != QRhi::OpenGLES2)`:
     - If `rgbaImage.isNull()` return;
     - Store `rgbaImage` into `m_latestFrame` (`m_hasFrame = true; m_frameGeneration++;`) and wake `m_loop` if `m_streaming` (exact current CPU `QImage` path).
     - *Why mandatory*: `testVirtualObsDisplayHeadlessEngineAndPipeWireSink` (`tests/GUITests.cpp:963`) calls `sink->submitFrame(nullptr, nullptr, testFrame)` directly without a `QRhi*`.
3. **Idle Consumer Gate (0 GPU DMA When OBS Is Disconnected):**
   - When `rhi && texture && rhi->backend() == QRhi::OpenGLES2`:
     - Check `if (!m_streaming.load(std::memory_order_acquire)) return;`.
     - *Why safe*: When OBS later connects, `PipeWireFrameSink::onStateChanged(PW_STREAM_STATE_STREAMING)` sets `m_streaming = true` **before** firing `notifyConsumerStateChanged(true)`, which queues `VirtualDisplayOutput::renderNextFrame(true)` on the Qt GUI thread and immediately calls `submitFrame(m_rhi, m_colorTexture.get(), ...)` while `m_streaming == true`.

### 3.3 OpenGL Context Acquisition & Lifetime Safety
**Critical Trap to Avoid:**
- During `submitFrame()`, `VirtualDisplayOutput` has just finished `m_renderControl->endFrame()`. Qt's `QOpenGLContext` may or may not still be current, and when the **single-shot final-frame harvest timer** fires 6–12 ms later on the Qt GUI thread, **no OpenGL context is current** (or `Main.qml`'s studio window context may be current!).
- Furthermore, if `QOpenGLContext` is ever destroyed before `PipeWireFrameSink`, calling GL functions on a dead context pointer will crash.

**Exact Context Management Pattern:**
1. Store on `PipeWireFrameSink` (accessed strictly on the Qt GUI thread where `submitFrame` and `m_harvestTimer` run):
   - `QPointer<QOpenGLContext> m_glContext;`
   - `std::unique_ptr<QOffscreenSurface> m_harvestSurface;`
   - `QMetaObject::Connection m_ctxDestroyConn;`
   - `QThread* m_glThread = nullptr;`
2. Extract Qt's RHI GL context on `submitFrame`:
   ```cpp
   const auto* glHandles = static_cast<const QRhiGles2NativeHandles*>(rhi->nativeHandles());
   QOpenGLContext* rhiCtx = glHandles ? glHandles->context : QOpenGLContext::currentContext();
   if (!rhiCtx || QThread::currentThread() != rhiCtx->thread()) {
       if (!rgbaImage.isNull()) publishCpuImage(rgbaImage);
       return;
   }
   ```
3. On first sight of `rhiCtx` (or if `m_glContext != rhiCtx`):
   - Release any previous GL resources if `m_glContext` was valid.
   - Store `m_glContext = rhiCtx; m_glThread = rhiCtx->thread();`.
   - Create `m_harvestSurface = std::make_unique<QOffscreenSurface>(); m_harvestSurface->setFormat(rhiCtx->format()); m_harvestSurface->create();`.
   - Connect `QOpenGLContext::aboutToBeDestroyed` on `rhiCtx` (with `Qt::DirectConnection`) to a cleanup helper `destroyGlResources()` so GL handles are deleted cleanly while `rhiCtx` is still alive if the context ever tears down first.
4. **Scoped Context Switch Helper (`GlContextScope`)**:
   - Before any GL calls in `submitFrame()`, `onHarvestTimer()`, or `destroyGlResources()`:
     - Query `QOpenGLContext* prevCtx = QOpenGLContext::currentContext();`
     - Query `QSurface* prevSurface = prevCtx ? prevCtx->surface() : nullptr;`
     - If `prevCtx != m_glContext`:
       - Require `m_harvestSurface && m_harvestSurface->isValid()`.
       - Call `if (!m_glContext->makeCurrent(m_harvestSurface.get())) return;`.
     - On scope exit (`qScopeGuard`):
       - If `prevCtx != m_glContext`:
         - If `prevCtx && prevSurface` -> `prevCtx->makeCurrent(prevSurface);`
         - Else -> `m_glContext->doneCurrent();`

### 3.4 OpenGL State Save & Restore Checklist (Mandatory Scene-Graph Hygiene)
Because `m_glContext` is shared with Qt Quick's `QRhiGles2`, every PBO enqueue / harvest operation MUST save and restore GL state via `QOpenGLExtraFunctions* f = m_glContext->extraFunctions();`:

```cpp
GLint prevReadFbo = 0;
GLint prevDrawFbo = 0;
GLint prevPackPbo = 0;
GLint prevPackAlignment = 4;
GLint prevPackRowLength = 0;
GLint prevPackSkipPixels = 0;
GLint prevPackSkipRows = 0;

f->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevReadFbo);
f->glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFbo);
f->glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPackPbo);
f->glGetIntegerv(GL_PACK_ALIGNMENT, &prevPackAlignment);
f->glGetIntegerv(GL_PACK_ROW_LENGTH, &prevPackRowLength);
f->glGetIntegerv(GL_PACK_SKIP_PIXELS, &prevPackSkipPixels);
f->glGetIntegerv(GL_PACK_SKIP_ROWS, &prevPackSkipRows);

const auto restoreGlState = qScopeGuard([&]() {
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(prevPackPbo));
    f->glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevReadFbo));
    f->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFbo));
    f->glPixelStorei(GL_PACK_ALIGNMENT, prevPackAlignment);
    f->glPixelStorei(GL_PACK_ROW_LENGTH, prevPackRowLength);
    f->glPixelStorei(GL_PACK_SKIP_PIXELS, prevPackSkipPixels);
    f->glPixelStorei(GL_PACK_SKIP_ROWS, prevPackSkipRows);
});
```

### 3.5 Y-Orientation & Pixel Format Invariant (Do NOT Vertically Flip)
- In `VirtualDisplayOutput::initRhiResources()` (`src/VirtualDisplayOutput.cpp:246-249`), `m_rhi->isYUpInFramebuffer()` is `true` for OpenGL, so `VirtualDisplayOutput` sets `qrt.setMirrorVertically(true)` on the `QQuickRenderTarget`.
- That GPU projection-matrix flip renders top-of-screen (`y = 0`) into **texel row `0`** of `m_colorTexture` (`GL_TEXTURE_2D`).
- Attaching `GLuint texId = static_cast<GLuint>(texture->nativeTexture().object)` to `m_readFbo` (`f->glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texId, 0)`) and calling:
  ```cpp
  f->glPixelStorei(GL_PACK_ALIGNMENT, 4);
  f->glPixelStorei(GL_PACK_ROW_LENGTH, 0);
  f->glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
  f->glPixelStorei(GL_PACK_SKIP_ROWS, 0);
  f->glReadPixels(0, 0, m_width, m_height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  ```
  transfers **upright, top-left-origin `QImage::Format_RGBA8888_Premultiplied` bytes** directly into the bound `GL_PIXEL_PACK_BUFFER`.
- Detach texture (`f->glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0)`) before restoring `prevReadFbo` so `m_readFbo` never retains a dangling reference to a resized/recreated `QRhiTexture`.

### 3.6 Triple-Slot PBO Ring, `GLsync` Fence & Last-Frame Harvest Timer State Machine
Use `constexpr int kPboCount = 3;` (1 being DMA-written by GPU, 1 ready to harvest, 1 spare so back-to-back 60 Hz frames never wait):

```cpp
struct PboSlot {
    GLuint pbo = 0;
    GLsync fence = nullptr;
    size_t byteSize = 0;
    int width = 0;
    int height = 0;
    uint64_t enqueueSeq = 0;
    bool inFlight = false;
};
```

#### Step A — Lazy Allocation / Resize (`ensurePboRingInitialized(f, width, height)`)
- `const size_t expectedBytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;`
- If `m_readFbo == 0`, call `f->glGenFramebuffers(1, &m_readFbo);`.
- For each `PboSlot& s : m_pboSlots`:
  - If `s.pbo == 0 || s.byteSize != expectedBytes`:
    - If `s.fence`, `f->glDeleteSync(s.fence); s.fence = nullptr; s.inFlight = false;`.
    - If `s.pbo == 0`, `f->glGenBuffers(1, &s.pbo);`.
    - `f->glBindBuffer(GL_PIXEL_PACK_BUFFER, s.pbo);`
    - `f->glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(expectedBytes), nullptr, GL_STREAM_READ);`
    - `s.byteSize = expectedBytes; s.width = width; s.height = height;`

#### Step B — Non-Blocking Harvest of Ready In-Flight PBOs (`harvestReadyPbos(f, bool flushWaitOldest)`)
1. Find all slots with `s.inFlight == true`, ordered by ascending `s.enqueueSeq`.
2. For each `s` in ascending `enqueueSeq` order:
   - Query `GLenum waitRes = f->glClientWaitSync(s.fence, 0, 0);` (zero-timeout poll).
   - If `waitRes != GL_ALREADY_SIGNALED && waitRes != GL_CONDITION_SATISFIED`:
     - If `flushWaitOldest` is `true` (only used when all 3 PBO slots are busy or on final harvest retry timeout):
       - `waitRes = f->glClientWaitSync(s.fence, GL_SYNC_FLUSH_COMMANDS_BIT, 4000000ULL /* 4 ms */);`
     - If still not signaled, stop harvesting newer slots (preserve strict chronological frame order!).
   - Once signaled:
     - Only map and copy the **newest** signaled slot if multiple slots signaled simultaneously (drop superseded older signaled slots immediately by deleting their fence and marking `s.inFlight = false`, saving redundant 8.3 MB `memcpy`s!).
     - For the newest signaled slot:
       ```cpp
       f->glBindBuffer(GL_PIXEL_PACK_BUFFER, s.pbo);
       const void* mapped = f->glMapBufferRange(
           GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(s.byteSize), GL_MAP_READ_BIT);
       if (mapped) {
           // Acquire recycled QByteArray from a small internal buffer pool (3 buffers max, zero heap churn)
           // or copy directly into a pre-allocated QImage m_stagingImages[m_stagingIdx]
           publishMappedRgbaBytes(static_cast<const uchar*>(mapped), s.width, s.height, s.byteSize);
           f->glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
       }
       ```
     - `f->glDeleteSync(s.fence); s.fence = nullptr; s.inFlight = false;`

   > **Zero-Allocation Tip for `publishMappedRgbaBytes`**:
   > Maintain a small mutex-protected pool of 3 `QImage(m_width, m_height, QImage::Format_RGBA8888_Premultiplied)` buffers (or reuse `m_latestFrame` when `m_latestFrame.isDetached()` — i.e., refcount == 1 because `writeNextBufferLocked()` is not currently holding a shallow copy). Copy `std::memcpy(dstImg.bits(), mapped, byteSize)` once, swap `m_latestFrame = dstImg`, increment `m_frameGeneration++`, and invoke `pw_loop_invoke` -> `pw_stream_trigger_process(m_stream)`. Because `m_latestFrame` is already `Format_RGBA8888_Premultiplied` and `m_negotiatedFormat == SPA_VIDEO_FORMAT_RGBA`, `writeNextBufferLocked()` does zero format conversion.

#### Step C — Enqueue Current Frame Texture into Free PBO Slot
1. Call `harvestReadyPbos(f, /*flushWaitOldest=*/false)`.
2. Select a slot with `!s.inFlight`. If all 3 slots are still `inFlight`, call `harvestReadyPbos(f, /*flushWaitOldest=*/true)` to reclaim the oldest slot.
3. Attach `texId` to `m_readFbo` (`GL_READ_FRAMEBUFFER`), check `f->glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE`:
   - Bind `writeSlot.pbo` to `GL_PIXEL_PACK_BUFFER`.
   - Call `f->glReadPixels(0, 0, m_width, m_height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);` (offset `0` inside bound PBO — **asynchronous DMA kickoff, returns immediately**).
   - Detach `GL_COLOR_ATTACHMENT0` (`0`).
   - `writeSlot.fence = f->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);`
   - `writeSlot.enqueueSeq = ++m_pboEnqueueSeq;`
   - `writeSlot.inFlight = (writeSlot.fence != nullptr);`
   - **CRITICAL**: Call `f->glFlush();` immediately after `glFenceSync`! Without `glFlush()`, if this frame is a **single static slide cut** (no subsequent frames rendered), the GL driver can leave the PBO DMA command sitting unsubmitted in the user-space command buffer indefinitely, causing `glClientWaitSync(..., timeout=0)` on the harvest timer to never see `GL_CONDITION_SATISFIED`!

#### Step D — Presentation Final-Frame Harvest Timer (Prevents 1-Frame Lag on Static Cuts)
Why this is mandatory in presentation software:
- When cutting from Slide A to static Slide B (or on the final frame of a `Dissolve` transition), `VirtualDisplayOutput` renders Slide B once (`m_sceneDirty` becomes `false`) and stops `m_frameTimer`. There is **no Frame `N+1`** to harvest Frame `N`'s PBO!
- Solution:
  1. Create a GUI-thread `QTimer* m_harvestTimer` (or `QObject` helper owned on `m_glThread`):
     - `setSingleShot(true)`, `setTimerType(Qt::PreciseTimer)`, `setInterval(6)` (6 ms — well within a single 16.6 ms 60 Hz frame).
  2. At the end of `submitFrame()`, if any `PboSlot` has `inFlight == true`:
     - Reset `m_harvestRetries = 0;`
     - If `!m_harvestTimer->isActive()`, call `m_harvestTimer->start(6);`.
  3. When `m_harvestTimer` fires on the Qt GUI thread:
     - If `!m_active.load() || !m_glContext`: return.
     - Enter `GlContextScope` + `restoreGlState`.
     - Call `harvestReadyPbos(f, /*flushWaitOldest=*/(++m_harvestRetries >= 6));` (polls non-blocking for the first ~30 ms; forces a bounded 4 ms flush-wait on retry 6 so a static slide is guaranteed to deliver within <= 36 ms even under extreme 4K GPU load).
     - If any `PboSlot` STILL has `inFlight == true` and `m_streaming.load()`:
       - Re-arm `m_harvestTimer->start(6);`.
  4. In `shutdown()`:
     - Stop `m_harvestTimer` and call `destroyGlResources()` (if on `m_glThread` and `m_glContext` is valid) **before** tearing down `m_loop` / `m_stream`.

---

## 4. Verification & Test Plan (`tests/GUITests.cpp`)

Update and run the full test suite in `cmake-build-debug` per `AGENTS.md`:

1. **Update `testVirtualObsDisplayHeadlessEngineAndPipeWireSink` (`tests/GUITests.cpp:952`)**:
   - Change:
     ```cpp
     #if defined(Q_OS_MACOS) || defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
             QVERIFY(!sink->requiresCpuReadback());
     #endif
     ```
   - Confirm line 963 (`sink->submitFrame(nullptr, nullptr, testFrame);`) still passes via the CPU fallback path when `rhi == nullptr`.

2. **Expand `testPipeWireObsVirtualDisplayEndToEndLoopback` (`tests/GUITests.cpp`)**:
   Verify all 6 existing assertions PLUS these PBO-specific invariants:
   - **Static Single-Cut Final-Frame Delivery (No Frame `N+1` Trap):**
     - Jump from Slide 0 (`#1040DD` blue lyrics) to Slide 1 (`#189AC4` 4K photo) with `"Cut"` transition (`transitionDurationMs == 0`), make **zero** extra `renderNextFrame()` calls manually, and assert via `QTRY_VERIFY_WITH_TIMEOUT` that OBS receives `#189AC4` within `< 500 ms` (proving `glFlush()` + `m_harvestTimer` drained the final in-flight PBO without needing another frame).
   - **Top-vs-Bottom Y-Orientation & 8-Bit Alpha Keying Check:**
     - On Slide 2 (transparent key/alpha lower-third overlay where `textBounds = QRect(200, 750, 1520, 250)` is in the **bottom** third of the `1920x1080` canvas):
       - Assert top half `(y = 40..400)` is pure transparent `rgba(0, 0, 0, 0)` (`alpha == 0`, zero yellow pixels in top half — proves image is NOT upside-down!).
       - Assert bottom lower-third `(y = 760..980)` has opaque `#FFEE22` glyph pixels (`alpha > 220`).
   - **Multi-Frame GPU Shader Dissolve Transition Check:**
     - Enable `transitionType = "Dissolve"`, `transitionDurationMs = 180` on `LiveOutputWindow`, cut between Slide 0 (blue) and Slide 1 (turquoise), and verify intermediate blended frames arrive smoothly followed by the final settled `#189AC4` frame after animation stops.
   - **Zero OpenGL Error Check:**
     - Assert `vOut->quickWindow()->rhi()->backend() != QRhi::OpenGLES2` OR `QOpenGLContext` reports `GL_NO_ERROR` after repeated slide switches and `engine->stop()`.

3. **Build & Run Commands (Mandatory per `AGENTS.md`)**:
   ```bash
   cmake --build cmake-build-debug --parallel
   ./cmake-build-debug/FOHMedia_GUITest
   ```
   Ensure **0 build warnings/errors** (`-Wall -Wextra -Wconversion`) and **100% pass rate** across all test cases.
