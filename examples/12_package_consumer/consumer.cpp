// 패키지 소비자 (C++): 공개 헤더 · 정적 라이브러리만으로 링크되는지, ABI 버전이 맞는지 확인
#include <cstdio>

#include <afferoryta/core/Version.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

int main() {
    using namespace afferoryta;
    InputSystem input;
    ActionMap m("Consumer");
    const ActionId jump = m.addAction("Jump", ActionType::Digital).bind(Key::Space);
    const ContextId c = input.contexts().create({.name = "c"}, std::move(m));
    input.contexts().push(c);
    {
        VirtualKeyboard kb(input);
        kb.press(Key::Space);
        input.update();
    }
    const bool ok = input.contexts().state(c).pressed(jump);
    std::printf("Afferoryta %s consumer: %s\n", AFFERORYTA_VERSION_STRING, ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
