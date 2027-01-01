cmake_minimum_required(VERSION 3.28)
project(general-purpose-mod-loader VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

# libarchive reads the zip and rar files. Only its static library is built, without
# the command line tools and optional dependencies.
set(ENABLE_TEST OFF)
set(ENABLE_INSTALL OFF)
set(ENABLE_WERROR OFF)
foreach(feature
    TAR CPIO CAT UNZIP
    OPENSSL LIBB2 LZ4 LZMA ZSTD LIBXML2 EXPAT PCREPOSIX PCRE2POSIX
)
    set(ENABLE_${feature} OFF)
endforeach()

include(FetchContent)
FetchContent_Declare(libarchive
    URL https://github.com/libarchive/libarchive/releases/download/v3.8.12/libarchive-3.8.12.tar.xz
    URL_HASH SHA256=eee4c0cd98fd69ca77fa1d8aaca8fc5ecbb93551f3f577ab4fa81cee86faa950
    EXCLUDE_FROM_ALL
    SYSTEM
)
FetchContent_MakeAvailable(libarchive)

qt_add_executable(mod-loader
    src/main.cpp
    src/ArchiveReader.cpp
    src/ArchiveReader.h
    src/Configuration.cpp
    src/Configuration.h
    src/ConfigurationStore.cpp
    src/ConfigurationStore.h
    src/CreateConfigurationDialog.cpp
    src/CreateConfigurationDialog.h
    src/CreateLaunchOptionDialog.cpp
    src/CreateLaunchOptionDialog.h
    src/InstallModDialog.cpp
    src/InstallModDialog.h
    src/LaunchStore.cpp
    src/LaunchStore.h
    src/MainWindow.cpp
    src/MainWindow.h
    src/ModStore.cpp
    src/ModStore.h
    src/ModTable.cpp
    src/ModTable.h
    src/ModWindow.cpp
    src/ModWindow.h
    src/WindowController.cpp
    src/WindowController.h
)

target_link_libraries(mod-loader PRIVATE Qt6::Widgets archive_static)
target_compile_options(mod-loader PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
)
set_target_properties(mod-loader PROPERTIES WIN32_EXECUTABLE ON)
