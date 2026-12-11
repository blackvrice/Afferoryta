// SDL3 어댑터 컴파일 확인 (SDL3 헤더만 — 링크 · 실행은 하지 않는다. 실제 SDL 실행은 수동 검증 항목)
#include <afferoryta/integrations/sdl/Sdl3Backend.hpp>

namespace {
[[maybe_unused]] std::unique_ptr<afferoryta::InputBackend> makeSdlBackendForCompileCheck() {
    return std::make_unique<afferoryta::Sdl3Backend>();
}
} // namespace
