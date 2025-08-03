cmake_minimum_required(VERSION 3.31)
project(AnyTransfer)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)


find_package(Qt6 COMPONENTS
        Core
        Gui
        Widgets
        Network
        HttpServer
        REQUIRED)

add_executable(AnyTransfer main.cpp
        MainWindow.cpp
        MainWindow.h
        MainWindow.ui
        FileDownloader.cpp
        FileDownloader.h)
target_link_libraries(AnyTransfer
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::HttpServer
)

include_directories(AnyTransfer
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake-build-debug/AnyTransfer_autogen/include
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake-build-release/AnyTransfer_autogen/include
)