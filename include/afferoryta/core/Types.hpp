#pragma once
// 공통 자료형 (Core 모듈). Axiontela Base 의 정수 별칭 · 오류 형식을 그대로 쓴다 — 다시 정의하지 않는다.
//
// 새 헤더는 이 파일을 include 하고 `namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {` 로 연다.
// 스레드 안전: 값 타입만 있다.

#include <axiontela/base/Error.hpp>
#include <axiontela/base/Types.hpp>

#include <afferoryta/core/Version.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

using axiontela::f32;
using axiontela::f64;
using axiontela::i16;
using axiontela::i32;
using axiontela::i64;
using axiontela::i8;
using axiontela::u16;
using axiontela::u32;
using axiontela::u64;
using axiontela::u8;
using axiontela::usize;

// 오류: 실패할 수 있는 공개 함수는 Result<T> 를 돌려준다. 예외를 던지지 않는다.
// 지원하지 않는 기능 (장치 · 백엔드 · 운영체제) 은 ErrorCode::Unsupported — 성공처럼 처리하지 않는다.
using axiontela::Error;
using axiontela::ErrorCode;
using axiontela::makeError;
using axiontela::Result;
using Status = Result<void>;

} // namespace afferoryta
