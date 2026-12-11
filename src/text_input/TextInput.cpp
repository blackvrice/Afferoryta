#include <afferoryta/text_input/TextInput.hpp>

#include <axiontela/text/Utf16.hpp>
#include <axiontela/text/Utf8.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

TextInputAssembler::TextInputAssembler() {
    m_pending.reserve(256);
    m_frameText.reserve(256);
    m_composition.text.reserve(128);
}

bool TextInputAssembler::apply(const InputEvent& e) {
    if (!isTextEvent(e.type)) {
        return false;
    }
    if (e.type == EventType::CompositionStart) {
        m_pending.clear();
        m_pendingType = EventType::None;
        m_composition.text.clear();
        m_composition.cursor = -1;
        m_composition.targetStart = 0;
        m_composition.targetLength = 0;
        m_composition.active = true;
        return true;
    }
    if (e.type == EventType::CompositionCancel) {
        m_pending.clear();
        m_pendingType = EventType::None;
        const bool wasActive = m_composition.active;
        m_composition.text.clear();
        m_composition.active = false;
        if (wasActive && m_client != nullptr) {
            m_client->cancelComposition();
        }
        return true;
    }
    // 조각 합치기: 다른 종류가 끼어들면 앞 조각은 버린다 (백엔드 오류 — 섞이지 않게)
    if (m_pendingType != e.type) {
        m_pending.clear();
        m_pendingType = e.type;
    }
    m_pending.append(e.payload.text.text());
    if (e.has(kFlagTextMore)) {
        return true;
    }
    m_pendingType = EventType::None;

    switch (e.type) {
    case EventType::TextInput: {
        const std::string clean = text::stripControl(m_pending);
        if (!clean.empty()) {
            m_frameText += clean;
            if (m_client != nullptr) {
                m_client->insertText(clean);
            }
        }
        break;
    }
    case EventType::CompositionUpdate:
        if (!m_composition.active) {
            m_composition.active = true; // Start 없이 Update 가 옴 (일부 IME) — 조합을 시작한 것으로 본다
        }
        m_composition.text = m_pending;
        m_composition.cursor = e.payload.text.cursor;
        m_composition.targetStart = e.payload.text.targetStart;
        m_composition.targetLength = e.payload.text.targetLength;
        if (m_client != nullptr) {
            m_client->setComposition(m_composition);
        }
        break;
    case EventType::CompositionCommit: {
        const std::string clean = text::stripControl(m_pending);
        m_composition.text.clear();
        m_composition.active = false;
        m_frameText += clean;
        if (m_client != nullptr) {
            m_client->commit(clean);
        }
        break;
    }
    default:
        break;
    }
    m_pending.clear();
    return true;
}

void TextInputAssembler::reset() {
    m_pending.clear();
    m_pendingType = EventType::None;
    if (m_composition.active) {
        m_composition.active = false;
        m_composition.text.clear();
        if (m_client != nullptr) {
            m_client->cancelComposition();
        }
    }
}

bool TextInputAssembler::shouldEditorHandleKey(const InputEvent& keyEvent) const noexcept {
    if (keyEvent.type != EventType::KeyDown && keyEvent.type != EventType::KeyUp) {
        return false;
    }
    if (keyEvent.has(kFlagImeProcessed)) {
        return false; // IME 가 쓴 키
    }
    return !m_composition.active;
}

// --- SimpleTextBuffer -------------------------------------------------------

void SimpleTextBuffer::insertText(std::string_view utf8) {
    m_text.insert(m_caret, utf8);
    m_caret += utf8.size();
}

void SimpleTextBuffer::setComposition(const CompositionState& state) { m_preedit = state.text; }

void SimpleTextBuffer::commit(std::string_view utf8) {
    m_preedit.clear();
    insertText(utf8);
}

void SimpleTextBuffer::cancelComposition() { m_preedit.clear(); }

void SimpleTextBuffer::backspace() {
    if (!m_preedit.empty() || m_caret == 0) {
        return;
    }
    usize p = m_caret - 1;
    while (p > 0 && (static_cast<u8>(m_text[p]) & 0xC0u) == 0x80u) {
        --p;
    }
    m_text.erase(p, m_caret - p);
    m_caret = p;
}

void SimpleTextBuffer::moveLeft() {
    if (m_caret == 0) {
        return;
    }
    usize p = m_caret - 1;
    while (p > 0 && (static_cast<u8>(m_text[p]) & 0xC0u) == 0x80u) {
        --p;
    }
    m_caret = p;
}

void SimpleTextBuffer::moveRight() {
    if (m_caret >= m_text.size()) {
        return;
    }
    usize p = m_caret;
    (void)axiontela::utf8::decodeNext(m_text, p);
    m_caret = p;
}

std::string SimpleTextBuffer::displayText() const {
    std::string out = m_text;
    out.insert(m_caret, m_preedit);
    return out;
}

// --- text -------------------------------------------------------------------

namespace text {

std::string fromUtf16(std::u16string_view s) { return axiontela::utf16::toUtf8(s); }

std::u16string toUtf16(std::string_view s) { return axiontela::utf16::fromUtf8(s); }

usize codepointCount(std::string_view s) noexcept { return axiontela::utf8::length(s); }

usize byteOffsetOfCodepoint(std::string_view s, usize codepointIndex) noexcept {
    usize pos = 0;
    for (usize i = 0; i < codepointIndex && pos < s.size(); ++i) {
        (void)axiontela::utf8::decodeNext(s, pos);
    }
    return pos;
}

usize codepointIndexFromUtf16(std::u16string_view s, usize utf16Index) noexcept {
    usize cp = 0;
    for (usize i = 0; i < s.size() && i < utf16Index; ++i) {
        const char16_t u = s[i];
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            ++i; // 서로게이트 쌍 = 코드 포인트 하나
        }
        ++cp;
    }
    return cp;
}

std::string stripControl(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (usize pos = 0; pos < s.size();) {
        const char32_t cp = axiontela::utf8::decodeNext(s, pos);
        const bool control = cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp < 0xA0);
        if (!control) {
            axiontela::utf8::append(out, cp); // 잘못된 바이트는 U+FFFD 로 정규화
        }
    }
    return out;
}

} // namespace text

} // namespace afferoryta
