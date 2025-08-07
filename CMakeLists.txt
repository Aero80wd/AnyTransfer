cmake_minimum_required(VERSION 3.20)
project(AnyTransfer)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
if(WIN32)
    set(CMAKE_PREFIX_PATH "C:/Qt/6.9.1/msvc2022_64/lib/cmake")
endif()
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
        FileDownloader.h
        UploadWidget.cpp
        UploadWidget.h
        UploadWidget.ui
        resources.qrc
        resource.rc
)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set_target_properties(${PROJECT_NAME} PROPERTIES
            WIN32_EXECUTABLE ON
    )
endif()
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