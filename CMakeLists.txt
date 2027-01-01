cmake_minimum_required(VERSION 3.21)
project(general-purpose-mod-loader VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

qt_add_executable(mod-loader
    src/main.cpp
    src/Configuration.cpp
    src/Configuration.h
    src/ConfigurationStore.cpp
    src/ConfigurationStore.h
    src/CreateConfigurationDialog.cpp
    src/CreateConfigurationDialog.h
    src/MainWindow.cpp
    src/MainWindow.h
    src/ModWindow.cpp
    src/ModWindow.h
    src/WindowController.cpp
    src/WindowController.h
)

target_link_libraries(mod-loader PRIVATE Qt6::Widgets)
target_compile_options(mod-loader PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
)
set_target_properties(mod-loader PROPERTIES WIN32_EXECUTABLE ON)
