#include "Slate/DevTools.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "PWidget/TextEdit.hpp"
#include "Slate/Application.hpp"
#include "Slate/Painter.hpp"
#include "Slate/Tree.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace BPP::Slate {
namespace {
FSlateFontInfo Font(float size) { FSlateFontInfo font; font.Size = size; return font; }
constexpr float RowHeight = 17;

/** Output, suggestions and frame of the console. */
class SConsoleView final : public Widget {
public:
    std::vector<std::string> lines, suggestions;
    std::string help;
    int selected = -1;
    float scroll = 0;       ///< Rows above the end.
    bool embedded = false;  ///< Part of a page. The command line is a separate widget below.
    bool IsInteractive() const override { return true; }
    FReply OnMouseButtonDown(const FPointerEvent&) override { return FReply::Handled(); }
    FReply OnMouseWheel(const FPointerEvent& e) override {
        const float page = std::max(0.f, float(lines.size()) - 4);
        scroll = std::clamp(scroll + e.WheelDelta * 3, 0.f, page);
        return FReply::Handled();
    }
};
void PaintConsole(FPainter& p, SWidget& node, FRect r) {
    auto& view = static_cast<SConsoleView&>(*node.Source);
    p.Rect(r, {.008f, .011f, .016f, view.embedded ? 1.f : .95f});
    if (!view.embedded) p.Rect({r.X, r.Y + r.Height - 1, r.Width, 1}, {.03f, .3f, .28f, 1});
    const auto start = p.Position();
    float y = r.Y + r.Height - (view.embedded ? 5 : 36) - RowHeight;
    const auto font = Font(12.5f);
    for (int i = int(view.lines.size()) - 1 - int(view.scroll); i >= 0 && y > r.Y - RowHeight; --i, y -= RowHeight) {
        const auto& line = view.lines[size_t(i)];
        const glm::vec4 color = line.rfind("> ", 0) == 0 ? glm::vec4(.1f, .62f, .55f, 1) : line.find("nknown") != std::string::npos || line.find("rror") != std::string::npos ? glm::vec4(.85f, .25f, .18f, 1) : glm::vec4(.6f, .65f, .73f, 1);
        p.TextIn({r.X + 12, y, r.Width - 24, RowHeight}, line, font, color);
    }
    p.Clip(start, r);
    if (view.scroll > 0) p.TextIn({r.X, r.Y + r.Height - 54, r.Width - 14, 16}, std::to_string(int(view.scroll)) + " more lines below", Font(11), {.75f, .4f, .05f, 1}, 2);
    if (view.suggestions.empty()) return;
    // Suggestions hang below the input field.
    float width = 260;
    for (const auto& s : view.suggestions) width = std::max(width, MeasureTextWidth(s, font) + 30);
    FRect box{r.X + 10, r.Y + r.Height + 2, width, float(view.suggestions.size()) * 20 + 8 + (view.help.empty() ? 0 : 20)};
    // An area may be at the lower edge of the window.
    if (view.embedded) { box.Width = std::min(box.Width, r.Width - 20); box.X = r.X + 6; box.Y = r.Y + r.Height - box.Height - 2; }
    p.Shadow(box, 4, 8, {0, 0, 0, .4f});
    p.RoundedRect(box, 4, {.014f, .019f, .027f, 1});
    p.Outline(box, 4, 1, {.07f, .09f, .12f, 1});
    float row = box.Y + 4;
    for (size_t i = 0; i < view.suggestions.size(); ++i, row += 20) {
        if (int(i) == view.selected) p.RoundedRect({box.X + 3, row, box.Width - 6, 20}, 3, {.03f, .18f, .17f, 1});
        p.TextIn({box.X + 10, row, box.Width - 20, 20}, view.suggestions[i], font, {.7f, .75f, .83f, 1});
    }
    if (!view.help.empty()) p.TextIn({box.X + 10, row, box.Width - 20, 20}, view.help, Font(11), {.33f, .38f, .46f, 1});
}

class SConsoleInput final : public EditableTextBox {
public:
    SConsoleView* view = nullptr;
    std::function<void()> close;
    /** The next ` was typed by the key that opened the console. */
    bool opening = false;
    void Fill(const std::string& text) {
        Text = text;
        TextCursor.Caret = TextCursor.Anchor = Text.size();
    }
    void Suggest() {
        // Only the last command of a line is completed.
        const auto start = Text.find_last_of(';');
        const auto word = Text.find_first_not_of(' ', start == std::string::npos ? 0 : start + 1);
        const auto part = word == std::string::npos ? std::string() : Text.substr(word);
        view->suggestions.clear();
        view->help.clear();
        view->selected = -1;
        prefix = word == std::string::npos ? Text.size() : word;
        if (part.empty()) return;
        const auto space = part.find(' ');
        if (space == std::string::npos) view->suggestions = FConsole::Get().Complete(part, 8);
        else if (const auto help = FConsole::Get().HelpFor(part.substr(0, space)); !help.empty()) { view->suggestions = {part.substr(0, space)}; view->help = help; }
        Describe();
    }
    void OnTextEdited() override {
        // The key that opens the console also types a character. It closes the window instead.
        if (const auto at = Text.find('`'); at != std::string::npos) {
            Text.erase(at, 1);
            TextCursor.Caret = TextCursor.Anchor = at;
            if (!opening && close) close();
            opening = false;
            return;
        }
        opening = false;
        historyAt = -1; Suggest(); EditableTextBox::OnTextEdited(); }
    void OnTextCommit(ETextCommit reason) override {
        if (reason == ETextCommit::OnCleared && close) close();
        if (reason != ETextCommit::OnEnter) return;
        const auto line = Text;
        Fill({});
        historyAt = -1;
        Suggest();
        view->scroll = 0;
        if (line.find_first_not_of(' ') != std::string::npos) FConsole::Get().Execute(line);
    }
    FReply OnKeyDown(const FKeyEvent& e) override {
        const auto& history = FConsole::Get().History();
        const int count = int(view->suggestions.size());
        switch (e.Key) {
            case VK_TAB:
                if (count) { view->selected = (view->selected + (e.Shift ? count - 1 + (view->selected < 0) : 1)) % count; Accept(); }
                return FReply::Handled();
            case VK_UP:
                if (historyAt < 0) historyAt = int(history.size());
                if (historyAt > 0) { Fill(history[size_t(--historyAt)]); view->suggestions.clear(); }
                return FReply::Handled();
            case VK_DOWN:
                if (historyAt >= 0 && historyAt + 1 < int(history.size())) Fill(history[size_t(++historyAt)]);
                else { historyAt = -1; Fill({}); }
                view->suggestions.clear();
                return FReply::Handled();
            case VK_PRIOR: case VK_NEXT:
                view->scroll = std::clamp(view->scroll + (e.Key == VK_PRIOR ? 10.f : -10.f), 0.f, std::max(0.f, float(view->lines.size()) - 4));
                return FReply::Handled();
            default: return EditableTextBox::OnKeyDown(e);
        }
    }
private:
    void Accept() {
        Fill(Text.substr(0, prefix) + view->suggestions[size_t(view->selected)] + " ");
        Describe();
    }
    void Describe() {
        const auto& s = view->suggestions;
        if (!s.empty()) view->help = FConsole::Get().HelpFor(s[size_t(std::max(0, view->selected))]);
    }
    size_t prefix = 0;
    int historyAt = -1;
};

class SProfilerView final : public Widget {
public:
    FVector2D ComputeDesiredSize() const override {
        return {286, 78.f + 16.f * float(std::min<size_t>(FProfiler::Get().Stats().size(), 18) + FProfiler::Get().Counters().size())};
    }
};
void PaintProfiler(FPainter& p, SWidget&, FRect r) {
    auto& profiler = FProfiler::Get();
    p.RoundedRect(r, 5, {.008f, .011f, .016f, .88f});
    p.Outline(r, 5, 1, {.06f, .08f, .11f, 1});
    char text[96];
    const double frame = profiler.FrameMilliseconds();
    std::snprintf(text, sizeof text, "%.2f ms  %.0f FPS", frame, frame > 0 ? 1000 / frame : 0);
    p.TextIn({r.X + 10, r.Y + 5, 150, 18}, text, Font(12.5f), {.85f, .88f, .93f, 1});
    std::snprintf(text, sizeof text, "1%% slowest %.2f ms", profiler.Percentile(.99));
    p.TextIn({r.X + 130, r.Y + 5, r.Width - 140, 18}, text, Font(11), {.42f, .47f, .55f, 1}, 2);
    // Bars up to 33 ms with lines at 60 and 30 FPS.
    const FRect graph{r.X + 10, r.Y + 27, r.Width - 20, 40};
    p.Rect(graph, {.02f, .026f, .036f, 1});
    const auto times = profiler.FrameTimes();
    const size_t shown = std::min<size_t>(times.size(), size_t(graph.Width / 2));
    for (size_t i = 0; i < shown; ++i) {
        const float t = times[times.size() - shown + i], h = std::clamp(t / 33.3f, .02f, 1.f) * graph.Height;
        p.Rect({graph.X + float(i) * 2, graph.Y + graph.Height - h, 1.6f, h}, t < 17.5f ? glm::vec4(.04f, .45f, .38f, 1) : t < 34 ? glm::vec4(.75f, .42f, .04f, 1) : glm::vec4(.75f, .08f, .06f, 1));
    }
    p.Rect({graph.X, graph.Y + graph.Height * .5f, graph.Width, 1}, {1, 1, 1, .09f});
    float y = r.Y + 72;
    const auto row = [&](const std::string& name, const char* value, float indent, glm::vec4 color) {
        p.TextIn({r.X + 10 + indent, y, r.Width - 90 - indent, 16}, name, Font(11.5f), color);
        p.TextIn({r.X + r.Width - 90, y, 80, 16}, value, Font(11.5f), color, 2);
        y += 16;
    };
    size_t rows = 0;
    for (const auto& s : profiler.Stats()) {
        if (++rows > 18) break;
        std::snprintf(text, sizeof text, "%.2f ms", s.Average);
        row(s.Calls > 1 ? std::string(s.Name) + " x" + std::to_string(s.Calls) : s.Name, text, float(s.Depth) * 10, {.62f, .67f, .75f, 1});
    }
    for (const auto& [name, value] : profiler.Counters()) {
        std::snprintf(text, sizeof text, value == std::floor(value) ? "%.0f" : "%.2f", value);
        row(name, text, 0, {.3f, .6f, .56f, 1});
    }
    // Ten updates a second are readable and leave the interface idle in between.
    RequestRepaint(.1);
}
}

