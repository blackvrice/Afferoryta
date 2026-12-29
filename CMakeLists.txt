cmake_minimum_required(VERSION 3.28)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" _afferoryta_version LIMIT_COUNT 1)
project(Afferoryta VERSION ${_afferoryta_version} DESCRIPTION "Cross-platform C++23 input SDK" LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)
endif()

# Afferoryta — 독립 C++23 크로스 플랫폼 입력 SDK (Axiontela 기반). docs/ARCHITECTURE.md
# 모듈 그래프: cmake/AfferorytaModuleGraph.cmake (단일 진실원)

set(AFFERORYTA_IS_TOP_LEVEL ${PROJECT_IS_TOP_LEVEL})

option(AFFERORYTA_BUILD_TESTS "Build Afferoryta tests" ${AFFERORYTA_IS_TOP_LEVEL})
option(AFFERORYTA_BUILD_EXAMPLES "Build Afferoryta examples" ${AFFERORYTA_IS_TOP_LEVEL})
option(AFFERORYTA_BUILD_BENCHMARKS "Build Afferoryta benchmarks" OFF)
option(AFFERORYTA_BUILD_C_SHARED "Build the C ABI shared library (afferoryta_c, target Afferoryta::C)" ON)
option(AFFERORYTA_INSTALL "Generate Afferoryta install rules" ON)
option(AFFERORYTA_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(AFFERORYTA_ENABLE_SANITIZERS "Build with ASan + UBSan (GCC/Clang) or ASan (MSVC)" OFF)
option(AFFERORYTA_ENABLE_TSAN "Build with ThreadSanitizer (GCC/Clang only)" OFF)
# 선택 통합 (integrations/). AUTO = 의존 SDK 를 찾으면 빌드
set(AFFERORYTA_INTEGRATION_SERIVEXA "AUTO" CACHE STRING "Serivexa JSON profile adapter (ON | OFF | AUTO)")
set(AFFERORYTA_INTEGRATION_SDL "AUTO" CACHE STRING "SDL3 event adapter (ON | OFF | AUTO)")
option(AFFERORYTA_INTEGRATION_GLFW "GLFW callback adapter (no GLFW dependency — takes GLFW callback arguments)" ON)

if(BUILD_SHARED_LIBS)
    set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()
if(BUILD_SHARED_LIBS OR AFFERORYTA_BUILD_C_SHARED)
    # C ABI 공유 라이브러리 (afferoryta_c) 가 정적 모듈을 그대로 링크한다 — ELF 에서는 정적 모듈도 PIC 여야 한다
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    # 실행 파일과 DLL (afferoryta_c, 공유 빌드의 모듈) 을 한 폴더에 — 테스트 · 예제가 바로 실행된다
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(cmake/AfferorytaModuleGraph.cmake)
include(cmake/AfferorytaCompilerSettings.cmake)
include(cmake/AfferorytaModules.cmake)

# --- Axiontela ---------------------------------------------------------------
# PACKAGE (기본): axiontela.lock.json 의 정확한 버전 · SHA-256 으로 바이너리 패키지를 받는다.
# SYSTEM: 설치된 패키지 (CMAKE_PREFIX_PATH). SOURCE: 로컬 체크아웃 add_subdirectory (SDK 개발 전용).
set(AFFERORYTA_AXIONTELA_MODE "PACKAGE" CACHE STRING "How to obtain Axiontela (PACKAGE | SYSTEM | SOURCE)")
set_property(CACHE AFFERORYTA_AXIONTELA_MODE PROPERTY STRINGS PACKAGE SYSTEM SOURCE)
set(AFFERORYTA_AXIONTELA_SOURCE_DIR "${PROJECT_SOURCE_DIR}/../Axiontela" CACHE PATH "Axiontela checkout (SOURCE mode)")
include(cmake/AxiontelaDependency.cmake)
axiontela_dependency(
    MODE ${AFFERORYTA_AXIONTELA_MODE}
    LOCKFILE "${PROJECT_SOURCE_DIR}/axiontela.lock.json"
    SOURCE_DIR "${AFFERORYTA_AXIONTELA_SOURCE_DIR}"
    COMPONENTS ${AFFERORYTA_AXIONTELA_COMPONENTS})
file(READ "${PROJECT_SOURCE_DIR}/axiontela.lock.json" _afferoryta_lock)
string(JSON AFFERORYTA_AXIONTELA_VERSION GET "${_afferoryta_lock}" sdks Axiontela version)
if(AFFERORYTA_AXIONTELA_MODE STREQUAL "SOURCE")
    file(STRINGS "${AFFERORYTA_AXIONTELA_SOURCE_DIR}/CMakeLists.txt" _ax_project REGEX "^project\\(Axiontela VERSION")
    string(REGEX MATCH "VERSION ([0-9.]+)" _ax_match "${_ax_project}")
    set(Axiontela_VERSION "${CMAKE_MATCH_1}")
else()
    set(PACKAGE_FIND_VERSION "${AFFERORYTA_AXIONTELA_VERSION}")
    include("${Axiontela_DIR}/AxiontelaConfigVersion.cmake")
    set(Axiontela_VERSION "${PACKAGE_VERSION}")
endif()
option(AFFERORYTA_AXIONTELA_ALLOW_VERSION_OVERRIDE "Allow Axiontela version different from lockfile in SOURCE/SYSTEM mode (compatibility testing)" OFF)
string(REGEX MATCH "^[0-9]+\\.[0-9]+" _ax_found_mm "${Axiontela_VERSION}")
string(REGEX MATCH "^[0-9]+\\.[0-9]+" _ax_lock_mm "${AFFERORYTA_AXIONTELA_VERSION}")
if(NOT _ax_found_mm STREQUAL _ax_lock_mm)
    if(AFFERORYTA_AXIONTELA_ALLOW_VERSION_OVERRIDE AND NOT AFFERORYTA_AXIONTELA_MODE STREQUAL "PACKAGE")
        message(WARNING "Afferoryta: Axiontela ${Axiontela_VERSION} used with override (lock file pins ${AFFERORYTA_AXIONTELA_VERSION})")
        set(AFFERORYTA_AXIONTELA_VERSION "${Axiontela_VERSION}")
    else()
        message(FATAL_ERROR "Afferoryta: Axiontela ${Axiontela_VERSION} found, lock file requires ${_ax_lock_mm}.x ABI")
    endif()
endif()

# --- 버전 헤더 (설치된다) -------------------------------------------------
set(AFFERORYTA_GENERATED_INCLUDE_DIR "${PROJECT_BINARY_DIR}/generated/include")
if(NOT DEFINED AFFERORYTA_GIT_COMMIT)
    find_package(Git QUIET)
    set(AFFERORYTA_GIT_COMMIT "unknown")
    if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE AFFERORYTA_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT AFFERORYTA_GIT_COMMIT)
            set(AFFERORYTA_GIT_COMMIT "unknown")
        endif()
    endif()
