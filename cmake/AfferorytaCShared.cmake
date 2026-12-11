# Afferoryta::C — C ABI 공유 라이브러리 (파일 이름 afferoryta_c[d].dll/.so/.dylib).
# src/ffi/*.cpp 를 다시 컴파일해 AFFERORYTA_C_API 심볼만 내보낸다 (C++ 심볼은 숨긴다 — Linux/macOS visibility=hidden,
# Windows 는 dllexport 한 것만). 다른 모듈은 정적으로 (BUILD_SHARED_LIBS=OFF 일 때) 안에 들어간다.
file(GLOB _afferoryta_c_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/ffi/*.cpp")
add_library(AfferorytaC SHARED ${_afferoryta_c_sources} "${PROJECT_SOURCE_DIR}/include/afferoryta/ffi/afferoryta.h")
add_library(Afferoryta::C ALIAS AfferorytaC)
set_target_properties(AfferorytaC PROPERTIES
    EXPORT_NAME C
    OUTPUT_NAME afferoryta_c
    FOLDER "Afferoryta"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    WINDOWS_EXPORT_ALL_SYMBOLS OFF
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
target_compile_definitions(AfferorytaC PRIVATE AFFERORYTA_C_BUILDING INTERFACE AFFERORYTA_C_SHARED)
target_include_directories(AfferorytaC PRIVATE "${PROJECT_SOURCE_DIR}/src"
    PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>" "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
target_compile_options(AfferorytaC PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
set(_afferoryta_c_deps "")
foreach(_dep IN LISTS AFFERORYTA_MODULE_DEPS_FFI)
    list(APPEND _afferoryta_c_deps Afferoryta${_dep})
endforeach()
target_link_libraries(AfferorytaC PRIVATE ${_afferoryta_c_deps} afferoryta_warnings afferoryta_sanitizers)
if(MSVC)
    target_compile_options(AfferorytaC PRIVATE "$<$<CONFIG:Release>:/Zi>")
    target_link_options(AfferorytaC PRIVATE "$<$<CONFIG:Release>:/DEBUG>" "$<$<CONFIG:Release>:/OPT:REF>" "$<$<CONFIG:Release>:/OPT:ICF>")
endif()
set_property(GLOBAL APPEND PROPERTY AFFERORYTA_BUILT_TARGETS AfferorytaC)
