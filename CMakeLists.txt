cmake_minimum_required(VERSION 3.28)
project(general-purpose-mod-loader VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(LibLZMA REQUIRED)
qt_standard_project_setup()

# libarchive reads zip, rar, and 7z files. Only its static library is built, without
# the command line tools and optional dependencies (LZMA is kept for 7z).
set(ENABLE_TEST OFF)
set(ENABLE_INSTALL OFF)
set(ENABLE_WERROR OFF)
set(ENABLE_LZMA ON)
foreach(feature
    TAR CPIO CAT UNZIP
    OPENSSL LIBB2 LZ4 ZSTD LIBXML2 EXPAT PCREPOSIX PCRE2POSIX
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
    src/ConfigurationDialog.cpp
    src/ConfigurationDialog.h
    src/ConfigurationStore.cpp
    src/ConfigurationStore.h
    src/CreateLaunchOptionDialog.cpp
    src/CreateLaunchOptionDialog.h
    src/CreatePathDialog.cpp
    src/CreatePathDialog.h
    src/Fomod.cpp
    src/Fomod.h
    src/FomodInstallDialog.cpp
    src/FomodInstallDialog.h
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
    src/PathStore.cpp
    src/PathStore.h
    src/WindowController.cpp
    src/WindowController.h
)

target_link_libraries(mod-loader PRIVATE Qt6::Widgets archive_static)
target_compile_options(mod-loader PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
)
set_target_properties(mod-loader PROPERTIES WIN32_EXECUTABLE ON)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 COMPONENTS Test QUIET)
    if(Qt6Test_FOUND)
        qt_add_executable(fomod-tests
            tests/FomodTests.cpp
            src/ArchiveReader.cpp
            src/ArchiveReader.h
            src/Configuration.cpp
            src/Configuration.h
            src/Fomod.cpp
            src/Fomod.h
            src/FomodInstallDialog.cpp
            src/FomodInstallDialog.h
            src/ModStore.cpp
            src/ModStore.h
        )
        target_include_directories(fomod-tests PRIVATE src)
        target_link_libraries(fomod-tests PRIVATE Qt6::Widgets Qt6::Test archive_static)
        target_compile_options(fomod-tests PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/W4>
            $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
        )
        target_compile_definitions(fomod-tests PRIVATE
            TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        )
        add_test(NAME fomod-tests COMMAND fomod-tests)

        qt_add_executable(path-tests
            tests/PathTests.cpp
            src/ArchiveReader.cpp
            src/ArchiveReader.h
            src/Configuration.cpp
            src/Configuration.h
            src/CreateLaunchOptionDialog.cpp
            src/CreateLaunchOptionDialog.h
            src/CreatePathDialog.cpp
            src/CreatePathDialog.h
            src/Fomod.cpp
            src/Fomod.h
            src/FomodInstallDialog.cpp
            src/FomodInstallDialog.h
            src/InstallModDialog.cpp
            src/InstallModDialog.h
            src/LaunchStore.cpp
            src/LaunchStore.h
            src/ModStore.cpp
            src/ModStore.h
            src/ModTable.cpp
            src/ModTable.h
            src/ModWindow.cpp
            src/ModWindow.h
            src/PathStore.cpp
            src/PathStore.h
        )
        target_include_directories(path-tests PRIVATE src)
        target_link_libraries(path-tests PRIVATE Qt6::Widgets Qt6::Test archive_static)
        target_compile_options(path-tests PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/W4>
            $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
        )
        add_test(NAME path-tests COMMAND path-tests)

        qt_add_executable(launch-tests
            tests/LaunchTests.cpp
            src/ArchiveReader.cpp
            src/ArchiveReader.h
            src/Configuration.cpp
            src/Configuration.h
            src/CreateLaunchOptionDialog.cpp
            src/CreateLaunchOptionDialog.h
            src/CreatePathDialog.cpp
            src/CreatePathDialog.h
            src/Fomod.cpp
            src/Fomod.h
            src/FomodInstallDialog.cpp
            src/FomodInstallDialog.h
            src/InstallModDialog.cpp
            src/InstallModDialog.h
            src/LaunchStore.cpp
            src/LaunchStore.h
            src/ModStore.cpp
            src/ModStore.h
            src/ModTable.cpp
            src/ModTable.h
            src/ModWindow.cpp
            src/ModWindow.h
            src/PathStore.cpp
            src/PathStore.h
        )
        target_include_directories(launch-tests PRIVATE src)
        target_link_libraries(launch-tests PRIVATE Qt6::Widgets Qt6::Test archive_static)
        target_compile_options(launch-tests PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/W4>
            $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
        )
        add_test(NAME launch-tests COMMAND launch-tests)
    endif()
endif()
