cmake_minimum_required(VERSION 3.18)

project(TVForge VERSION 1.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# --- Options ------------------------------------------------------------------
if(WIN32 OR ANDROID)
    set(TVFORGE_BUNDLED_HACKRF_DEFAULT ON)
else()
    set(TVFORGE_BUNDLED_HACKRF_DEFAULT OFF)
endif()
option(TVFORGE_BUNDLED_HACKRF
       "Build the bundled libhackrf (src/third_party/libhackrf) instead of the system one"
       ${TVFORGE_BUNDLED_HACKRF_DEFAULT})
option(TVFORGE_QT_CAPTURE
       "Capture the camera and the microphone with Qt Multimedia instead of FFmpeg devices"
       ${ANDROID})
set(TVFORGE_DEPS_DIR "" CACHE PATH
    "Folder with prebuilt FFmpeg, libusb and FFTW (include/ and lib/): Android, manual builds")

# --- Compiler settings --------------------------------------------------------
if(MSVC)
    add_compile_options(/utf-8 /permissive- /Zc:__cplusplus /bigobj)
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS _CRT_DECLARE_NONSTDC_NAMES=1)
    set(TVFORGE_OPT_FLAGS /O2)
    set(TVFORGE_NO_WARNINGS /w)
else()
    if(WIN32)
        add_compile_definitions(_USE_MATH_DEFINES)
    endif()
    set(TVFORGE_OPT_FLAGS -O3)
    set(TVFORGE_NO_WARNINGS -w)
endif()

# --- Qt -------------------------------------------------------------------------
set(TVFORGE_QT_COMPONENTS Core Gui Qml Quick QuickControls2)
if(TVFORGE_QT_CAPTURE)
    list(APPEND TVFORGE_QT_COMPONENTS Multimedia)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS ${TVFORGE_QT_COMPONENTS})
if(ANDROID AND Qt6_VERSION VERSION_LESS 6.8)
    message(FATAL_ERROR "The Android build needs Qt 6.8 or later (found ${Qt6_VERSION})")
endif()
find_package(Threads REQUIRED)
if(COMMAND qt_standard_project_setup)
    qt_standard_project_setup()
else()
    set(CMAKE_AUTOMOC ON)
endif()

