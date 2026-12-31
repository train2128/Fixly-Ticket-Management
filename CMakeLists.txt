cmake_minimum_required(VERSION 3.16)
project(FixlyTicketManagement VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

# Fixly - Ticket Management: the desktop app with the fixly-server engine built in.
add_subdirectory(app)

# A scripted run of a whole repair through the engine: ctest, or run build/bin/fixly-smoke.
option(FIXLY_BUILD_TESTS "Build the smoke test" ON)
if(FIXLY_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Core Sql)
    file(GLOB FIXLY_ENGINE_SOURCES ${CMAKE_SOURCE_DIR}/app/src/engine/*.cpp)
    add_executable(fixly-smoke tests/smoke_test.cpp ${FIXLY_ENGINE_SOURCES}
                   ${CMAKE_SOURCE_DIR}/app/src/core/Api.cpp ${CMAKE_SOURCE_DIR}/app/src/core/Api.h)
    target_compile_definitions(fixly-smoke PRIVATE FIXLY_VERSION="${PROJECT_VERSION}")
    target_include_directories(fixly-smoke PRIVATE app/src/engine app/src/core)
    target_link_libraries(fixly-smoke PRIVATE Qt6::Core Qt6::Sql)
    add_test(NAME smoke COMMAND fixly-smoke)
    set_tests_properties(smoke PROPERTIES ENVIRONMENT "FIXLY_DATA_DIR=${CMAKE_BINARY_DIR}/test-data")
endif()
