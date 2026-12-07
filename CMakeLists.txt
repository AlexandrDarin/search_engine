cmake_minimum_required(VERSION 3.20)
project(search_engine VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
)
FetchContent_MakeAvailable(nlohmann_json)

find_package(Threads REQUIRED)

configure_file(cmake/ProjectConfig.h.in generated/ProjectConfig.h @ONLY)
add_library(SearchEngineCore
    src/ConverterJSON.cpp
    src/InvertedIndex.cpp
    src/SearchServer.cpp
)
target_include_directories(SearchEngineCore PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(SearchEngineCore PRIVATE nlohmann_json::nlohmann_json Threads::Threads)

add_executable(search_engine src/main.cpp)
target_link_libraries(search_engine PRIVATE SearchEngineCore)

include(CTest)
if(BUILD_TESTING)
    enable_testing()
    if(MINGW)
        set(gtest_disable_pthreads ON CACHE BOOL "Use native Windows threads in Google Test")
    endif()
    set(gtest_force_shared_crt ON CACHE BOOL "Use the shared C runtime in Google Test" FORCE)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/609281088cfefc76f9d0ce82e1ff6c30cc3591e5.zip
        URL_HASH SHA256=5cf189eb6847b4f8fc603a3ffff3b0771c08eec7dd4bd961bfd45477dd13eb73
    )
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
        block()
            # The revision required by the assignment predates CMake 3.5.
            set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
            FetchContent_MakeAvailable(googletest)
        endblock()
    else()
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(SearchEngineTests
        tests/ConverterJSONTests.cpp
        tests/InvertedIndexTests.cpp
        tests/SearchServerTests.cpp
    )
    target_link_libraries(SearchEngineTests PRIVATE SearchEngineCore nlohmann_json::nlohmann_json gtest_main)

    include(GoogleTest)
    gtest_discover_tests(SearchEngineTests)
endif()
