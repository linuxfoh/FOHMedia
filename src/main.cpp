#include <QApplication>
#include <QStyleHints>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QSplashScreen>
#include <QTimer>
#include <QPixmap>
#include <QFontDatabase>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QQuickStyle>

#include "AppContext.h"
#include "QuitEventFilter.h"
#include "ShowViewModel.h"
#include "SlideDeckViewModel.h"
#include "ArrangementViewModel.h"
#include "LyricsEditorViewModel.h"
#include "LayoutEditorViewModel.h"
#include "DisplayEngine.h"
#include "MediaImageProvider.h"
#include "ChromecastManager.h"
#include "ChromecastDiscovery.h"
#include "WebStageServer.h"

#if defined(Q_OS_WIN)
// Request the high-performance discrete GPU by default on hybrid Windows laptops
// (NVIDIA Optimus / AMD PowerXpress) so FOHMedia runs on the same DXGI adapter as
// OBS Studio (required for zero-copy Spout2 OpenSharedResource) and gets full GPU
// throughput for 4K outputs, shader transitions, and D3D11VA video decoding.
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char *argv[]) {
    // Suppress noisy FFmpeg, Qt Multimedia (including av_dump_format), and Wayland text input logs
    // Must be set before any Qt call initializes QLoggingRegistry.
    qputenv("QT_LOGGING_RULES", "qt.multimedia.*=false;qt.qpa.wayland.textinput=false");
    QLoggingCategory::setFilterRules(QStringLiteral(
        "qt.multimedia.*=false\n"
        "qt.qpa.wayland.textinput=false"
    ));

    // Suppress low-level FFmpeg and hardware decoder stderr spam
    qputenv("AV_LOG_LEVEL", "quiet");
    qputenv("VDPAU_LOG", "0");
    qputenv("LIBVA_MESSAGING_LEVEL", "0");

    // Force Qt Quick Controls to use the Fusion style
    // (Bypasses CMake's qtquickcontrols2.conf resource nesting bug)
    qputenv("QT_QUICK_CONTROLS_STYLE", "Fusion");

    // Keep default window surfaces opaque (XRGB8888) so the main 1920x1080 studio window and
    // fullscreen physical displays skip per-frame Wayland/X11 desktop background alpha-blending
    // and remain eligible for direct KMS hardware scanout. Windowed live views that need desktop
    // transparency request an 8-bit alpha buffer explicitly per window in DisplayEngine::setupView.
    QQuickWindow::setDefaultAlphaBuffer(false);

    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/icon.png"));
    app.setApplicationName("FOHMedia");

#ifdef Q_OS_MAC
    // Increase default font size on macOS so standard Labels and Switches are legible
    QFont macFont = app.font();
    macFont.setPixelSize(14);
    app.setFont(macFont);
#endif

    app.setStyle("Fusion");
    QQuickStyle::setStyle("Fusion");
    app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);

    // Build a true Dark Palette for the Fusion style (fixes white comboboxes/text inputs)
    QPalette darkPalette;
    darkPalette.setColor(QPalette::Window, QColor(53, 53, 53));
    darkPalette.setColor(QPalette::WindowText, Qt::white);
    darkPalette.setColor(QPalette::Base, QColor(42, 42, 42));
    darkPalette.setColor(QPalette::AlternateBase, QColor(66, 66, 66));
    darkPalette.setColor(QPalette::ToolTipBase, QColor(30, 30, 30));
    darkPalette.setColor(QPalette::ToolTipText, Qt::white);
    darkPalette.setColor(QPalette::Text, Qt::white);
    darkPalette.setColor(QPalette::Button, QColor(53, 53, 53));
    darkPalette.setColor(QPalette::ButtonText, Qt::white);
    darkPalette.setColor(QPalette::BrightText, Qt::red);
    darkPalette.setColor(QPalette::Link, QColor(42, 130, 218));
    darkPalette.setColor(QPalette::Highlight, QColor(42, 130, 218));
    darkPalette.setColor(QPalette::HighlightedText, Qt::black);
    darkPalette.setColor(QPalette::Disabled, QPalette::Text, Qt::darkGray);
    darkPalette.setColor(QPalette::Disabled, QPalette::ButtonText, Qt::darkGray);
    app.setPalette(darkPalette);

    // Load fonts
    QFontDatabase::addApplicationFont(":/default_font.ttf");
    QFontDatabase::addApplicationFont(":/fohmedia/fonts/BebasNeue-Regular.ttf");

    QString appDir = QCoreApplication::applicationDirPath();
    QStringList fontSearchPaths = {
        appDir + "/../Resources/BebasNeue-Regular.ttf",
        appDir + "/BebasNeue-Regular.ttf",
        appDir + "/Media/BebasNeue-Regular.ttf"
    };
    for (const QString& fontPath : fontSearchPaths) {
        if (QFile::exists(fontPath)) {
            QFontDatabase::addApplicationFont(fontPath);
        }
    }
    
    // Use 'Inter' if available; otherwise fall back to the platform UI font
    // to avoid Qt's missing-font alias lookup cost and warning.
    QFont defaultFont = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
