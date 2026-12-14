cmake_minimum_required(VERSION 3.16)

project(sunway
    VERSION 1.0
    LANGUAGES CXX
)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_executable(version1_server
    src/main.cpp
    src/servertemp.cpp
    src/sepoll.cpp
    src/threadpool.cpp
    src/util.cpp
    src/scgiconnection.cpp
    src/scgiparser.cpp
    src/business.cpp
    src/asynclogger.cpp
)

target_compile_features(version1_server
    PRIVATE
        cxx_std_11
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(version1_server
        PRIVATE
            -Wall
            -Wextra
            -Wpedantic
    )

endif()

target_link_libraries(version1_server
    PRIVATE
        Threads::Threads
)