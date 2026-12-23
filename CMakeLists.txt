cmake_minimum_required(VERSION 3.16)
project(Katsuji VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets PrintSupport Xml)
find_package(ZLIB REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HUNSPELL REQUIRED IMPORTED_TARGET hunspell)

add_executable(katsuji
    src/main.cpp
    src/theme.h
    src/theme.cpp
    src/page_layout.h
    src/page_layout.cpp
    src/font_picker.h
    src/font_picker.cpp
    src/style_manager.h
    src/style_manager.cpp
    src/outline_panel.h
    src/outline_panel.cpp
    src/table_ops.h
    src/table_ops.cpp
    src/find_replace.h
    src/find_replace.cpp
    src/autosave.h
    src/autosave.cpp
    src/spell_checker.h
    src/spell_checker.cpp
    src/ruler_widget.h
    src/ruler_widget.cpp
    src/document_view.h
    src/document_view.cpp
    src/zip_min.h
    src/zip_min.cpp
    src/doc_io.h
    src/doc_io.cpp
    src/main_window.h
    src/main_window.cpp
    src/self_test.h
    src/self_test.cpp
    resources.qrc
)

target_link_libraries(katsuji PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::PrintSupport
    Qt6::Xml
    ZLIB::ZLIB
    PkgConfig::HUNSPELL
)

target_compile_options(katsuji PRIVATE
    -Wall -Wextra -Wpedantic
)

install(TARGETS katsuji RUNTIME DESTINATION bin)