struct FConsoleWindow::Data {
    FSlateApplication& application;
    UserWidget root;
    SConsoleView* view = new SConsoleView;
    SConsoleInput* input = new SConsoleInput;
    CanvasPanelSlot *viewSlot, *inputSlot;
    uint64_t revision = UINT64_MAX;
    bool closeRequested = false;
    explicit Data(FSlateApplication& a) : application(a), viewSlot(root.AddChildToCanvas(view)), inputSlot(root.AddChildToCanvas(input)) {
        root.VisibilityState = Visibility::SelfHitTestInvisible;
        input->view = view;
        input->close = [this] { closeRequested = true; };
        input->HintText = "Command. Tab completes, Up and Down show earlier lines, help lists everything";
        input->BackgroundColor = {.02f, .026f, .036f, 1};
        input->ForegroundColor = {.85f, .88f, .93f, 1};
        inputSlot->SetAnchors({0, 0, 1, 0});
    }
};
FConsoleWindow::FConsoleWindow(FSlateApplication& application) : data(std::make_unique<Data>(application)) {
    RegisterWidgetPainter(typeid(SConsoleView), PaintConsole);
}
FConsoleWindow::~FConsoleWindow() = default;
bool FConsoleWindow::IsOpen() const { return data->root.IsInViewport(); }
void FConsoleWindow::SetOpen(bool open) {
    if (open == IsOpen()) return;
    if (open) {
        data->viewSlot->SetAnchors({0, 0, 1, Height});
        data->viewSlot->LayoutData.Offsets = {0, 0, 0, 0};
        data->inputSlot->SetAnchors({0, Height, 1, Height});
        data->inputSlot->LayoutData.Offsets = {10, -31, 10, 25};
        data->revision = UINT64_MAX;
        data->root.bToolPage = true;
        data->root.AddToViewport(10000);
        data->application.SetFocus(data->input);
    } else {
        data->input->opening = false;
        data->application.ClearFocus();
        data->root.RemoveFromParent();
    }
    data->application.Invalidate();
}
bool FConsoleWindow::OnKey(const FKeyEvent& event) {
    // The field closes the window itself, because it receives the key while it has the focus.
    if (event.Key != VK_OEM_3 || event.Ctrl || event.Alt || event.Repeat || IsOpen()) return false;
    SetOpen(true);
    data->input->opening = true;
    return true;
}
void FConsoleWindow::Tick() {
    if (data->closeRequested) { data->closeRequested = false; SetOpen(false); }
    const auto revision = FConsole::Get().OutputRevision();
    if (!IsOpen() || revision == data->revision) return;
    data->revision = revision;
    data->view->lines = FConsole::Get().Output();
    data->application.Invalidate();
}

