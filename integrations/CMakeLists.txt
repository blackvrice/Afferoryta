# 선택 통합 (Integration). 핵심 모듈은 이것들 없이 빌드 · 동작한다 — 단방향 의존 (통합 → Afferoryta 모듈 → Axiontela).
#
#   Afferoryta::Glfw            헤더 전용. GLFW 에 의존하지 않는다 (콜백 정수를 받는다).             AFFERORYTA_INTEGRATION_GLFW (ON)
#   Afferoryta::Sdl3            헤더 전용. 포함하는 애플리케이션이 SDL3 를 링크한다.                 AFFERORYTA_INTEGRATION_SDL (AUTO)
#                               AUTO/ON: 이 저장소 테스트에서 SDL3 헤더로 컴파일 확인 (AFFERORYTA_SDL3_INCLUDE_DIR 또는 find_package(SDL3)).
#   Afferoryta::SerivexaProfile Serivexa JSON 프로파일 (정적 라이브러리).                           AFFERORYTA_INTEGRATION_SERIVEXA (AUTO)
#                               AUTO: find_package(Serivexa 0.1.0 CONFIG) 가 되면 빌드, ON: 없으면 실패, OFF: 빌드 안 함.

set(AFFERORYTA_INTEGRATION_TARGETS "")

if(AFFERORYTA_INTEGRATION_GLFW AND TARGET AfferorytaInput)
    add_library(AfferorytaGlfw INTERFACE)
    add_library(Afferoryta::Glfw ALIAS AfferorytaGlfw)
    set_target_properties(AfferorytaGlfw PROPERTIES EXPORT_NAME Glfw)
    target_include_directories(AfferorytaGlfw INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/glfw/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(AfferorytaGlfw INTERFACE Afferoryta::Input)
    list(APPEND AFFERORYTA_INTEGRATION_TARGETS AfferorytaGlfw)
    install(DIRECTORY glfw/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} COMPONENT Development)
endif()

if(NOT AFFERORYTA_INTEGRATION_SDL STREQUAL "OFF" AND TARGET AfferorytaInput AND TARGET AfferorytaPlatform)
    add_library(AfferorytaSdl3 INTERFACE)
    add_library(Afferoryta::Sdl3 ALIAS AfferorytaSdl3)
    set_target_properties(AfferorytaSdl3 PROPERTIES EXPORT_NAME Sdl3)
    target_include_directories(AfferorytaSdl3 INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/sdl/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(AfferorytaSdl3 INTERFACE Afferoryta::Input Afferoryta::Platform)
    list(APPEND AFFERORYTA_INTEGRATION_TARGETS AfferorytaSdl3)
    install(DIRECTORY sdl/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} COMPONENT Development)

    # 컴파일 확인용 SDL3 헤더 (링크는 하지 않는다)
    set(AFFERORYTA_SDL3_INCLUDE_DIR "" CACHE PATH "SDL3 include directory (contains SDL3/SDL.h) for the adapter compile check")
    if(NOT AFFERORYTA_SDL3_INCLUDE_DIR)
        find_package(SDL3 CONFIG QUIET)
        if(TARGET SDL3::Headers)
            get_target_property(_sdl_inc SDL3::Headers INTERFACE_INCLUDE_DIRECTORIES)
            set(AFFERORYTA_SDL3_INCLUDE_DIR "${_sdl_inc}")
        endif()
    endif()
    if(AFFERORYTA_SDL3_INCLUDE_DIR AND EXISTS "${AFFERORYTA_SDL3_INCLUDE_DIR}/SDL3/SDL.h")
        set(AFFERORYTA_HAVE_SDL3_HEADERS ON PARENT_SCOPE)
        set(AFFERORYTA_SDL3_INCLUDE_DIR "${AFFERORYTA_SDL3_INCLUDE_DIR}" PARENT_SCOPE)
        message(STATUS "Afferoryta: SDL3 headers for adapter check: ${AFFERORYTA_SDL3_INCLUDE_DIR}")
    elseif(AFFERORYTA_INTEGRATION_SDL STREQUAL "ON")
        message(FATAL_ERROR "AFFERORYTA_INTEGRATION_SDL=ON but SDL3 headers were not found (set AFFERORYTA_SDL3_INCLUDE_DIR)")
    endif()
endif()

if(NOT AFFERORYTA_INTEGRATION_SERIVEXA STREQUAL "OFF" AND TARGET AfferorytaSerialization)
    if(AFFERORYTA_INTEGRATION_SERIVEXA STREQUAL "ON")
        find_package(Serivexa 0.1.0 CONFIG REQUIRED COMPONENTS Json)
    else()
        find_package(Serivexa 0.1.0 CONFIG QUIET COMPONENTS Json)
    endif()
    if(TARGET Serivexa::Json)
        add_library(AfferorytaSerivexaProfile STATIC serialization/src/JsonProfile.cpp)
        add_library(Afferoryta::SerivexaProfile ALIAS AfferorytaSerivexaProfile)
        set_target_properties(AfferorytaSerivexaProfile PROPERTIES EXPORT_NAME SerivexaProfile DEBUG_POSTFIX d)
        target_include_directories(AfferorytaSerivexaProfile PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/serialization/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
        target_link_libraries(AfferorytaSerivexaProfile PUBLIC Afferoryta::Serialization Serivexa::Json
            PRIVATE afferoryta_warnings)
        set_property(GLOBAL PROPERTY AFFERORYTA_HAVE_SERIVEXA ON)
        install(DIRECTORY serialization/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} COMPONENT Development)
        message(STATUS "Afferoryta: Serivexa integration ON (Serivexa ${Serivexa_VERSION})")
    else()
        message(STATUS "Afferoryta: Serivexa not found — JSON profile integration skipped (core text profiles still available)")
    endif()
endif()

set_property(GLOBAL PROPERTY AFFERORYTA_INTEGRATION_TARGETS ${AFFERORYTA_INTEGRATION_TARGETS})
