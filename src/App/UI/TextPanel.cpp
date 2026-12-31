#include "App/UI/TextPanel.hpp"
#include "Core/Text.hpp"
#include "App/Areas.hpp"
#include "App/ScriptFiles.hpp"
#include "App/UI/Colors.hpp"
#include "Slate/Painter.hpp"
#include "Slate/Tree.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
namespace fs = std::filesystem;
using namespace BPP;

/** Text of a file. It stays in memory when its area is closed, so changes are not lost. */
struct FTextDocument {
    fs::path path;
    std::string text, saved;
    fs::file_time_type time{};
    uint64_t revision = 1;
    bool windowsLines = false, tabs = false, warned = false;
    bool Changed() const { return text != saved; }
};
namespace {
constexpr uintmax_t Largest = 1u << 20;
std::vector<std::shared_ptr<FTextDocument>>& Documents() { static std::vector<std::shared_ptr<FTextDocument>> list; return list; }

bool Read(FTextDocument& document) {
    std::error_code error;
    const auto size = fs::file_size(document.path, error);
    if (error || size > Largest) return false;
    std::ifstream file(document.path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (file.bad() || text.find('\0') != std::string::npos) return false;
    document.windowsLines = text.find("\r\n") != std::string::npos;
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    // The editor indents with spaces. Files that used tabs get them back when they are saved.
    document.tabs = text.find('\t') != std::string::npos;
    if (document.tabs) {
        std::string spaces;
        for (const char c : text) if (c == '\t') spaces += "    "; else spaces += c;
        text = std::move(spaces);
    }
    if (text != document.text) ++document.revision;
    document.text = document.saved = std::move(text);
    document.time = fs::last_write_time(document.path, error);
    document.warned = false;
    return true;
}
bool IsText(const fs::path& path) {
    auto extension = path.extension().string();
    extension = BPP::Lower(extension);
    static const std::string known = " .cpp .hpp .h .c .inl .txt .md .json .ini .cfg .csv .xml .vert .frag .comp .glsl ";
    return !extension.empty() && known.find(" " + extension + " ") != std::string::npos;
}

/** Text box for code: Tab indents and lines are not wrapped at spaces. */
class CodeBox final : public MultiLineEditableTextBox {
public:
    FReply OnKeyDown(const FKeyEvent& event) override {
        if (event.Key == VK_TAB && !event.Shift && !event.Ctrl && !event.Alt) { StudioWidget::Studio().Areas().Type("    "); return FReply::Handled(); }
        return MultiLineEditableTextBox::OnKeyDown(event);
    }
};
class LineNumbers final : public Widget {
public:
    const MultiLineEditableTextBox* text = nullptr;
};
void PaintNumbers(Slate::FPainter& p, Slate::SWidget& node, FRect r) {
    const auto& box = *static_cast<LineNumbers&>(*node.Source).text;
    p.Rect(r, Slate::ToColor(Colors::Panel));
    const auto from = p.Position();
    const float height = box.LineHeight(), top = r.Y + box.Padding.Top - box.ScrollOffset;
    int number = 1, current = 1;
    for (size_t i = 0; i < std::min(box.TextCursor.Caret, box.Text.size()); ++i) current += box.Text[i] == '\n';
    size_t position = 0;
    for (float y = top; y < r.Y + r.Height; y += height, ++number) {
        if (y > r.Y - height) p.TextIn({r.X, y, r.Width - 8, std::round(box.Font.Size * 1.3f)}, std::to_string(number), box.Font, Slate::ToColor(number == current ? Colors::Ink : Colors::Muted, number == current ? 1.f : .7f), 2, false);
        position = box.Text.find('\n', position);
        if (position == std::string::npos) break;
        ++position;
    }
    p.Clip(from, r);
}
}
TextPanel::~TextPanel() {
    if (TextHost) TextHost->ClearChildren();
    if (NumberHost) NumberHost->ClearChildren();
}
void TextPanel::NativeOnInitialized() {
    Slate::RegisterWidgetPainter(typeid(LineNumbers), PaintNumbers);
    text = std::make_unique<CodeBox>();
    text->bAutoWrapText = false;
    text->Font.Size = 13;
    text->Padding = {8, 6, 12, 6};
    text->ForegroundColor = Colors::Ink;
    text->BackgroundColor = Colors::Field;
    text->OnTextChanged.Add([this] { Edited(); });
    auto lines = std::make_unique<LineNumbers>();
    lines->text = text.get();
    lines->VisibilityState = Visibility::HitTestInvisible;
    numbers = std::move(lines);
    TextHost->AddChild(text.get());
    NumberHost->AddChild(numbers.get());
    // A new editor continues with the file that was used last.
    Show(Documents().empty() ? nullptr : Documents().back());
    ListFiles();
}
void TextPanel::OnAreaResized(FVector2D size) { SetShown(Notice, size.X >= 520); if (Notice->IsVisible()) Notice->VisibilityState = Visibility::HitTestInvisible; }
void TextPanel::Focus() { Studio().Areas().SetFocus(text.get()); }

// ---- Files -----------------------------------------------------------------
void TextPanel::ListFiles() {
    listing = true;
    files.clear();
    std::error_code error;
    const auto root = fs::absolute(fs::u8path(FProject::Get().Source())).lexically_normal().parent_path();
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end && files.size() < 500; it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored) && IsText(it->path())) files.push_back(it->path());
    }
    // Files from other folders stay in the list while they are open.
    for (const auto& open : Documents()) if (std::find(files.begin(), files.end(), open->path) == files.end()) files.push_back(open->path);
    std::sort(files.begin(), files.end());
    Files->ClearOptions();
    for (const auto& file : files) {
        const auto name = file.lexically_relative(root).generic_u8string();
        Files->AddOption(name.empty() || name.rfind("..", 0) == 0 ? file.filename().u8string() : name);
    }
    const auto found = document ? std::find(files.begin(), files.end(), document->path) : files.end();
    Files->SetSelectedIndex(found == files.end() ? -1 : int(found - files.begin()));
    listing = false;
}
void TextPanel::FileChosen() {
    const int index = Files->GetSelectedIndex();
    if (!listing && index >= 0 && size_t(index) < files.size() && !Open(files[size_t(index)])) Studio().Notify("This file cannot be shown as text", Slate::ENotification::Warning);
}
bool TextPanel::Open(const fs::path& chosen, int line) {
    if (!IsText(chosen)) return false;
    const auto path = fs::absolute(chosen).lexically_normal();
    auto& list = Documents();
    auto found = std::find_if(list.begin(), list.end(), [&](const auto& item) { return item->path == path; });
    std::shared_ptr<FTextDocument> next;
    if (found != list.end()) { next = *found; list.erase(found); }
    else {
        next = std::make_shared<FTextDocument>();
        next->path = path;
        if (!Read(*next)) return false;
        // Unchanged files that nobody looks at are read again when they are needed.
        list.erase(std::remove_if(list.begin(), list.end(), [](const auto& item) { return item.use_count() == 1 && !item->Changed(); }), list.end());
    }
    list.push_back(next);
    Show(next);
    ListFiles();
    if (line > 0) GoToLine(line);
    return true;
}
void TextPanel::Show(std::shared_ptr<FTextDocument> next) {
    document = std::move(next);
    text->Text = document ? document->text : std::string();
    text->HintText = document ? "" : "Choose a file above, or open one in the content browser";
    text->bIsReadOnly = !document;
    text->TextCursor = {};
    text->ScrollOffset = 0;
    revision = document ? document->revision : 0;
    Studio().dirty = true;
}
void TextPanel::GoToLine(int line) { goTo = line; }
void TextPanel::Edited() {
    if (!document) return;
    document->text = text->Text;
    revision = ++document->revision;
}
bool TextPanel::Write(FTextDocument& target) {
    if (!ScriptFiles::Writable(target.path.parent_path())) { Studio().Notify("Only files of the project can be saved", Slate::ENotification::Warning); return false; }
    std::string content;
    content.reserve(target.text.size());
    bool start = true;
    for (size_t i = 0; i < target.text.size(); ++i) {
        const char c = target.text[i];
        if (start && target.tabs && target.text.compare(i, 4, "    ") == 0) { content += '\t'; i += 3; continue; }
        start = c == '\n';
        if (start && target.windowsLines) content += '\r';
        content += c;
    }
    std::error_code error;
    auto copy = target.path;
    copy += ".new";
    { std::ofstream file(copy, std::ios::binary | std::ios::trunc); file << content; file.close(); if (!file) error = std::make_error_code(std::errc::io_error); }
    if (!error) fs::rename(copy, target.path, error);
    if (error) { std::error_code ignored; fs::remove(copy, ignored); Studio().Notify(target.path.filename().u8string() + " could not be saved", Slate::ENotification::Error); return false; }
    target.saved = target.text;
    target.time = fs::last_write_time(target.path, error);
    target.warned = false;
    return true;
}
void TextPanel::Save() { if (document && Write(*document)) Studio().Notify("Saved " + document->path.filename().u8string(), Slate::ENotification::Success); }
void TextPanel::SaveAll() {
    int count = 0;
    for (const auto& item : Documents()) if (item->Changed()) count += Write(*item);
    Studio().Notify(count ? "Files saved: " + std::to_string(count) : "Nothing to save");
}
void TextPanel::KeepUnsaved() {
    for (const auto& item : Documents()) {
        if (!item->Changed()) continue;
        const fs::path folder = "build/Backup/Text";
        std::error_code ignored;
        fs::create_directories(folder, ignored);
        std::ofstream(folder / item->path.filename(), std::ios::binary | std::ios::trunc) << item->text;
        LOG_ERR("Changes of " + item->path.filename().u8string() + " were not saved. A copy is in build/Backup/Text");
    }
    Documents().clear();
}

