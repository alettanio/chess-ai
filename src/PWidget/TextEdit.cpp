#include "PWidget/TextEdit.hpp"
#include "PWidget/TextEngine.hpp"

namespace BPP {
namespace {
bool Continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }
bool WordCharacter(const std::string& text, size_t position) {
    const auto c = static_cast<unsigned char>(text[position]);
    return c >= 0x80 || std::isalnum(c) || c == '_';
}
FTextMeasure measure = nullptr;
void* measureData = nullptr;
}

namespace TextEdit {
size_t Next(const std::string& text, size_t position) {
    if (position >= text.size()) return text.size();
    do ++position; while (position < text.size() && Continuation(text[position]));
    return position;
}
size_t Previous(const std::string& text, size_t position) {
    position = std::min(position, text.size());
    if (!position) return 0;
    do --position; while (position && Continuation(text[position]));
    return position;
}
size_t NextWord(const std::string& text, size_t position) {
    while (position < text.size() && WordCharacter(text, position)) ++position;
    while (position < text.size() && !WordCharacter(text, position)) ++position;
    return position;
}
size_t PreviousWord(const std::string& text, size_t position) {
    position = std::min(position, text.size());
    while (position && !WordCharacter(text, position - 1)) --position;
    while (position && WordCharacter(text, position - 1)) --position;
    return position;
}
size_t LineStart(const std::string& text, size_t position) {
    position = std::min(position, text.size());
    while (position && text[position - 1] != '\n') --position;
    return position;
}
size_t LineEnd(const std::string& text, size_t position) {
    while (position < text.size() && text[position] != '\n') ++position;
    return std::min(position, text.size());
}
size_t Length(const std::string& text) {
    return size_t(std::count_if(text.begin(), text.end(), [](char c) { return !Continuation(c); }));
}
void AppendUtf8(std::string& out, uint32_t c) {
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    else if (c < 0x110000) {
        out += char(0xF0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 0x3F));
        out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F));
    }
}
std::string Sanitize(const std::string& text, bool multiline) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '\t') { out += "    "; continue; }
        if (c == '\n') { if (multiline) out += c; else out += ' '; continue; }
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) continue;
        out += c;
    }
    return out;
}
}

void FTextEditor::Attach(std::string* target, FTextCursor* position, bool lines, bool locked, size_t limit) {
    if (text != target) { undo.clear(); redo.clear(); typing = false; }
    text = target; cursor = position; multiline = lines; readOnly = locked; maxLength = limit;
    if (cursor && text) cursor->Clamp(*text);
}
void FTextEditor::Detach() { *this = FTextEditor{}; }

void FTextEditor::Record(bool continueTyping) {
    // One undo step covers a run of typed characters.
    if (continueTyping && typing && !undo.empty()) return;
    if (undo.size() == 200) undo.erase(undo.begin());
    undo.push_back({*text, *cursor});
    redo.clear();
    typing = continueTyping;
}
bool FTextEditor::Insert(const std::string& raw) {
    if (!text || readOnly) return false;
    auto value = TextEdit::Sanitize(raw, multiline);
    if (value.empty()) return false;
    if (maxLength) {
        const size_t used = TextEdit::Length(*text) - TextEdit::Length(Selected());
        size_t room = used < maxLength ? maxLength - used : 0, end = 0;
        while (room-- && end < value.size()) end = TextEdit::Next(value, end);
        value.resize(end);
        if (value.empty()) return false;
    }
    const bool single = TextEdit::Length(value) == 1 && value != "\n" && value != " " && !cursor->HasSelection();
    Record(single);
    text->replace(cursor->First(), cursor->Last() - cursor->First(), value);
    cursor->Caret = cursor->Anchor = cursor->First() + value.size();
    return true;
}
bool FTextEditor::DeleteSelection() {
    if (!text || readOnly || !cursor->HasSelection()) return false;
    Record(false);
    const auto first = cursor->First();
    text->erase(first, cursor->Last() - first);
    cursor->Caret = cursor->Anchor = first;
    return true;
}
bool FTextEditor::Backspace(bool word) {
    if (!text || readOnly) return false;
    if (cursor->HasSelection()) return DeleteSelection();
    const auto from = word ? TextEdit::PreviousWord(*text, cursor->Caret) : TextEdit::Previous(*text, cursor->Caret);
    if (from == cursor->Caret) return false;
    Record(false);
    text->erase(from, cursor->Caret - from);
    cursor->Caret = cursor->Anchor = from;
    return true;
}
bool FTextEditor::Delete(bool word) {
    if (!text || readOnly) return false;
    if (cursor->HasSelection()) return DeleteSelection();
    const auto to = word ? TextEdit::NextWord(*text, cursor->Caret) : TextEdit::Next(*text, cursor->Caret);
    if (to == cursor->Caret) return false;
    Record(false);
    text->erase(cursor->Caret, to - cursor->Caret);
    return true;
}
void FTextEditor::Move(size_t position, bool select) {
    if (!text) return;
    cursor->Caret = std::min(position, text->size());
    if (!select) cursor->Anchor = cursor->Caret;
    cursor->Clamp(*text);
    typing = false;
}
void FTextEditor::Left(bool select, bool word) {
    if (!text) return;
    if (!select && cursor->HasSelection()) { Move(cursor->First(), false); return; }
    Move(word ? TextEdit::PreviousWord(*text, cursor->Caret) : TextEdit::Previous(*text, cursor->Caret), select);
}
void FTextEditor::Right(bool select, bool word) {
    if (!text) return;
    if (!select && cursor->HasSelection()) { Move(cursor->Last(), false); return; }
    Move(word ? TextEdit::NextWord(*text, cursor->Caret) : TextEdit::Next(*text, cursor->Caret), select);
}
void FTextEditor::Home(bool select, bool document) { if (text) Move(document ? 0 : TextEdit::LineStart(*text, cursor->Caret), select); }
void FTextEditor::End(bool select, bool document) { if (text) Move(document ? text->size() : TextEdit::LineEnd(*text, cursor->Caret), select); }
void FTextEditor::SelectAll() { if (text) { cursor->Anchor = 0; cursor->Caret = text->size(); typing = false; } }
void FTextEditor::SelectWord(size_t position) {
    if (!text) return;
    size_t first = std::min(position, text->size()), last = first;
    while (first && WordCharacter(*text, first - 1)) --first;
    while (last < text->size() && WordCharacter(*text, last)) ++last;
    cursor->Anchor = first; cursor->Caret = last; typing = false;
}
std::string FTextEditor::Selected() const { return text ? text->substr(cursor->First(), cursor->Last() - cursor->First()) : std::string{}; }
bool FTextEditor::Undo() {
    if (!text || undo.empty()) return false;
    redo.push_back({*text, *cursor});
    *text = std::move(undo.back().text); *cursor = undo.back().cursor;
    undo.pop_back(); typing = false;
    return true;
}
bool FTextEditor::Redo() {
    if (!text || redo.empty()) return false;
    undo.push_back({*text, *cursor});
    *text = std::move(redo.back().text); *cursor = redo.back().cursor;
    redo.pop_back(); typing = false;
    return true;
}

