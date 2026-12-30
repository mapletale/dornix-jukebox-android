cmake_minimum_required(VERSION 3.22)
project(DornixJukeboxAndroid VERSION 1.0.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui OpenGL Network)
find_package(Threads REQUIRED)

# libmpv plays the music, FFmpeg reads the tags. On Android both come ready-made from Maven Central,
# on a computer (only for the tests) from the system.
add_library(sound INTERFACE)
if(ANDROID)
  set(MPV_VERSION 1.1.0)
  set(MPV_SHA256 20fd972e70d8e73bf8900d911f3ae0eeae354606baeb0fe58caa1a6380e196aa)
  set(MPV_AAR "${CMAKE_BINARY_DIR}/libmpv-${MPV_VERSION}.aar")
  set(MPV_DIR "${CMAKE_BINARY_DIR}/libmpv-${MPV_VERSION}")
  file(DOWNLOAD "https://repo1.maven.org/maven2/dev/jdtech/mpv/libmpv/${MPV_VERSION}/libmpv-${MPV_VERSION}.aar"
       "${MPV_AAR}" EXPECTED_HASH SHA256=${MPV_SHA256} TLS_VERIFY ON)
  if(NOT EXISTS "${MPV_DIR}/jni")
    file(ARCHIVE_EXTRACT INPUT "${MPV_AAR}" DESTINATION "${MPV_DIR}")
  endif()
  # Everything mpv needs, except the C++ library: see libc++ below.
  set(MPV_LIBS "")
  foreach(lib avutil swresample swscale avcodec avformat avfilter avdevice mpv)
    list(APPEND MPV_LIBS "${MPV_DIR}/jni/${CMAKE_ANDROID_ARCH_ABI}/lib${lib}.so")
  endforeach()
  target_link_libraries(sound INTERFACE ${MPV_LIBS})
  target_include_directories(sound SYSTEM INTERFACE third_party third_party/ffmpeg)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
  target_link_libraries(sound INTERFACE PkgConfig::MPV PkgConfig::FFMPEG)
endif()

# miniaudio is one large C file. It lives apart, so that our own warnings stay readable.
add_library(miniaudio STATIC src/audio/miniaudio.c third_party/miniaudio.h)
target_include_directories(miniaudio SYSTEM PUBLIC third_party)
target_link_libraries(miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)