// ---- State -----------------------------------------------------------------
void TextPanel::NativeTick(float seconds) {
    if (!document) return;
    if (revision != document->revision) {
        // Another area or program changed the text.
        text->Text = document->text;
        text->TextCursor.Clamp(text->Text);
        revision = document->revision;
        Studio().dirty = true;
    }
    if (const auto view = Studio().Areas().GeometryOf(text.get()); goTo > 0 && view.Height > 0) {
        size_t position = 0;
        for (int line = 1; line < goTo && position != std::string::npos; ++line) { position = text->Text.find('\n', position); if (position != std::string::npos) ++position; }
        if (position == std::string::npos) position = text->Text.size();
        text->TextCursor = {position, position};
        text->ScrollOffset = std::max(0.f, float(goTo - 1) * text->LineHeight() - view.Height * .4f);
        goTo = 0;
        Studio().dirty = true;
    }
    if ((checkTime += seconds) < 1) return;
    checkTime = 0;
    std::error_code error;
    const auto time = fs::last_write_time(document->path, error);
    if (error || time == document->time) return;
    if (!document->Changed()) { Read(*document); return; }
    if (!document->warned) Studio().Notify(document->path.filename().u8string() + " was changed by another program. Saving replaces that version", Slate::ENotification::Warning);
    document->warned = true;
}
void TextPanel::OnRefresh() {
    SaveButton->bIsEnabled = document && document->Changed();
    if (!document) { Notice->Text.clear(); return; }
    int line = 1;
    const auto caret = std::min(text->TextCursor.Caret, text->Text.size());
    const auto start = TextEdit::LineStart(text->Text, caret);
    line += int(std::count(text->Text.begin(), text->Text.begin() + std::ptrdiff_t(caret), '\n'));
    Notice->Text = std::string(document->Changed() ? "Changed     " : "") + "Line " + std::to_string(line) + ", column " + std::to_string(TextEdit::Length(text->Text.substr(start, caret - start)) + 1);
}
FReply TextPanel::OnKeyDown(const FKeyEvent& event) {
    if (event.Key != 'S' || !event.Ctrl || event.Alt) return FReply::Unhandled();
    if (!event.Repeat) event.Shift ? SaveAll() : Save();
    return FReply::Handled();
}
