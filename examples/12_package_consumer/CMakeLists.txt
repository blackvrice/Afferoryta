# 12. Binary Package Consumer — 설치된 (또는 압축을 푼) Afferoryta 바이너리 패키지만으로 빌드되는 외부 프로젝트.
# Afferoryta 소스 트리를 참조하지 않는다 (Sandbox 가 Afferoryta 를 쓰는 방식과 같다).
#
#   FIND_PACKAGE 모드: cmake -S examples/12_package_consumer -B <build> "-DCMAKE_PREFIX_PATH=<Afferoryta 패키지>;<Axiontela 패키지>"
#   LOCKFILE 모드:     cmake -S examples/12_package_consumer -B <build> -DAFFERORYTA_CONSUMER_MODE=LOCKFILE
#                          -DAFFERORYTA_DEPENDENCY_SCRIPT=<.../AfferorytaDependency.cmake> -DAFFERORYTA_CONSUMER_LOCKFILE=<lock.json>
# tools/test_consumer.cmake 가 두 모드를 모두 돌린다.
cmake_minimum_required(VERSION 3.28)
project(AfferorytaConsumer LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(AFFERORYTA_CONSUMER_MODE "FIND_PACKAGE" CACHE STRING "FIND_PACKAGE | LOCKFILE")
if(AFFERORYTA_CONSUMER_MODE STREQUAL "LOCKFILE")
    include("${AFFERORYTA_DEPENDENCY_SCRIPT}")
    afferoryta_dependency(MODE PACKAGE LOCKFILE "${AFFERORYTA_CONSUMER_LOCKFILE}" COMPONENTS Input Action Context)
else()
    find_package(Afferoryta 0.1 CONFIG REQUIRED COMPONENTS Input Action Context)
endif()

# 우산 타깃 (켜진 모든 모듈)
add_executable(consumer_cpp consumer.cpp)
target_link_libraries(consumer_cpp PRIVATE Afferoryta::Afferoryta)
if(MSVC)
    target_compile_options(consumer_cpp PRIVATE /utf-8)
endif()

enable_testing()
add_test(NAME consumer_cpp COMMAND consumer_cpp)

# C ABI (공유 라이브러리) — 패키지에 있을 때
if(TARGET Afferoryta::C)
    add_executable(consumer_c consumer_c.c)
    target_link_libraries(consumer_c PRIVATE Afferoryta::C)
    if(MSVC)
        target_compile_options(consumer_c PRIVATE /utf-8)
    endif()
    if(WIN32)
        add_custom_command(TARGET consumer_c POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Afferoryta::C>" "$<TARGET_FILE_DIR:consumer_c>")
    endif()
    add_test(NAME consumer_c COMMAND consumer_c)
endif()
