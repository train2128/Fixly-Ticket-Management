cmake_minimum_required(VERSION 3.16)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql PrintSupport)

file(GLOB_RECURSE FIXLY_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)

add_executable(fixly-offline main.cpp ${FIXLY_SOURCES} resources/app.qrc)

if(WIN32)
    set(FIXLY_ICON_PATH "${CMAKE_SOURCE_DIR}/resources/icons/icon_colored.ico")
    configure_file(${CMAKE_SOURCE_DIR}/resources/app_icon.rc.in
                   ${CMAKE_BINARY_DIR}/resources/app_icon_fixly_offline.rc @ONLY)
    target_sources(fixly-offline PRIVATE ${CMAKE_BINARY_DIR}/resources/app_icon_fixly_offline.rc)
    set_target_properties(fixly-offline PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_compile_definitions(fixly-offline PRIVATE FIXLY_VERSION="${PROJECT_VERSION}")
target_include_directories(fixly-offline PRIVATE
    src src/engine src/kit src/core src/widgets src/pages src/dialogs src/shell src/print)
target_link_libraries(fixly-offline PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::PrintSupport)
if(WIN32)
    target_link_libraries(fixly-offline PRIVATE winmm)   # PlaySound for the notification chime
endif()