#ifndef Q_OS_MACOS
    if (QFontDatabase::hasFamily(QStringLiteral("Inter"))) {
        defaultFont = QFont(QStringLiteral("Inter"));
    }
#endif
    defaultFont.setPointSize(11);
    app.setFont(defaultFont);

    // Formal application namespace for settings
    QCoreApplication::setApplicationName("FOHMedia");

    // Check settings to see if HW Video Decoding is explicitly disabled by the user
    // We must parse the JSON manually here because AppContext/SettingsManager aren't created yet.
    QString configPath = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QFile settingsFile(QDir(configPath).absoluteFilePath("settings.json"));
    bool disableHwVideo = false;
    if (settingsFile.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(settingsFile.readAll());
        if (doc.isObject() && doc.object().value("disableHwVideo").toBool()) {
            disableHwVideo = true;
        }
    }
    
    if (disableHwVideo) {
        // Disable hardware acceleration for video decoding (fixes D3D11VA/DXVA2 probe errors on Windows VMs).
        // Use "," (Qt 6's empty-list sentinel) instead of "": on Windows CRT, qputenv(var, "") calls
        // _putenv_s(var, ""), which deletes/unsets the variable instead of setting an empty list.
        qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", ",");
    } else if (qEnvironmentVariableIsEmpty("QT_FFMPEG_DECODING_HW_DEVICE_TYPES")) {
#if defined(Q_OS_LINUX)
        // Prefer modern VA-API / CUDA / DRM / Vulkan hardware video decoding on Linux and skip legacy VDPAU probing
        qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "vaapi,cuda,drm,vulkan");
#endif
    }

    // Optional splash screen (useful if loading takes a moment)
    // QSplashScreen* splash = nullptr;
    // QPixmap splashPix(":/fohmedia/images/splash.png");
    // if (!splashPix.isNull()) {
    //     splash = new QSplashScreen(splashPix);
    //     splash->show();
    //     app.processEvents();
    // }

    QQmlApplicationEngine qmlEngine;
    qmlEngine.addImageProvider("media", new MediaImageProvider);

    // Create the AppContext and explicitly register it as a singleton.
    // This circumvents the issue where qt_add_qml_module fails to scan QML_ELEMENT 
    // inside the fohmedia_core static library.
    AppContext* appContext = new AppContext(&qmlEngine, &app);
    qmlRegisterSingletonInstance("fohmedia", 0, 5, "AppContext", appContext);

    // Register the underlying types so QML can read their properties/signals
    qmlRegisterUncreatableType<ShowViewModel>("fohmedia", 1, 0, "ShowViewModel", "Provided by AppContext");
    qmlRegisterUncreatableType<SlideDeckViewModel>("fohmedia", 1, 0, "SlideDeckViewModel", "Provided by AppContext");
    qmlRegisterUncreatableType<ArrangementViewModel>("fohmedia", 1, 0, "ArrangementViewModel", "Provided by AppContext");
    qmlRegisterUncreatableType<LyricsEditorViewModel>("fohmedia", 1, 0, "LyricsEditorViewModel", "Provided by AppContext");
    qmlRegisterUncreatableType<LayoutEditorViewModel>("fohmedia", 1, 0, "LayoutEditorViewModel", "Provided by AppContext");
    qmlRegisterUncreatableType<DisplayEngine>("fohmedia", 1, 0, "DisplayEngine", "Provided by AppContext");
    qmlRegisterUncreatableType<ChromecastManager>("fohmedia", 1, 0, "ChromecastManager", "Provided by AppContext");
    qmlRegisterUncreatableType<ChromecastDiscovery>("fohmedia", 1, 0, "ChromecastDiscovery", "Provided by AppContext");
    qmlRegisterUncreatableType<WebStageServer>("fohmedia", 1, 0, "WebStageServer", "Provided by AppContext");

    using namespace Qt::StringLiterals;
    const QUrl url(u"qrc:/fohmedia/qml/Main.qml"_s);
    QObject::connect(&qmlEngine, &QQmlApplicationEngine::objectCreationFailed,
        &app, []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    qmlEngine.load(url);
    if (auto* mainWindow = qobject_cast<QQuickWindow*>(qmlEngine.rootObjects().value(0))) {
        app.installEventFilter(new QuitEventFilter(mainWindow, &app));
    }

    // if (splash) {
    //     // This tells Qt to run the code inside the brackets after exactly 2000 milliseconds.
    //     // It does NOT freeze your app, so your main window will load and run normally in the background.
    //     QTimer::singleShot(2000, splash, [splash]() {
    //         splash->finish(nullptr);
    //         splash->deleteLater();
    //     });
    // }

    // Run Qt event loop
    return app.exec();
}