void SetTextMeasure(FTextMeasure function, void* userData) { measure = function; measureData = userData; }
static float textScale = 1;
void SetTextScale(float scale) { textScale = scale; }
float MeasureTextWidth(const char* text, size_t length, const FSlateFontInfo& font) {
    if (!length) return 0;
    if (measure && textScale != 1) {
        auto shown = font;
        shown.Size *= textScale;
        return measure(text, length, shown, measureData) / textScale;
    }
    if (measure) return measure(text, length, font, measureData);
    // Without a font atlas (tests and tools) use an average character width.
    size_t characters = 0;
    for (size_t i = 0; i < length; ++i) characters += !Continuation(text[i]);
    return float(characters) * (font.Size * .5f + float(font.LetterSpacing));
}
FVector2D MeasureText(const std::string& text, const FSlateFontInfo& font, float lineHeight) {
    float width = 0;
    size_t lines = 1, start = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i < text.size() && text[i] != '\n') continue;
        width = std::max(width, MeasureTextWidth(text.data() + start, i - start, font));
        if (i < text.size()) ++lines;
        start = i + 1;
    }
    return {std::ceil(width), std::ceil(float(lines) * font.Size * lineHeight)};
}

std::vector<FTextLine> WrapText(const std::string& text, const FSlateFontInfo& font, float width) {
    std::vector<FTextLine> lines;
    size_t begin = 0;
    for (;;) {
        const size_t end = TextEdit::LineEnd(text, begin);
        if (width <= 0) lines.push_back({begin, end, MeasureTextWidth(text.data() + begin, end - begin, font)});
        else {
            size_t start = begin;
            do {
                // Sum character advances and remember the last space that still fits.
                float used = 0, atSpace = 0;
                size_t position = start, space = std::string::npos;
                while (position < end) {
                    const size_t next = TextEdit::Next(text, position);
                    const float advance = MeasureTextWidth(text.data() + position, next - position, font);
                    if (used + advance > width && position > start) break;
                    if (text[position] == ' ') { space = position; atSpace = used; }
                    used += advance;
                    position = next;
                }
                if (position >= end) { lines.push_back({start, end, used}); start = end; break; }
                if (space != std::string::npos && space > start) { lines.push_back({start, space, atSpace}); start = space + 1; }
                else { lines.push_back({start, position, used}); start = position; }
            } while (start < end);
        }
        if (end >= text.size()) break;
        begin = end + 1;
    }
    return lines;
}
size_t PositionAt(const std::string& line, const FSlateFontInfo& font, float x) {
    float pen = 0;
    for (size_t position = 0; position < line.size();) {
        const size_t next = TextEdit::Next(line, position);
        const float advance = MeasureTextWidth(line.data() + position, next - position, font);
        if (x < pen + advance * .5f) return position;
        pen += advance;
        position = next;
    }
    return line.size();
}
}
