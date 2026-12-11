# Platform 모듈의 운영체제 라이브러리. 공개 헤더는 운영체제 헤더를 include 하지 않는다 — 링크만 전파된다
# (정적 라이브러리면 export 된 타깃이 $<LINK_ONLY:...> 로 소비자에게 넘긴다).
#   Windows: user32 (메시지 · 커서 · Raw Input · WM_POINTER), imm32 (IME), comctl32 (SetWindowSubclass).
#            XInput 은 LoadLibrary 로 런타임에 연다 (xinput1_4 → xinput9_1_0) — 링크 의존이 없고, 없는 시스템에서는
#            게임패드 Capability 가 꺼진다.
#   Linux · macOS: 0.1.0 에는 네이티브 백엔드가 없다 (키맵 표 · 헤드리스만) — 추가 라이브러리 없음.
if(WIN32)
    target_link_libraries(AfferorytaPlatform PRIVATE user32 imm32 comctl32)
endif()
