# 예제 (AFFERORYTA_BUILD_EXAMPLES). GUI 프레임워크 의존 없음 — 창이 필요한 예제는 Windows 에서 최소 Win32 창 (common/ExampleWindow.hpp),
# 다른 OS 에서는 가상 장치로 같은 경로를 보여 준다. 12 번 (패키지 소비자) 은 별도 CMake 프로젝트다 (tools/test_consumer.cmake).
set(_examples
    01_basic_keyboard_mouse:afferoryta_example_basic
    02_gamepad_viewer:afferoryta_example_gamepad
    03_action_mapping:afferoryta_example_actions
    04_runtime_remap:afferoryta_example_remap
    05_multi_window:afferoryta_example_multiwindow
    06_text_input_ime:afferoryta_example_ime
    07_recorder_replay:afferoryta_example_replay
    08_virtual_device_test:afferoryta_example_virtual
    09_fixed_tick:afferoryta_example_fixed_tick
    10_diagnostics:afferoryta_example_diagnostics
    13_graphoryta_integration:afferoryta_example_graphoryta
    14_interforyta_integration:afferoryta_example_interforyta)
foreach(_entry IN LISTS _examples)
    string(REPLACE ":" ";" _pair "${_entry}")
    list(GET _pair 0 _src)
    list(GET _pair 1 _name)
    add_executable(${_name} ${_src}.cpp)
    target_link_libraries(${_name} PRIVATE Afferoryta::Afferoryta afferoryta_warnings)
    target_include_directories(${_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options(${_name} PRIVATE /utf-8)
    endif()
endforeach()

# 자동으로 검증할 수 있는 예제 (가상 장치만 쓰는 것) 는 테스트로도 돌린다
if(AFFERORYTA_BUILD_TESTS)
    add_test(NAME example_actions COMMAND afferoryta_example_actions)
    add_test(NAME example_remap COMMAND afferoryta_example_remap)
    add_test(NAME example_replay COMMAND afferoryta_example_replay)
    add_test(NAME example_virtual COMMAND afferoryta_example_virtual)
    add_test(NAME example_fixed_tick COMMAND afferoryta_example_fixed_tick)
    add_test(NAME example_graphoryta COMMAND afferoryta_example_graphoryta)
    add_test(NAME example_interforyta COMMAND afferoryta_example_interforyta)
endif()

if(TARGET AfferorytaC)
    enable_language(C)
    add_executable(afferoryta_example_c 11_c_abi_example.c)
    target_link_libraries(afferoryta_example_c PRIVATE Afferoryta::C)
    add_executable(afferoryta_example_nova_ffi 15_nova_ffi_integration.c)
    target_link_libraries(afferoryta_example_nova_ffi PRIVATE Afferoryta::C)
    if(MSVC)
        target_compile_options(afferoryta_example_c PRIVATE /utf-8)
        target_compile_options(afferoryta_example_nova_ffi PRIVATE /utf-8)
    elseif(AFFERORYTA_ENABLE_SANITIZERS)
        # UBSan 으로 만든 C++ .so 를 링크하면 UBSan C++ 런타임이 필요하다 → C++ 링커로
        set_target_properties(afferoryta_example_c afferoryta_example_nova_ffi PROPERTIES LINKER_LANGUAGE CXX)
    endif()
    if(WIN32)
        add_custom_command(TARGET afferoryta_example_c POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:AfferorytaC>" "$<TARGET_FILE_DIR:afferoryta_example_c>")
        add_custom_command(TARGET afferoryta_example_nova_ffi POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:AfferorytaC>" "$<TARGET_FILE_DIR:afferoryta_example_nova_ffi>")
    endif()
    if(AFFERORYTA_BUILD_TESTS)
        add_test(NAME example_c COMMAND afferoryta_example_c)
        add_test(NAME example_nova_ffi COMMAND afferoryta_example_nova_ffi)
    endif()
endif()
