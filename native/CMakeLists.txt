cmake_minimum_required(VERSION 3.24)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" SCAMSCALER_VERSION_RAW)
string(STRIP "${SCAMSCALER_VERSION_RAW}" SCAMSCALER_VERSION_STR)
if(NOT SCAMSCALER_VERSION_STR MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "Ungültige VERSION.txt-Datei: '${SCAMSCALER_VERSION_STR}' (erwartet: X.Y.Z)")
endif()

project(ScamScaler VERSION ${SCAMSCALER_VERSION_STR} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(SCAMSCALER_ENABLE_CHIAKI "Integrate libchiaki (AGPL-3.0) for PS5 Remote Play" ON)
option(SCAMSCALER_ENABLE_RIFE_NCNN "Integrate persistent ncnn Vulkan RIFE engine (MIT/BSD)" ON)
option(SCAMSCALER_ENABLE_FSR1 "Enable AMD FidelityFX FSR 1.0 EASU/RCAS spatial shaders (MIT)" ON)
option(SCAMSCALER_BUILD_TESTS "Build core math and logic unit tests" ON)

add_compile_definitions(
    SCAMSCALER_VERSION="${PROJECT_VERSION}"
    SCAMSCALER_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    SCAMSCALER_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    SCAMSCALER_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    SCAMSCALER_GITHUB_REPO="Scamer2005/ScamScaler"
    UNICODE
    _UNICODE
)

if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive- /EHsc)
endif()

# Platform-independent core library (compilable & testable on Windows and Linux)
add_library(scamscaler_core STATIC
    src/pipeline/DuplicateFrameDetector.cpp
    src/pipeline/ColorGradingMath.cpp
    src/pipeline/PipelineSupervisor.cpp
    src/input/KmTranslator.cpp
    src/input/Ps5InputMapper.cpp
    src/updater/SemVer.cpp
)
target_include_directories(scamscaler_core PUBLIC src)