endif()
configure_file(cmake/Version.hpp.in "${AFFERORYTA_GENERATED_INCLUDE_DIR}/afferoryta/core/Version.hpp" @ONLY)

# --- 모듈 ------------------------------------------------------------------
afferoryta_resolve_enabled_modules()
foreach(module IN LISTS AFFERORYTA_MODULES)
    if(module IN_LIST AFFERORYTA_ENABLED_MODULES)
        afferoryta_add_module(${module})
    endif()
endforeach()
target_include_directories(AfferorytaCore PUBLIC "$<BUILD_INTERFACE:${AFFERORYTA_GENERATED_INCLUDE_DIR}>")
if(TARGET AfferorytaPlatform)
    include(cmake/AfferorytaPlatformLibs.cmake)
endif()

# Afferoryta::Afferoryta — 켜진 모든 모듈 (+ 묶음 헤더 <afferoryta/afferoryta.hpp>)
add_library(AfferorytaAll INTERFACE)
add_library(Afferoryta::Afferoryta ALIAS AfferorytaAll)
set_target_properties(AfferorytaAll PROPERTIES EXPORT_NAME Afferoryta)
foreach(module IN LISTS AFFERORYTA_ENABLED_MODULES)
    target_link_libraries(AfferorytaAll INTERFACE Afferoryta${module})
endforeach()

# Afferoryta::C — C ABI 공유 라이브러리 (Nova · C# · Rust · Python · Lua FFI 용). 내부는 C++ 모듈을 정적으로 포함한다.
if(AFFERORYTA_BUILD_C_SHARED AND TARGET AfferorytaFFI)
    include(cmake/AfferorytaCShared.cmake)
endif()

message(STATUS "Afferoryta ${PROJECT_VERSION}: modules = ${AFFERORYTA_ENABLED_MODULES}, Axiontela ${Axiontela_VERSION} (${AFFERORYTA_AXIONTELA_MODE})")

# --- 통합 · 테스트 · 예제 · 벤치마크 ---------------------------------------
add_subdirectory(integrations)
if(AFFERORYTA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(AFFERORYTA_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(AFFERORYTA_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

# --- 설치 · 패키지 --------------------------------------------------------
if(AFFERORYTA_INSTALL)
    include(cmake/AfferorytaInstall.cmake)
endif()
