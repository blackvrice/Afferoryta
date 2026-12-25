# Platform 모듈의 운영체제 라이브러리. 공개 헤더는 운영체제 헤더를 include 하지 않는다 — 링크만 전파된다
# (정적 라이브러리면 export 된 타깃이 $<LINK_ONLY:...> 로 소비자에게 넘긴다).
#   Windows: user32 (메시지 · 커서 · Raw Input · WM_POINTER), imm32 (IME), comctl32 (SetWindowSubclass).
#            XInput 과 GameInput 은 LoadLibrary 로 런타임에 연다 — 링크 의존이 없고, 없는 시스템에서는 자동 폴백한다.
#   Linux:   wayland-client + xkbcommon (Wayland), x11 + xi (X11/XInput2), libudev (선택적 evdev 핫플러그).
#            pkg-config 로 선택 탐지하므로 라이브러리가 없는 헤드리스 환경에서도 빌드가 깨지지 않는다.
#   macOS:   AppKit, CoreGraphics, GameController, Foundation 프레임워크.
if(WIN32)
    target_link_libraries(AfferorytaPlatform PRIVATE user32 imm32 comctl32)
elseif(APPLE)
    target_compile_definitions(AfferorytaPlatform PRIVATE AFFERORYTA_HAVE_COCOA=1)
    target_link_libraries(AfferorytaPlatform PRIVATE
        "-framework AppKit"
        "-framework CoreGraphics"
        "-framework GameController"
        "-framework Foundation")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(AFFERORYTA_WAYLAND QUIET wayland-client xkbcommon)
        if(AFFERORYTA_WAYLAND_FOUND)
            target_compile_definitions(AfferorytaPlatform PRIVATE AFFERORYTA_HAVE_WAYLAND=1)
            target_include_directories(AfferorytaPlatform PRIVATE ${AFFERORYTA_WAYLAND_INCLUDE_DIRS})
            target_link_libraries(AfferorytaPlatform PRIVATE ${AFFERORYTA_WAYLAND_LINK_LIBRARIES})
        endif()
        pkg_check_modules(AFFERORYTA_X11 QUIET x11 xi)
        if(AFFERORYTA_X11_FOUND)
            target_compile_definitions(AfferorytaPlatform PRIVATE AFFERORYTA_HAVE_X11=1)
            target_include_directories(AfferorytaPlatform PRIVATE ${AFFERORYTA_X11_INCLUDE_DIRS})
            target_link_libraries(AfferorytaPlatform PRIVATE ${AFFERORYTA_X11_LINK_LIBRARIES})
        endif()
        pkg_check_modules(AFFERORYTA_UDEV QUIET libudev)
        if(AFFERORYTA_UDEV_FOUND)
            target_compile_definitions(AfferorytaPlatform PRIVATE AFFERORYTA_HAVE_UDEV=1)
            target_include_directories(AfferorytaPlatform PRIVATE ${AFFERORYTA_UDEV_INCLUDE_DIRS})
            target_link_libraries(AfferorytaPlatform PRIVATE ${AFFERORYTA_UDEV_LINK_LIBRARIES})
        endif()
    endif()
endif()
