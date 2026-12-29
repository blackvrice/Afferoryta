# 자동화 테스트 (실제 장치 · 창 · IME 없이 — Headless 백엔드 · 가상 장치 · 수동 시계). 수동 검증은 docs/MANUAL_VERIFICATION.md.
#   afferoryta_tests     doctest, C++ 모듈 전체 (+ GLFW 어댑터 · Serivexa 통합이 있으면)
#   afferoryta_c_test    순수 C (C11) — C ABI 공유 라이브러리 afferoryta_c
#   afferoryta_sdl3_check SDL3 어댑터 컴파일 확인 (SDL3 헤더가 있을 때, 링크 없음)
#   afferoryta_module_deps 모듈 의존 검사 (tools/check_module_deps.cmake)

set(_unit_sources
    main.cpp
    unit/EventTests.cpp
    unit/DeviceStateTests.cpp
    unit/TextInputTests.cpp
    unit/ActionTests.cpp
    unit/RecordingTests.cpp
    unit/UpgradeV02Tests.cpp
    unit/UpgradeV03Tests.cpp)
if(TARGET AfferorytaGlfw)
    list(APPEND _unit_sources integration/GlfwAdapterTests.cpp)
endif()
if(TARGET AfferorytaSerivexaProfile)
    list(APPEND _unit_sources integration/SerivexaProfileTests.cpp)
endif()

add_executable(afferoryta_tests ${_unit_sources})
target_include_directories(afferoryta_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
target_link_libraries(afferoryta_tests PRIVATE Afferoryta::Afferoryta afferoryta_warnings afferoryta_sanitizers)
if(TARGET AfferorytaGlfw)
    target_link_libraries(afferoryta_tests PRIVATE Afferoryta::Glfw)
endif()
if(TARGET AfferorytaSerivexaProfile)
    target_link_libraries(afferoryta_tests PRIVATE Afferoryta::SerivexaProfile)
endif()
if(MSVC)
    target_compile_options(afferoryta_tests PRIVATE /utf-8 /bigobj)
endif()
add_test(NAME afferoryta_tests COMMAND afferoryta_tests)

if(TARGET AfferorytaC)
    enable_language(C)
    add_executable(afferoryta_c_test unit/CApiTest.c)
    set_target_properties(afferoryta_c_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    target_link_libraries(afferoryta_c_test PRIVATE Afferoryta::C)
    if(MSVC)
        target_compile_options(afferoryta_c_test PRIVATE /utf-8 /W4 /WX)
    else()
        target_compile_options(afferoryta_c_test PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()
    if(AFFERORYTA_ENABLE_SANITIZERS AND NOT MSVC)
        # C 실행 파일이 UBSan 으로 만든 C++ .so (afferoryta_c) 를 링크하면 UBSan C++ 런타임이 필요하다 → C++ 링커로
        set_target_properties(afferoryta_c_test PROPERTIES LINKER_LANGUAGE CXX)
    endif()
    add_test(NAME afferoryta_c_test COMMAND afferoryta_c_test)
    if(WIN32)
        # 공유 라이브러리를 실행 파일 옆에서 찾게 한다
        add_custom_command(TARGET afferoryta_c_test POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:AfferorytaC>" "$<TARGET_FILE_DIR:afferoryta_c_test>")
    endif()
endif()

if(AFFERORYTA_HAVE_SDL3_HEADERS AND TARGET AfferorytaSdl3)
    add_library(afferoryta_sdl3_check OBJECT integration/Sdl3CompileCheck.cpp)
    target_include_directories(afferoryta_sdl3_check SYSTEM PRIVATE "${AFFERORYTA_SDL3_INCLUDE_DIR}")
    target_link_libraries(afferoryta_sdl3_check PRIVATE Afferoryta::Sdl3 afferoryta_warnings)
    if(MSVC)
        target_compile_options(afferoryta_sdl3_check PRIVATE /utf-8)
    endif()
endif()

add_test(NAME afferoryta_module_deps
    COMMAND "${CMAKE_COMMAND}" "-DAFFERORYTA_ROOT=${PROJECT_SOURCE_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/check_module_deps.cmake")
