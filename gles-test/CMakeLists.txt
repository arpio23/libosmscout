cmake_minimum_required(VERSION 3.16)
project(OsmScoutGlesQtQuick)

#set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick OpenGL Concurrent)
find_package(OpenGL REQUIRED)

qt_add_resources(QML_RESOURCES qml.qrc)

add_executable(OsmScoutGlesQtQuick
    main.cpp
    MapQuickView.cpp
    MapQuickView.h
    MapRenderer.cpp
    MapRenderer.h
    MapDataLoader.cpp
    MapDataLoader.h
    ${QML_RESOURCES}
)

target_link_libraries(OsmScoutGlesQtQuick
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::OpenGL
    OpenGL::GL
    Qt6::Concurrent
    OSMScout::OSMScout
    OSMScout::Map
)