if(WIN32)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Multimedia Network)
    find_package(Vulkan QUIET)
    find_package(ncnn CONFIG QUIET)

    set(SCAMSCALER_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/resources/scamscaler.ico")
    string(REPLACE "/" "\\\\" SCAMSCALER_ICON_PATH "${SCAMSCALER_ICON_PATH}")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/installer/app.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
        @ONLY
    )

    set(SCAMSCALER_WIN_SOURCES
        src/app/main.cpp
        src/app/BackendBridge.hpp
        src/app/BackendBridge.cpp
        src/app/LiveOutputItem.hpp
        src/app/LiveOutputItem.cpp
        src/gpu/GpuCapabilities.cpp
        src/gpu/DxgiDesktopCapturer.hpp
        src/gpu/DxgiDesktopCapturer.cpp
        src/gpu/D3D11VideoProcessor.hpp
        src/gpu/D3D11VideoProcessor.cpp
        src/pipeline/RifeVulkanEngine.cpp
        src/pipeline/FfmpegVideoDecoder.hpp
        src/pipeline/FfmpegVideoDecoder.cpp
        src/sources/ChiakiRemotePlaySource.hpp
        src/sources/ChiakiRemotePlaySource.cpp
        src/updater/GitHubUpdater.cpp
        src/updater/ConfigStore.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
    )

    qt_add_executable(ScamScaler WIN32 ${SCAMSCALER_WIN_SOURCES})

    if(COMMAND qt_policy)
        qt_policy(SET QTP0001 NEW)
        qt_policy(SET QTP0004 NEW)
    endif()

    set_source_files_properties(qml/Main.qml PROPERTIES
        QT_RESOURCE_ALIAS Main.qml
    )

    qt_add_qml_module(ScamScaler
        URI ScamScaler
        VERSION 1.0
        QML_FILES
            qml/Main.qml
        RESOURCES
            resources/scamscaler.ico
            resources/scamscaler.png
            shaders/color_grade.hlsl
            shaders/color_grade.comp
            shaders/fsr1_rcas.hlsl
    )

    target_link_libraries(ScamScaler PRIVATE
        scamscaler_core
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Multimedia
        Qt6::Network
        d3d11
        dxgi
        d3dcompiler
        mf
        mfplat
        mfreadwrite
        mfuuid
        windowsapp
        winhttp
        bcrypt
        wintrust
        crypt32
        shell32
        user32
        gdi32
    )

    if(Vulkan_FOUND)
        target_link_libraries(ScamScaler PRIVATE Vulkan::Vulkan)
        target_compile_definitions(ScamScaler PRIVATE SCAMSCALER_HAS_VULKAN=1)
        message(STATUS "Vulkan SDK gefunden: ${Vulkan_VERSION}")
    else()
        message(WARNING "Vulkan SDK nicht gefunden — RIFE-Vulkan-Backend wird im Fallback-Modus gebaut.")
    endif()

    if(SCAMSCALER_ENABLE_CHIAKI)
        if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/chiaki-ng/CMakeLists.txt")
            set(CHIAKI_ENABLE_GUI OFF CACHE BOOL "" FORCE)
            set(CHIAKI_ENABLE_CLI OFF CACHE BOOL "" FORCE)
            set(CHIAKI_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
            set(CHIAKI_ENABLE_STEAM_SHORTCUT OFF CACHE BOOL "" FORCE)
            set(CHIAKI_ENABLE_STEAMDECK_NATIVE "OFF" CACHE STRING "" FORCE)
            set(CHIAKI_ENABLE_SETSU "OFF" CACHE STRING "" FORCE)
            set(CHIAKI_ENABLE_FFMPEG_DECODER "OFF" CACHE STRING "" FORCE)
            set(CHIAKI_ENABLE_PI_DECODER "OFF" CACHE STRING "" FORCE)
            add_subdirectory(third_party/chiaki-ng third_party/chiaki-ng-build EXCLUDE_FROM_ALL)
            target_link_libraries(ScamScaler PRIVATE chiaki-lib)
            target_compile_definitions(ScamScaler PRIVATE SCAMSCALER_HAS_CHIAKI=1)
            message(STATUS "libchiaki (AGPL-3.0) wird verlinkt.")
        else()
            message(STATUS "third_party/chiaki-ng nicht vorhanden — baue ohne libchiaki (Submodule optional für Grundbuild).")
        endif()
    endif()

    if(SCAMSCALER_ENABLE_RIFE_NCNN AND ncnn_FOUND)
        target_link_libraries(ScamScaler PRIVATE ncnn)
        target_compile_definitions(ScamScaler PRIVATE SCAMSCALER_HAS_NCNN=1)
        message(STATUS "ncnn gefunden — RIFE Vulkan Engine aktiv.")
    endif()

    find_path(FFMPEG_INCLUDE_DIR libavcodec/avcodec.h)
    find_library(AVCODEC_LIB avcodec)
    find_library(AVUTIL_LIB avutil)
    find_library(SWSCALE_LIB swscale)
    if(FFMPEG_INCLUDE_DIR AND AVCODEC_LIB AND AVUTIL_LIB AND SWSCALE_LIB)
        target_include_directories(ScamScaler PRIVATE ${FFMPEG_INCLUDE_DIR})
        target_link_libraries(ScamScaler PRIVATE ${AVCODEC_LIB} ${AVUTIL_LIB} ${SWSCALE_LIB})
        target_compile_definitions(ScamScaler PRIVATE SCAMSCALER_HAS_FFMPEG=1)
        message(STATUS "FFmpeg gefunden — H.264/HEVC D3D11VA Hardware-Decoding aktiv.")
    else()
        message(STATUS "FFmpeg nicht gefunden — baue ohne FFmpeg (optional via vcpkg).")
    endif()

    set_target_properties(ScamScaler PROPERTIES
        WIN32_EXECUTABLE TRUE
        OUTPUT_NAME "ScamScaler"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )

    install(TARGETS ScamScaler RUNTIME DESTINATION .)
    install(FILES THIRD_PARTY_NOTICES.md LICENSE_AND_COMPLIANCE.md DESTINATION .)
    install(DIRECTORY shaders/ DESTINATION shaders)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/models")
        install(DIRECTORY resources/models/ DESTINATION models)
    endif()
endif()

if(SCAMSCALER_BUILD_TESTS)
    enable_testing()
    add_executable(scamscaler_core_tests tests/core_math_test.cpp)
    target_link_libraries(scamscaler_core_tests PRIVATE scamscaler_core)
    add_test(NAME core_math_test COMMAND scamscaler_core_tests)
endif()