# --- FFmpeg and FFTW ------------------------------------------------------------
#  Linux:   pkg-config (distribution packages)
#  Windows: vcpkg (vcpkg.json manifest, see build_windows.bat)
#  Android: TVFORGE_DEPS_DIR (built by packaging/android/build_deps.sh)
add_library(tvforge_ffmpeg INTERFACE)
add_library(tvforge_fftw INTERFACE)
set(TVFORGE_HAVE_FFTW OFF)
set(TVFORGE_FFMPEG_LIBS avformat avcodec avdevice avutil swscale swresample)
if(TVFORGE_DEPS_DIR)
    target_include_directories(tvforge_ffmpeg INTERFACE ${TVFORGE_DEPS_DIR}/include)
    foreach(lib ${TVFORGE_FFMPEG_LIBS})
        find_library(TVFORGE_LIB_${lib} NAMES ${lib}_tvf ${lib} PATHS ${TVFORGE_DEPS_DIR}/lib
                     NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
        target_link_libraries(tvforge_ffmpeg INTERFACE ${TVFORGE_LIB_${lib}})
    endforeach()
    find_library(TVFORGE_LIB_fftw3f NAMES fftw3f PATHS ${TVFORGE_DEPS_DIR}/lib
                 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    if(TVFORGE_LIB_fftw3f)
        target_include_directories(tvforge_fftw INTERFACE ${TVFORGE_DEPS_DIR}/include)
        target_link_libraries(tvforge_fftw INTERFACE ${TVFORGE_LIB_fftw3f})
        set(TVFORGE_HAVE_FFTW ON)
    endif()
elseif(MSVC)
    # Not find_package(FFMPEG): Windows file names ignore case, so CMake would
    # load Qt's own FindFFmpeg.cmake instead of vcpkg's FindFFMPEG.cmake, and
    # Qt's only returns avcodec, avformat and avutil.
    find_path(TVFORGE_FFMPEG_INCLUDE_DIR libavdevice/avdevice.h REQUIRED)
    target_include_directories(tvforge_ffmpeg INTERFACE ${TVFORGE_FFMPEG_INCLUDE_DIR})
    foreach(lib ${TVFORGE_FFMPEG_LIBS})
        find_library(TVFORGE_LIB_${lib} NAMES ${lib} REQUIRED)
        target_link_libraries(tvforge_ffmpeg INTERFACE ${TVFORGE_LIB_${lib}})
    endforeach()
    find_package(FFTW3f CONFIG QUIET)
    if(TARGET FFTW3::fftw3f)
        target_link_libraries(tvforge_fftw INTERFACE FFTW3::fftw3f)
        set(TVFORGE_HAVE_FFTW ON)
    endif()
else()
    find_package(PkgConfig REQUIRED)
    # FFmpeg 5.1 or later (new channel layout API): Ubuntu 24.04, Debian 12.
    # Ubuntu 22.04 (FFmpeg 4.4): use the AppImage (make_appimage.sh).
    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
        libavformat>=59.27 libavcodec>=59.37 libavdevice>=59.7 libavutil>=57.28
        libswscale>=6.7 libswresample>=4.7)
    target_link_libraries(tvforge_ffmpeg INTERFACE PkgConfig::FFMPEG)
    pkg_check_modules(FFTW3F IMPORTED_TARGET fftw3f)
    if(FFTW3F_FOUND)
        target_link_libraries(tvforge_fftw INTERFACE PkgConfig::FFTW3F)
        set(TVFORGE_HAVE_FFTW ON)
    endif()
endif()
if(TVFORGE_HAVE_FFTW)
    message(STATUS "FFT backend: FFTW3 (single precision)")
else()
    message(WARNING "fftw3f not found: using the slower built-in FFT")
endif()

# --- libhackrf ------------------------------------------------------------------
if(TVFORGE_BUNDLED_HACKRF)
    if(TVFORGE_DEPS_DIR)
        find_path(LIBUSB_INCLUDE_DIR libusb.h PATHS ${TVFORGE_DEPS_DIR}/include
                  PATH_SUFFIXES libusb-1.0 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
        find_library(LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0 PATHS ${TVFORGE_DEPS_DIR}/lib
                     NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
    else()
        find_path(LIBUSB_INCLUDE_DIR libusb.h PATH_SUFFIXES libusb-1.0 REQUIRED)
        find_library(LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0 REQUIRED)
    endif()
    if(MSVC)
        find_package(PThreads4W REQUIRED) # vcpkg "pthreads"
    endif()
    add_subdirectory(src/third_party/libhackrf)
    set(TVFORGE_HACKRF hackrf_bundled)
else()
    # system libhackrf, located directly (its .pc file may point to libusb
    # headers that are not installed, and only hackrf.h is needed here)
    find_path(HACKRF_INCLUDE_DIR libhackrf/hackrf.h REQUIRED)
    find_library(HACKRF_LIBRARY NAMES hackrf REQUIRED)
    add_library(tvforge_hackrf INTERFACE)
    target_include_directories(tvforge_hackrf INTERFACE ${HACKRF_INCLUDE_DIR})
    target_link_libraries(tvforge_hackrf INTERFACE ${HACKRF_LIBRARY})
    set(TVFORGE_HACKRF tvforge_hackrf)
endif()

# --- DSP: gr-dtv transmitter blocks + TVForge modulator drivers --------------
add_subdirectory(src/third_party/gr-dtv)
add_subdirectory(src/third_party/hacktv)

add_library(tvforge_dsp STATIC
    src/modulator/ModulatorConfig.cpp
    src/modulator/T2CellCounts.cpp
    src/modulator/Modulator.cpp
    src/modulator/DvbtModulator.cpp
    src/modulator/SlotPipe.cpp
    src/core/ThreadUtil.cpp
    src/modulator/DvbsModulator.cpp
    src/modulator/Dvbs2Modulator.cpp
    src/modulator/Dvbt2Modulator.cpp
    src/modulator/AnalogModulator.cpp
    src/modulator/TeletextPages.cpp
    src/dsp/HalfbandInterpolator.cpp
    src/dsp/RrcInterpolator.cpp
    src/dsp/VsbFilter.cpp
)
target_link_libraries(tvforge_dsp PUBLIC grdtv_tx hacktv_core Threads::Threads)
target_compile_definitions(tvforge_dsp PRIVATE TVFORGE_VERSION="${PROJECT_VERSION}")
target_compile_options(tvforge_dsp PRIVATE ${TVFORGE_OPT_FLAGS})
set_target_properties(tvforge_dsp PROPERTIES AUTOMOC OFF)

# --- Offline modulator (TS file -> IQ file) ----------------------------------
if(NOT ANDROID)
    add_executable(tvforge-tsmod tools/tsmod.cpp)
    target_link_libraries(tvforge-tsmod PRIVATE tvforge_dsp)
    set_target_properties(tvforge-tsmod PROPERTIES AUTOMOC OFF)
endif()

# --- Application -------------------------------------------------------------
set(TVFORGE_PLATFORM_SOURCES)
if(ANDROID)
    list(APPEND TVFORGE_PLATFORM_SOURCES
        src/platform/AndroidPlatform.cpp src/platform/AndroidPlatform.h)
endif()
if(TVFORGE_QT_CAPTURE)
    list(APPEND TVFORGE_PLATFORM_SOURCES src/media/QtCapture.cpp src/media/QtCapture.h)
endif()
if(WIN32)
    set(TVFORGE_ICO ${CMAKE_CURRENT_SOURCE_DIR}/assets/tvforge.ico)
    configure_file(packaging/windows/tvforge.rc.in ${CMAKE_CURRENT_BINARY_DIR}/tvforge.rc @ONLY)
    list(APPEND TVFORGE_PLATFORM_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/tvforge.rc)
endif()

qt_add_executable(tvforge
    src/main.cpp
    ${TVFORGE_PLATFORM_SOURCES}
    src/app/AppController.cpp src/app/AppController.h
    src/app/AppPaths.cpp src/app/AppPaths.h
    src/app/SettingsStore.cpp src/app/SettingsStore.h
    src/app/SpectrumItem.cpp src/app/SpectrumItem.h
    src/app/Devices.cpp src/app/Devices.h
    src/app/ChannelPlan.h
    src/app/PreviewItem.cpp src/app/PreviewItem.h src/media/PreviewPicture.h
    src/core/FileIo.cpp src/core/FileIo.h
    src/core/TsFifo.cpp src/core/TsFifo.h
    src/core/AvFifo.cpp src/core/AvFifo.h
    src/core/TxEngine.cpp src/core/TxEngine.h
    src/media/SiTables.cpp src/media/SiTables.h
    src/media/FrameProviders.cpp src/media/FrameProviders.h
    src/media/MediaPipeline.cpp src/media/MediaPipeline.h
    src/media/MediaConfig.h src/media/FfmpegUtil.h
    src/hackrf/HackRfSink.cpp src/hackrf/HackRfSink.h
)

set(TVFORGE_QML
    Main.qml DesktopLayout.qml MobileLayout.qml MobileHeader.qml PresetCombos.qml PresetMenu.qml StepButton.qml
    FusionStyleDeployment.qml Theme.qml HeaderBar.qml ErrorBanner.qml PanelColumn.qml Card.qml
    FormGrid.qml FormLabel.qml SettingCombo.qml SettingSwitch.qml SettingText.qml
    SettingNumber.qml SettingTabBar.qml FilePicker.qml
    SourcePanel.qml CameraSource.qml FileSource.qml TsSource.qml PatternSource.qml
    NetworkSource.qml PreviewCard.qml EncodingPanel.qml ServicePanel.qml
    ModulationPanel.qml DvbtParams.qml Dvbt2Params.qml DvbsParams.qml Dvbs2Params.qml
    SymbolRateField.qml AnalogParams.qml ModulationSummary.qml
    RfPanel.qml GainControls.qml StatusPanel.qml Meter.qml
)
set(TVFORGE_QML_FILES)
foreach(f ${TVFORGE_QML})
    set_source_files_properties(qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND TVFORGE_QML_FILES qml/${f})
endforeach()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(tvforge
    URI TVForge
    VERSION 1.0
    RESOURCE_PREFIX /
    QML_FILES ${TVFORGE_QML_FILES}
    RESOURCES assets/tvforge.svg assets/tvforge-256.png
)

# Phone / tablet control style (chosen at run time, see main.cpp)
qt_add_resources(tvforge "touchstyle" PREFIX "/" BASE style FILES
    style/TVForgeTouch/qmldir style/TVForgeTouch/Button.qml style/TVForgeTouch/CheckBox.qml
    style/TVForgeTouch/Chevron.qml style/TVForgeTouch/ComboBox.qml style/TVForgeTouch/Slider.qml
    style/TVForgeTouch/SpinBox.qml style/TVForgeTouch/TabBar.qml style/TVForgeTouch/TabButton.qml
    style/TVForgeTouch/TextField.qml style/TVForgeTouch/Tick.qml
)

target_compile_definitions(tvforge PRIVATE TVFORGE_VERSION="${PROJECT_VERSION}")
target_link_libraries(tvforge PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2
    tvforge_dsp tvforge_ffmpeg ${TVFORGE_HACKRF} Threads::Threads)
if(TVFORGE_QT_CAPTURE)
    target_link_libraries(tvforge PRIVATE Qt6::Multimedia)
    target_compile_definitions(tvforge PRIVATE TVFORGE_QT_CAPTURE=1)
endif()

if(WIN32)
    set_target_properties(tvforge PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if(ANDROID)
    set_target_properties(tvforge PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/packaging/android
        QT_ANDROID_PACKAGE_NAME org.tvforge.app
        QT_ANDROID_APP_NAME TVForge
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
        QT_ANDROID_VERSION_CODE 10500)
    # FFmpeg, libusb and FFTW shared libraries are packaged into the APK
    file(GLOB TVFORGE_ANDROID_EXTRA_LIBS ${TVFORGE_DEPS_DIR}/lib/*.so)
    set_property(TARGET tvforge PROPERTY QT_ANDROID_EXTRA_LIBS ${TVFORGE_ANDROID_EXTRA_LIBS})
    target_link_libraries(tvforge PRIVATE android log)
endif()

if(ANDROID)
    return() # the APK is made by the Qt "apk" target (packaging/android/build_android.sh)
endif()
if(WIN32)
    # build_windows.bat then deploys Qt and the vcpkg DLLs next to tvforge.exe
    install(TARGETS tvforge tvforge-tsmod RUNTIME DESTINATION .)
    install(FILES LICENSE README.md DESTINATION .)
    return()
endif()

include(GNUInstallDirs)
install(TARGETS tvforge tvforge-tsmod RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/tvforge.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/org.tvforge.TVForge.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES assets/tvforge.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 48 64 128 256)
    install(FILES assets/tvforge-${size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
        RENAME tvforge.png)
endforeach()
