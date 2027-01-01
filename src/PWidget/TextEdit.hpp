#pragma once
#include "PWidget/Pannels.hpp"
#include <string>
#include <vector>

namespace BPP {
// Text editing operations shared by every widget that edits UTF-8 text.
namespace TextEdit {
PANNELS_API size_t Next(const std::string& text, size_t position);
PANNELS_API size_t Previous(const std::string& text, size_t position);
PANNELS_API size_t NextWord(const std::string& text, size_t position);
PANNELS_API size_t PreviousWord(const std::string& text, size_t position);
PANNELS_API size_t LineStart(const std::string& text, size_t position);
PANNELS_API size_t LineEnd(const std::string& text, size_t position);
PANNELS_API size_t Length(const std::string& text);
PANNELS_API void AppendUtf8(std::string& text, uint32_t codepoint);
/** @brief Remove control characters. Line breaks are kept only for multi-line editors. */
PANNELS_API std::string Sanitize(const std::string& text, bool multiline);
}

/** @brief Owns the undo history of the text box that currently has keyboard focus. */
class PANNELS_API FTextEditor {
public:
    void Attach(std::string* text, FTextCursor* cursor, bool multiline, bool readOnly, size_t maxLength = 0);
    void Detach();
    bool IsAttached() const { return text != nullptr; }

    bool Insert(const std::string& value);
    bool Backspace(bool word);
    bool Delete(bool word);
    void Move(size_t position, bool select);
    void Left(bool select, bool word);
    void Right(bool select, bool word);
    void Home(bool select, bool document);
    void End(bool select, bool document);
    void SelectAll();
    void SelectWord(size_t position);
    std::string Selected() const;
    bool DeleteSelection();
    bool Undo();
    bool Redo();
private:
    struct Snapshot { std::string text; FTextCursor cursor; };
    std::string* text = nullptr;
    FTextCursor* cursor = nullptr;
    bool multiline = false, readOnly = false, typing = false;
    size_t maxLength = 0;
    std::vector<Snapshot> undo, redo;
    void Record(bool continueTyping);
};

/** @brief One visual line after wrapping. End excludes the line break itself. */
struct FTextLine { size_t Begin = 0, End = 0; float Width = 0; };
/** @brief Break text at spaces so every line fits. A width of zero disables wrapping. */
PANNELS_API std::vector<FTextLine> WrapText(const std::string& text, const FSlateFontInfo& font, float width);
/** @brief Byte offset nearest to a horizontal position inside a single line. */
PANNELS_API size_t PositionAt(const std::string& line, const FSlateFontInfo& font, float x);

/** @brief Measures text with the metrics of the active font atlas. */
using FTextMeasure = float(*)(const char* text, size_t length, const FSlateFontInfo& font, void* userData);
PANNELS_API void SetTextMeasure(FTextMeasure function, void* userData);
/** @brief Texts are measured with letters of this size, so a smaller or larger interface fits exactly. */
PANNELS_API void SetTextScale(float scale);
PANNELS_API float MeasureTextWidth(const char* text, size_t length, const FSlateFontInfo& font);
inline float MeasureTextWidth(const std::string& text, const FSlateFontInfo& font) { return MeasureTextWidth(text.data(), text.size(), font); }
/** @brief Size of possibly multi-line text without wrapping. */
PANNELS_API FVector2D MeasureText(const std::string& text, const FSlateFontInfo& font, float lineHeight = 1.2f);
}