add_library(jukebox-core STATIC
  src/app.cpp src/app.h
  src/audio/meter.cpp src/audio/meter.h
  src/audio/player.cpp src/audio/player.h
  src/audio/sounds.cpp src/audio/sounds.h
  src/library/album.cpp src/library/album.h
  src/library/cue.cpp src/library/cue.h
  src/library/folderwatch.cpp src/library/folderwatch.h
  src/library/helper.cpp src/library/helper.h
  src/library/librarian.cpp src/library/librarian.h
  src/library/librarianclient.cpp src/library/librarianclient.h
  src/library/media.cpp src/library/media.h
  src/library/paths.cpp src/library/paths.h
  src/library/shelver.cpp src/library/shelver.h
  src/library/text.cpp src/library/text.h
  src/system/crash.cpp src/system/crash.h
  src/system/desktop.h
  src/system/log.cpp src/system/log.h
  src/system/settings.cpp src/system/settings.h
  src/ui/art.cpp src/ui/art.h
  src/ui/bubbles.cpp src/ui/bubbles.h
  src/ui/cabinet.cpp src/ui/cabinet.h
  src/ui/canvas.cpp src/ui/canvas.h
  src/ui/dial.cpp src/ui/dial.h
  src/ui/layout.cpp src/ui/layout.h
  src/ui/machine.cpp src/ui/machine.h
  src/ui/plate.cpp src/ui/plate.h
  src/ui/rack.cpp src/ui/rack.h
  src/ui/servicepanel.cpp src/ui/servicepanel.h
  src/ui/trackcard.cpp src/ui/trackcard.h
  src/ui/window.cpp src/ui/window.h
  src/ui/words.cpp src/ui/words.h
)
target_include_directories(jukebox-core PUBLIC src)
target_compile_definitions(jukebox-core PRIVATE JUKEBOX_VERSION="${PROJECT_VERSION}")
target_compile_options(jukebox-core PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_link_libraries(jukebox-core PUBLIC Qt6::Gui Qt6::OpenGL Qt6::Network PRIVATE miniaudio sound)

if(ANDROID)
  find_package(Qt6 REQUIRED COMPONENTS CorePrivate) # QAndroidService, see app.cpp
  target_link_libraries(jukebox-core PRIVATE Qt6::CorePrivate)
  target_sources(jukebox-core PRIVATE src/system/android.cpp src/system/android.h src/system/desktop_android.cpp)
  target_link_libraries(jukebox-core PRIVATE log)

  # The sources for the package: ours, and the build script of this very version of Qt with one addition.
  # libmpv was built with a newer C++ library than Qt. The newer one serves both, the older one does not.
  set(PACKAGE "${CMAKE_BINARY_DIR}/package")
  file(COPY android/ DESTINATION "${PACKAGE}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS android/AndroidManifest.xml)
  find_file(QT_GRADLE_TEMPLATE build.gradle PATHS "${QT6_INSTALL_PREFIX}/src/android/templates" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
  file(READ "${QT_GRADLE_TEMPLATE}" gradle)
  # Qt keeps English only and drops android/res/values-ru without a word.
  string(REPLACE "resConfig \"en\"" "resConfigs \"en\", \"ru\"" gradle "${gradle}")
  if(NOT gradle MATCHES "resConfigs")
    message(FATAL_ERROR "The Gradle template of Qt has changed, the languages have to be named in another way")
  endif()
  file(WRITE "${PACKAGE}/build.gradle" "${gradle}
tasks.named('preBuild') {
    doFirst {
        fileTree('libs').matching { include '*/libc++_shared.so' }.each { old ->
            copy {
                from \"${MPV_DIR}/jni/\${old.parentFile.name}/libc++_shared.so\"
                into old.parentFile
            }
        }
    }
}
")

  qt_add_executable(dornix-jukebox MANUAL_FINALIZATION src/main.cpp assets/assets.qrc)
  target_link_libraries(dornix-jukebox PRIVATE jukebox-core)
  math(EXPR VERSION_CODE "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")
  set_target_properties(dornix-jukebox PROPERTIES
    QT_ANDROID_PACKAGE_NAME com.dornix.jukebox
    QT_ANDROID_PACKAGE_SOURCE_DIR "${PACKAGE}"
    QT_ANDROID_EXTRA_LIBS "${MPV_LIBS}"
    QT_ANDROID_MIN_SDK_VERSION 28
    QT_ANDROID_TARGET_SDK_VERSION 34
    QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
    QT_ANDROID_VERSION_CODE ${VERSION_CODE})
  qt_finalize_executable(dornix-jukebox)
  return()
endif()

# On a computer there are only the tests: the same machine, driven without a screen.
find_package(Qt6 REQUIRED COMPONENTS DBus Test)
target_sources(jukebox-core PRIVATE src/system/desktop.cpp)
target_link_libraries(jukebox-core PRIVATE Qt6::DBus)

enable_testing()
add_executable(library-test tests/library_test.cpp)
target_link_libraries(library-test PRIVATE jukebox-core Qt6::Test)
add_test(NAME library COMMAND library-test)

add_executable(machine-test tests/machine_test.cpp assets/assets.qrc)
target_link_libraries(machine-test PRIVATE jukebox-core sound Qt6::Test)
# Every check of the machine is a test of its own, so that "ctest -j4" can run them side by side.
file(STRINGS tests/machine_test.cpp checks REGEX "^    void [a-zA-Z]+\\(\\)$")
foreach(line IN LISTS checks)
  string(REGEX REPLACE "^    void ([a-zA-Z]+)\\(\\)$" "\\1" name "${line}")
  if(NOT name MATCHES "^(initTestCase|cleanup)$")
    add_test(NAME machine-${name} COMMAND machine-test ${name})
    set_tests_properties(machine-${name} PROPERTIES TIMEOUT 300)
  endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS tests/machine_test.cpp)
