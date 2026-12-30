cmake_minimum_required(VERSION 3.21)

# Automatically use the vcpkg toolchain on Windows for Protobuf
if (WIN32 AND EXISTS "C:/Users/Stephen/Downloads/vcpkg/scripts/buildsystems/vcpkg.cmake")
    set(CMAKE_TOOLCHAIN_FILE "C:/Users/Stephen/Downloads/vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE STRING "Vcpkg toolchain file" FORCE)
endif()

# Set Qt prefix path for Windows
if (WIN32 AND EXISTS "C:/Qt/6.10.3/msvc2022_64")
    list(APPEND CMAKE_PREFIX_PATH "C:/Qt/6.10.3/msvc2022_64")
endif()

# Set Qt prefix path for Linux (/opt/Qt installation)
if (UNIX AND NOT APPLE AND EXISTS "/opt/Qt/6.10.3/gcc_64")
    list(PREPEND CMAKE_PREFIX_PATH "/opt/Qt/6.10.3/gcc_64")
endif()

# Set Qt and dependency prefix paths for macOS
if (APPLE)
    if (EXISTS "$ENV{HOME}/Qt/6.10.3/macos")
        list(APPEND CMAKE_PREFIX_PATH "$ENV{HOME}/Qt/6.10.3/macos")
    elseif (EXISTS "/opt/homebrew/opt/qt6")
        list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/qt6")
    elseif (EXISTS "/opt/homebrew/opt/qt")
        list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/qt")
    elseif (EXISTS "/usr/local/opt/qt6")
        list(APPEND CMAKE_PREFIX_PATH "/usr/local/opt/qt6")
    endif()
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew" "/usr/local")
endif()

project(FOHMedia)

if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

# Set the C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable Qt MOC/UIC/RCC automatically
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# SDL2 removed. Qt QML Windows are used for live display output.

# Find Qt6 (fall back to Qt5 if needed)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test Qml Quick Multimedia QuickControls2 GuiPrivate Network ShaderTools)
enable_testing()

if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
    pkg_check_modules(LIBDRM REQUIRED IMPORTED_TARGET libdrm)
    pkg_check_modules(GBM REQUIRED IMPORTED_TARGET gbm)
    pkg_check_modules(FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
endif()

# Find Protobuf (prefer CONFIG mode with module compatibility for full Abseil/Protobuf target dependencies)
set(protobuf_MODULE_COMPATIBLE ON)
find_package(Protobuf CONFIG QUIET)
if (NOT Protobuf_FOUND)
    find_package(Protobuf REQUIRED)
endif()

# Generate C++ sources from .proto files
file(GLOB PROTO_FILES "third_party/ProPresenter7-Proto/proto/*.proto")
protobuf_generate_cpp(PROTO_SRCS PROTO_HDRS ${PROTO_FILES})

# --- Core Library ---
add_library(fohmedia_core STATIC
    inc/DisplayEngine.h
    src/DisplayEngine.cpp
    src/ResizableRectItem.cpp
    inc/ResizableRectItem.h
    src/SlideLayout.cpp
    src/Slide.cpp
    inc/Slide.h
    src/SlideDeck.cpp
    inc/SlideDeck.h
    src/SlideDeckViewModel.cpp
    inc/SlideDeckViewModel.h
    src/ShowViewModel.cpp
    inc/ShowViewModel.h
    src/ArrangementViewModel.cpp
    inc/ArrangementViewModel.h
    src/Show.cpp
    inc/Show.h
    inc/SettingsManager.h
    src/SettingsManager.cpp
    inc/SlideLayout.h
    src/SlideLayout.cpp
    inc/FlowLayout.h
    src/FlowLayout.cpp
    inc/Arrangement.h
    src/Arrangement.cpp
    inc/DraggableComponentBtn.h
    inc/ArrangementDropZone.h
    inc/Library.h
    src/Library.cpp
    inc/ShowSerializer.h
    src/ShowSerializer.cpp
    inc/LyricsEditorViewModel.h
    src/LyricsEditorViewModel.cpp
    inc/LyricsSyntaxHighlighter.h
    src/LyricsSyntaxHighlighter.cpp
    inc/ScreenModel.h
    src/ScreenModel.cpp
    inc/ShortcutManager.h
    src/ShortcutManager.cpp
    inc/LayoutEditorViewModel.h
    src/LayoutEditorViewModel.cpp
    inc/ThemeManager.h
    src/ThemeManager.cpp
    inc/ProPresenterImporter.h
    src/ProPresenterImporter.cpp
    inc/MediaViewModel.h
    src/MediaViewModel.cpp
    inc/AppContext.h
    src/AppContext.cpp
        src/MediaImageProvider.cpp
    inc/TimerManager.h
    src/TimerManager.cpp
    inc/VirtualDisplayOutput.h
    src/VirtualDisplayOutput.cpp
    src/PipeWireFrameSink.cpp
    src/SyphonFrameSink.cpp
    src/SpoutFrameSink.cpp
    inc/CastMessageCodec.h
    src/CastMessageCodec.cpp
    inc/CastV2Client.h
    src/CastV2Client.cpp
    inc/ChromecastDiscovery.h
    src/ChromecastDiscovery.cpp
    inc/FontFileResolver.h
    src/FontFileResolver.cpp
    inc/StageProtocol.h
    src/StageProtocol.cpp
    inc/ChromecastDisplayOutput.h
    src/ChromecastDisplayOutput.cpp
    inc/ChromecastManager.h
    src/ChromecastManager.cpp
    inc/WebStageServer.h
    src/WebStageServer.cpp
    inc/ControlServer.h
    src/ControlServer.cpp
    ${PROTO_SRCS}
    ${PROTO_HDRS}
)

target_include_directories(fohmedia_core PUBLIC 
    inc
    SYSTEM ${CMAKE_CURRENT_BINARY_DIR}
)

target_link_libraries(fohmedia_core PUBLIC
    Qt6::Widgets
    Qt6::Qml
    Qt6::Quick
    Qt6::Multimedia
    Qt6::QuickControls2
    Qt6::GuiPrivate
    Qt6::Network
    protobuf::libprotobuf
)

if(APPLE)
    set(SYPHON_OBJC_SRCS
        third_party/Syphon/SyphonServerBase.m
        third_party/Syphon/SyphonMetalServer.m
        third_party/Syphon/SyphonServerRendererMetal.m
        third_party/Syphon/SyphonServerConnectionManager.m
        third_party/Syphon/SyphonServerDirectory.m
        third_party/Syphon/SyphonClientBase.m
        third_party/Syphon/SyphonMetalClient.m
        third_party/Syphon/SyphonClientConnectionManager.m
        third_party/Syphon/SyphonMessaging.m
        third_party/Syphon/SyphonMessageReceiver.m
        third_party/Syphon/SyphonMessageSender.m
        third_party/Syphon/SyphonCFMessageReceiver.m
        third_party/Syphon/SyphonCFMessageSender.m
        third_party/Syphon/SyphonMessageQueue.m
        third_party/Syphon/SyphonPrivate.m
    )
    target_sources(fohmedia_core PRIVATE
        ${SYPHON_OBJC_SRCS}
        third_party/Syphon/SyphonDispatch.c
    )
    set_source_files_properties(${SYPHON_OBJC_SRCS} PROPERTIES
        COMPILE_FLAGS "-fobjc-arc -include \"${CMAKE_CURRENT_SOURCE_DIR}/third_party/Syphon/Syphon_Prefix.pch\" -Wno-deprecated-declarations -Wno-unused-parameter -Wno-sign-conversion -Wno-shorten-64-to-32"
    )
    set_source_files_properties(third_party/Syphon/SyphonDispatch.c PROPERTIES
        COMPILE_FLAGS "-Wno-deprecated-declarations -Wno-unused-parameter -Wno-sign-conversion"
    )
    set_source_files_properties(src/SyphonFrameSink.cpp PROPERTIES
        LANGUAGE OBJCXX
        COMPILE_FLAGS "-fobjc-arc"
    )
    target_include_directories(fohmedia_core PUBLIC
        third_party
        third_party/Syphon
    )
    target_link_libraries(fohmedia_core PUBLIC
        "-framework ApplicationServices"
        "-framework Cocoa"
        "-framework Metal"
        "-framework QuartzCore"
        "-framework IOSurface"
        "-framework CoreVideo"
        "-framework CoreFoundation"
        "-framework CoreText"
    )
elseif(UNIX)
    target_link_libraries(fohmedia_core PUBLIC
        PkgConfig::PIPEWIRE
        PkgConfig::LIBDRM
        PkgConfig::GBM
        PkgConfig::FONTCONFIG
    )
elseif(WIN32)
    target_link_libraries(fohmedia_core PUBLIC
        d3d11
        dxgi
        dwrite
    )
endif()

if(MSVC)
    target_compile_options(fohmedia_core PRIVATE /W4)
else()
    target_compile_options(fohmedia_core PRIVATE -Wall -Wextra -Wconversion)
endif()

# --- Executable ---
set(FOHMEDIA_MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/Media/FOHMedia.icns")

if(APPLE)
    set_source_files_properties(
        ${FOHMEDIA_MACOS_ICON}
        "${CMAKE_CURRENT_SOURCE_DIR}/Media/BebasNeue-Regular.ttf"
        "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.png"
        PROPERTIES MACOSX_PACKAGE_LOCATION "Resources"
    )
    qt_add_executable(FOHMedia WIN32 MACOSX_BUNDLE
        src/main.cpp
        resources.qrc
        ${FOHMEDIA_MACOS_ICON}
        "${CMAKE_CURRENT_SOURCE_DIR}/Media/BebasNeue-Regular.ttf"
        "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.png"
    )
else()
    qt_add_executable(FOHMedia WIN32 MACOSX_BUNDLE src/main.cpp resources.qrc)
endif()

if(WIN32)
    target_sources(FOHMedia PRIVATE app_icon.rc)
endif()
target_link_libraries(FOHMedia PRIVATE fohmedia_core)
set_target_properties(FOHMedia PROPERTIES OUTPUT_NAME "FOHMedia")

if(APPLE)
    set_target_properties(FOHMedia PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_ICON_FILE "FOHMedia.icns"
        MACOSX_BUNDLE_BUNDLE_NAME "FOHMedia"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.fohmedia.fohmediashow"
        MACOSX_BUNDLE_INFO_STRING "FOHMedia Show Presentation Software"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0.0"
        MACOSX_BUNDLE_BUNDLE_VERSION "1.0.0"
    )
endif()

# Add QML module
qt_add_qml_module(FOHMedia
    URI fohmedia
    VERSION 0.0.5
    QML_FILES
        qml/Main.qml
        qml/ServicesView.qml
        qml/MediaView.qml
        qml/MediaPickerDialog.qml
        qml/LyricsEditorView.qml
        qml/SettingsView.qml
        qml/LayoutEditorView.qml
        qml/LayoutInspectorSection.qml
        qml/LayoutLayersPanel.qml
        qml/ResizableCanvasItem.qml
        qml/SlidePreview.qml
        qml/TextDropShadow.qml
        qml/TimerControlCard.qml
        qml/LiveOutputWindow.qml
        qml/DisplaysView.qml
        qml/FohToolTip.qml
        qml/FohIconButton.qml
        qml/FohDialog.qml
        qml/FohTextField.qml
    RESOURCES
        qml/qtquickcontrols2.conf
)

qt6_add_shaders(FOHMedia "fohmedia_shaders"
    PREFIX "/fohmedia"
    FILES
        shaders/cross_dissolve.frag
        shaders/rounded_clip.frag
        shaders/drop_shadow_h.frag
        shaders/drop_shadow.frag
)

# --- Bitfocus Companion Module Packaging ---
set(COMPANION_MODULE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/companion-module-fohmedia")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${COMPANION_MODULE_DIR}/package.json"
    "${COMPANION_MODULE_DIR}/companion/manifest.json"
)
file(READ "${COMPANION_MODULE_DIR}/companion/manifest.json" COMPANION_MANIFEST_JSON)
file(READ "${COMPANION_MODULE_DIR}/package.json" COMPANION_PACKAGE_JSON)
string(JSON COMPANION_MODULE_ID GET "${COMPANION_MANIFEST_JSON}" "id")
string(JSON COMPANION_MODULE_VERSION GET "${COMPANION_PACKAGE_JSON}" "version")
string(REGEX REPLACE "[^a-zA-Z0-9.-]" "-" COMPANION_MODULE_SAFE_STEM "${COMPANION_MODULE_ID}-${COMPANION_MODULE_VERSION}")
string(REGEX REPLACE "-+" "-" COMPANION_MODULE_SAFE_STEM "${COMPANION_MODULE_SAFE_STEM}")
set(COMPANION_MODULE_TGZ_NAME "${COMPANION_MODULE_SAFE_STEM}.tgz")
set(COMPANION_BUILT_TGZ "${CMAKE_BINARY_DIR}/companion-module/${COMPANION_MODULE_TGZ_NAME}")

file(GLOB_RECURSE COMPANION_MODULE_SOURCES CONFIGURE_DEPENDS
    "${COMPANION_MODULE_DIR}/src/*.ts"
    "${COMPANION_MODULE_DIR}/companion/*"
)

add_custom_command(
    OUTPUT "${COMPANION_BUILT_TGZ}"
    COMMAND "${CMAKE_COMMAND}"
        "-DCOMPANION_SOURCE_DIR=${COMPANION_MODULE_DIR}"
        "-DOUTPUT_TGZ=${COMPANION_BUILT_TGZ}"
        "-DEXPECTED_TGZ_NAME=${COMPANION_MODULE_TGZ_NAME}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build_companion_module.cmake"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build_companion_module.cmake"
        "${COMPANION_MODULE_DIR}/package.json"
        "${COMPANION_MODULE_DIR}/package-lock.json"
        "${COMPANION_MODULE_DIR}/tsconfig.json"
        ${COMPANION_MODULE_SOURCES}
    COMMENT "Building and packaging Bitfocus Companion module (${COMPANION_MODULE_TGZ_NAME})..."
    VERBATIM
)

add_custom_target(companion_module ALL DEPENDS "${COMPANION_BUILT_TGZ}")
add_dependencies(FOHMedia companion_module)

if (APPLE)
    set(FOHMEDIA_COMPANION_STAGE_DIR "$<TARGET_BUNDLE_DIR:FOHMedia>/Contents/Resources/companion")
else()
    set(FOHMEDIA_COMPANION_STAGE_DIR "$<TARGET_FILE_DIR:FOHMedia>/companion")
endif()

# Copy the resource files and packaged Companion module after compilation
if (APPLE)
    add_custom_command(TARGET FOHMedia POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:FOHMedia>/Contents/Resources"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${FOHMEDIA_MACOS_ICON}"
            "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.png"
            "${CMAKE_CURRENT_SOURCE_DIR}/Media/BebasNeue-Regular.ttf"
            "$<TARGET_BUNDLE_DIR:FOHMedia>/Contents/Resources"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${FOHMEDIA_COMPANION_STAGE_DIR}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${FOHMEDIA_COMPANION_STAGE_DIR}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${COMPANION_BUILT_TGZ}"
            "${FOHMEDIA_COMPANION_STAGE_DIR}/${COMPANION_MODULE_TGZ_NAME}"
    )
else()
    add_custom_command(TARGET FOHMedia POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.png"
            "${CMAKE_CURRENT_SOURCE_DIR}/Media/BebasNeue-Regular.ttf"
            $<TARGET_FILE_DIR:FOHMedia>
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${FOHMEDIA_COMPANION_STAGE_DIR}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${FOHMEDIA_COMPANION_STAGE_DIR}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${COMPANION_BUILT_TGZ}"
            "${FOHMEDIA_COMPANION_STAGE_DIR}/${COMPANION_MODULE_TGZ_NAME}"
    )
endif()

# Keep staged Companion .tgz up-to-date even when only Companion TypeScript/manifest files change
set(COMPANION_STAGE_STAMP "${CMAKE_BINARY_DIR}/companion-module/.staged-$<CONFIG>.stamp")
add_custom_command(
    OUTPUT "${COMPANION_STAGE_STAMP}"
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${FOHMEDIA_COMPANION_STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${FOHMEDIA_COMPANION_STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${COMPANION_BUILT_TGZ}"
        "${FOHMEDIA_COMPANION_STAGE_DIR}/${COMPANION_MODULE_TGZ_NAME}"
    COMMAND ${CMAKE_COMMAND} -E touch "${COMPANION_STAGE_STAMP}"
    DEPENDS FOHMedia "${COMPANION_BUILT_TGZ}"
    COMMENT "Staging Companion module package (${COMPANION_MODULE_TGZ_NAME}) into application output..."
    VERBATIM
)
add_custom_target(stage_companion_module ALL DEPENDS "${COMPANION_STAGE_STAMP}")

if (WIN32)
    # Find and run windeployqt to automatically copy all required Qt DLLs next to the executable
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "C:/Qt/6.10.3/msvc2022_64/bin")
    if (WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET FOHMedia POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}" --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml" --no-translations "$<TARGET_FILE:FOHMedia>"
            COMMENT "Running windeployqt to copy Qt DLLs..."
        )
    endif()
endif()

if (APPLE)
    find_program(MACDEPLOYQT_EXECUTABLE macdeployqt HINTS
        "${QT_DIR}/bin"
        "$ENV{QT_DIR}/bin"
        "$ENV{HOME}/Qt/6.10.3/macos/bin"
        "/opt/homebrew/opt/qt6/bin"
        "/opt/homebrew/bin"
        PATH_SUFFIXES bin
    )
    if (MACDEPLOYQT_EXECUTABLE)
        set(MAC_DEPLOY_LIBPATHS -libpath=/opt/homebrew/opt/abseil/lib -libpath=/opt/homebrew/opt/protobuf/lib)
        add_custom_target(deploy_mac
            DEPENDS FOHMedia stage_companion_module
            COMMAND "${MACDEPLOYQT_EXECUTABLE}" "$<TARGET_BUNDLE_DIR:FOHMedia>" -qmldir="${CMAKE_CURRENT_SOURCE_DIR}/qml" ${MAC_DEPLOY_LIBPATHS} -always-overwrite -appstore-compliant -codesign=-
            COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_BUNDLE_DIR:FOHMedia>/Contents/PlugIns/sqldrivers"
            COMMENT "Running macdeployqt to bundle Qt frameworks and plugins..."
        )
        add_custom_target(create_dmg
            DEPENDS deploy_mac stage_companion_module
            COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/package_macos_dmg.sh"
                    "$<TARGET_BUNDLE_DIR:FOHMedia>"
                    "${CMAKE_BINARY_DIR}/FOHMedia.dmg"
                    "${CMAKE_CURRENT_SOURCE_DIR}/Media/FOHMedia.icns"
                    "FOHMedia"
                    "${COMPANION_BUILT_TGZ}"
            COMMENT "Creating standard macOS Drag-and-Drop DMG installer package with custom icon..."
        )
    endif()
endif()

if(UNIX AND NOT APPLE)
    configure_file(FOHMedia.desktop.in FOHMedia.desktop @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/FOHMedia.desktop DESTINATION share/applications)

    # Resolve qmake location to pass to linuxdeployqt
    get_target_property(QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)

    # Add custom target for generating tar.gz using linuxdeployqt
    add_custom_target(create_tar_gz
        DEPENDS FOHMedia stage_companion_module
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/linux/package_linux_tar_gz.sh"
                "$<TARGET_FILE:FOHMedia>"
                "${CMAKE_BINARY_DIR}/FOHMedia-1.0.0-linux.tar.gz"
                "${CMAKE_CURRENT_SOURCE_DIR}"
                "${QMAKE_EXECUTABLE}"
                "${COMPANION_BUILT_TGZ}"
        COMMENT "Creating standalone tar.gz for Linux with linuxdeployqt..."
    )
endif()

# --- Testing ---
add_executable(FOHMedia_GUITest tests/GUITests.cpp)
target_link_libraries(FOHMedia_GUITest PRIVATE fohmedia_core Qt6::Test)
qt_add_resources(FOHMedia_GUITest "fohmedia_test_qml"
    PREFIX "/fohmedia"
    FILES
        qml/LiveOutputWindow.qml
        qml/SlidePreview.qml
        qml/TextDropShadow.qml
)
qt6_add_shaders(FOHMedia_GUITest "fohmedia_test_shaders"
    PREFIX "/fohmedia"
    FILES
        shaders/cross_dissolve.frag
        shaders/rounded_clip.frag
        shaders/drop_shadow_h.frag
        shaders/drop_shadow.frag
)
add_test(NAME GUITests COMMAND FOHMedia_GUITest)
if (WIN32)
    add_custom_command(TARGET FOHMedia_GUITest POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt6::Test>"
            "$<TARGET_FILE_DIR:FOHMedia_GUITest>"
        COMMENT "Copying Qt6::Test DLL next to FOHMedia_GUITest..."
    )
endif()

# add_executable(test_engine sandbox/test_engine.cpp)
# target_link_libraries(test_engine PRIVATE fohmedia_core Qt6::Test)

# --- Installation & Packaging ---
install(TARGETS FOHMedia DESTINATION .)
if (APPLE)
    install(FILES "${COMPANION_BUILT_TGZ}" DESTINATION "Companion")
else()
    install(FILES
        "$<TARGET_RUNTIME_DLLS:FOHMedia>"
        "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/Media/BebasNeue-Regular.ttf"
        DESTINATION .
    )
    install(FILES "${COMPANION_BUILT_TGZ}" DESTINATION "companion")
endif()

set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE.txt")

if (WIN32)
    if (WINDEPLOYQT_EXECUTABLE)
        install(CODE "execute_process(COMMAND \"${WINDEPLOYQT_EXECUTABLE}\" --qmldir \"${CMAKE_CURRENT_SOURCE_DIR}/qml\" --no-translations \"\${CMAKE_INSTALL_PREFIX}/FOHMedia.exe\")")
    endif()
    
    set(CPACK_GENERATOR "NSIS")
    set(CPACK_PACKAGE_NAME "FOHMedia")
    set(CPACK_PACKAGE_VENDOR "FOHMedia")
    set(CPACK_PACKAGE_VERSION "1.0.0")
    set(CPACK_PACKAGE_FILE_NAME "FOHMedia-1.0.0-win64")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "FOHMedia")
    
    # NSIS specific configurations for Start Menu shortcuts
    set(CPACK_NSIS_DISPLAY_NAME "FOHMedia")
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
    set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.ico")
    set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/Media/logo0.ico")
    set(CPACK_PACKAGE_EXECUTABLES "FOHMedia;FOHMedia")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "FOHMedia.exe")
    
    include(CPack)
    
    # Explicit custom target for CPack so it appears in IDE target lists
    add_custom_target(create_installer
        DEPENDS FOHMedia stage_companion_module
        COMMAND ${CMAKE_CPACK_COMMAND} -G NSIS
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Generating Windows Installer via CPack..."
    )
elseif (APPLE)
    set(CPACK_GENERATOR "DragNDrop")
    set(CPACK_PACKAGE_NAME "FOHMedia")
    set(CPACK_PACKAGE_VENDOR "FOHMedia")
    set(CPACK_PACKAGE_VERSION "1.0.0")
    set(CPACK_PACKAGE_FILE_NAME "FOHMedia-1.0.0-macos")
    set(CPACK_DMG_VOLUME_NAME "FOHMedia")
    set(CPACK_DMG_VOLUME_ICON "${CMAKE_CURRENT_SOURCE_DIR}/Media/FOHMedia.icns")
    include(CPack)
endif()