struct FConsoleView::Data {
    SConsoleView view;
    SConsoleInput input;
    std::string filter;
    uint64_t revision = UINT64_MAX;
    bool close = false;
};
FConsoleView::FConsoleView() : data(std::make_unique<Data>()) {
    RegisterWidgetPainter(typeid(SConsoleView), PaintConsole);
    data->view.embedded = true;
    data->input.view = &data->view;
    data->input.close = [this] { data->close = true; };
    data->input.HintText = "Command";
    data->input.BackgroundColor = {.02f, .026f, .036f, 1};
    data->input.ForegroundColor = {.85f, .88f, .93f, 1};
}
FConsoleView::~FConsoleView() = default;
Widget* FConsoleView::Output() const { return &data->view; }
Widget* FConsoleView::Input() const { return &data->input; }
void FConsoleView::SetFilter(const std::string& text) { if (data->filter != text) { data->filter = text; data->revision = UINT64_MAX; data->view.scroll = 0; } }
void FConsoleView::IgnoreNextKey() { data->input.opening = true; }
bool FConsoleView::ConsumeClose() { const bool result = data->close; data->close = false; return result; }
bool FConsoleView::Tick() {
    const auto revision = FConsole::Get().OutputRevision();
    if (revision == data->revision) return false;
    data->revision = revision;
    auto lines = FConsole::Get().Output();
    if (!data->filter.empty()) {
        const auto lower = [](std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; };
        const auto wanted = lower(data->filter);
        lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const auto& line) { return lower(line).find(wanted) == std::string::npos; }), lines.end());
    }
    data->view.lines = std::move(lines);
    return true;
}
std::unique_ptr<Widget> CreateProfilerView() {
    RegisterWidgetPainter(typeid(SProfilerView), PaintProfiler);
    auto view = std::make_unique<SProfilerView>();
    view->VisibilityState = Visibility::HitTestInvisible;
    return view;
}

struct FProfilerOverlay::Data {
    UserWidget root;
    CanvasPanelSlot* slot;
    Data() : slot(root.AddChildToCanvas(new SProfilerView)) {
        root.VisibilityState = Visibility::HitTestInvisible;
        slot->SetAnchors({1, 0, 1, 0});
        slot->SetAlignment({1, 0});
        slot->SetAutoSize(true);
        slot->SetPosition({-12, 48});
    }
};
FProfilerOverlay::FProfilerOverlay() : data(std::make_unique<Data>()) { RegisterWidgetPainter(typeid(SProfilerView), PaintProfiler); }
FProfilerOverlay::~FProfilerOverlay() = default;
bool FProfilerOverlay::IsVisible() const { return data->root.IsInViewport(); }
void FProfilerOverlay::SetVisible(bool visible) {
    if (visible == IsVisible()) return;
    data->root.bToolPage = true;
    if (visible) data->root.AddToViewport(8000);
    else data->root.RemoveFromParent();
}
void FProfilerOverlay::SetPosition(FVector2D offset) { data->slot->SetPosition({-offset.X, offset.Y}); }
}
