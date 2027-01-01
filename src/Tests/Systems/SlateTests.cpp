// Animations, styles, builders, commands, notifications and the console window without a GPU.
#include "Check.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Slate/Animation.hpp"
#include "Slate/Application.hpp"
#include "Slate/Commands.hpp"
#include "Slate/Declarative.hpp"
#include "Slate/DevTools.hpp"
#include "Slate/Notifications.hpp"
#include "Slate/Painter.hpp"
using namespace BPP;
using namespace BPP::Slate;

namespace {
void NoText(const std::string&, const FSlateFontInfo&, glm::vec2, glm::vec4, std::vector<Vertex_hud>&, std::vector<uint16_t>&, void*) {}
void Paint() { BuildHudGeometry(Viewport::Get().Draw(), {1280, 720}, NoText, nullptr, nullptr); ClearCpuBuffers(); }

void Curves() {
    for (int e = 0; e < int(EEasing::Count); ++e) {
        CHECK_NEAR(Ease(EEasing(e), 0), 0, 1e-3);
        CHECK_NEAR(Ease(EEasing(e), 1), 1, 1e-3);
        CHECK(FindEasing(EasingName(EEasing(e))) == EEasing(e));
    }
    FCurve curve;
    curve.AddKey(1, 10).AddKey(0, 0).AddKey(2, 10).AddKey(3, 5, ECurveInterpolation::Linear).AddKey(4, 0);
    CHECK(curve.Keys().front().Time == 0 && curve.Duration() == 4);
    CHECK_NEAR(curve.Evaluate(1), 10, 1e-4);
    CHECK_NEAR(curve.Evaluate(3.5f), 2.5, 1e-4);
    bool inside = true;
    for (float t = 0; t < 4; t += .01f) inside &= curve.Evaluate(t) >= -1e-3f && curve.Evaluate(t) <= 10.001f;
    CHECK(inside);
    FSpring spring;
    spring.Target = 1;
    int steps = 0;
    while (spring.Tick(1.f / 60) && steps < 1000) ++steps;
    CHECK(spring.Value == 1 && steps > 5 && steps < 60);
    FSpring slow{0, 0, 1};
    slow.Tick(5);
    CHECK_NEAR(slow.Value, 1, 1e-3);
}
void Animations() {
    auto& animator = FWidgetAnimator::Get();
    ProgressBar bar;
    TextBlock text;
    bool finished = false;
    FPlayOptions options;
    options.OnFinished = [&] { finished = true; };
    const auto fade = animator.Play(FWidgetAnimation::FadeIn(.2f), text, options);
    CHECK(text.RenderOpacity == 0 && animator.IsPlaying(fade));
    animator.Tick(.1f);
    CHECK(text.RenderOpacity > .5f && text.RenderOpacity < 1 && !finished);
    animator.Tick(.2f);
    CHECK(text.RenderOpacity == 1 && finished && !animator.IsPlaying(fade));

    // Properties of the class table, including colors with four curves.
    FWidgetAnimation custom;
    custom.Add("Percent", {0}, {1}, 1, EEasing::Linear).Add("NoSuchProperty", {0}, {1}, 1);
    options = {};
    options.Loops = 0;
    options.Mode = EPlayMode::PingPong;
    const auto loop = animator.Play(custom, bar, options);
    animator.Tick(.75f);
    CHECK(FPropertyBinding::Create(bar, "Percent") && !FPropertyBinding::Create(bar, "Nothing"));
    const float up = FPropertyBinding::Create(bar, "Percent")->Get()[0];
    animator.Tick(.5f);
    const float down = FPropertyBinding::Create(bar, "Percent")->Get()[0];
    CHECK_NEAR(up, .75, 1e-3);
    CHECK_NEAR(down, .75, 1e-3);
    CHECK(animator.IsPlaying(loop));
    FWidgetAnimation color;
    color.Add("ColorAndOpacity", {0, 0, 0, 1}, {1, .5f, .25f, 1}, 1, EEasing::Linear);
    animator.Play(color, text);
    animator.Tick(.5f);
    CHECK_NEAR(text.ColorAndOpacity.G, .25, 1e-2);
    // A new animation of the same property replaces the old one.
    options = {};
    options.RestoreState = true;
    animator.Play(FWidgetAnimation::Shake(), text, options);
    animator.Play(FWidgetAnimation::SlideIn({50, 0}, .1f), text);
    animator.Tick(.2f);
    CHECK(text.RenderTransform.Translation.X == 0);
    animator.StopAll(&bar);
    animator.StopAll(&text);
    animator.Tick(1);
    CHECK(animator.Num() == 0);

    FWidgetAnimation copy;
    std::string error;
    CHECK(FWidgetAnimation::FromJson(FWidgetAnimation::PopIn().ToJson(), copy, &error));
    CHECK(copy.Tracks.size() == 2 && copy.Tracks[1].Curves.size() == 2 && copy.Duration() == FWidgetAnimation::PopIn().Duration());
    CHECK(copy.ToJson().ToString() == FWidgetAnimation::PopIn().ToJson().ToString());
    FJson broken;
    CHECK(FJson::Parse(R"({"tracks":[{"property":"Angle","curves":[[{"time":-1,"value":2}]]}]})", broken) && !FWidgetAnimation::FromJson(broken, copy));
}
void Styles() {
    FLinearColor color;
    CHECK(ParseHexColor("#FF8000", color) && color.R == 1 && color.B == 0 && FormatHexColor(color) == "#FF8000");
    CHECK(ParseHexColor("#0f0", color) && color.G == 1 && !ParseHexColor("red", color) && !ParseHexColor("#12", color));
    auto& styles = FSlateStyleSet::Get();
    FJson json;
    std::string error;
    CHECK(FJson::Parse(R"({"colors":{"accent":"#2FB8A6"},"styles":{
        "Button":{"BackgroundColor":"#2A313B","CornerRadius":7},
        "Button.Primary":{"inherit":"Button","BackgroundColor":"$accent"}}})", json, &error));
    CHECK(styles.FromJson(json, &error));
    Button button;
    CHECK(styles.Apply(button, "Button.Primary") == 2);
    CHECK(button.CornerRadius == 7 && FormatHexColor(button.BackgroundColor) == "#2FB8A6");
    CHECK(styles.Apply(button, "Unknown") == 0);
    // An error keeps the styles that were loaded before.
    for (const char* bad : {R"({"styles":{"A":{"inherit":"B"},"B":{"inherit":"A"}}})", R"({"styles":{"A":{"X":"$none"}}})", R"({"colors":{"a":"blue"}})"})
        CHECK(FJson::Parse(bad, json) && !styles.FromJson(json, &error) && !error.empty() && styles.Has("Button.Primary"));
}
void Builders() {
    Button* save = nullptr;
    int clicks = 0;
    auto page = SNew<VerticalBox>()
        .Child(SText("Name"), [](BoxSlot& slot) { slot.SetPadding({4, 4, 4, 4}); })
        .Child(SNew<Button>().Assign(save).Style("Button.Primary").ToolTip("Saves").On(EHudEventSlot::OnClicked, [&] { ++clicks; }).Child(SText("Save")))
        .ForEach(std::vector<std::string>{"a", "b", "c"}, [](const std::string& name) { return SText(name); });
    CHECK(page.Get()->GetChildrenCount() == 5 && save && save->CornerRadius == 7 && save->GetChildrenCount() == 1);
    CHECK(static_cast<BoxSlot*>(page.Get()->GetChildAt(0)->Slot)->Padding.Left == 4);
    save->OnClicked.Broadcast();
    CHECK(clicks == 1);

    // The same page inside a viewport receives real mouse input.
    UserWidget root;
    auto* slot = root.AddChildToCanvas(page.Take());
    slot->SetPosition({100, 100});
    slot->SetSize({200, 300});
    root.AddToViewport(1);
    FSlateApplication application;
    application.PollKeyboard = false;
    Paint();
    const FVector2D at{200, 145};
    application.OnMouseMove(at);
    CHECK(application.OnMouseDown(at) && application.OnMouseUp(at) && clicks == 2);
    CHECK(!application.OnMouseDown({900, 600}));
}
void Commands() {
    const auto chord = FKeyChord::Parse("ctrl+Shift+s");
    CHECK(chord.Key == 'S' && chord.Ctrl && chord.Shift && !chord.Alt && chord.ToString() == "Ctrl+Shift+S");
    CHECK(FKeyChord::Parse("F12").Key == VK_F12 && FKeyChord::Parse("Alt+PageUp").ToString() == "Alt+PageUp");
    CHECK(FKeyChord::Parse("Ctrl").Key == VK_CONTROL && !FKeyChord::Parse("Ctrl+Shift").IsValid() && !FKeyChord::Parse("Ctrl+A+B").IsValid() && !FKeyChord::Parse("F99").IsValid());
    FUICommandList list;
    int saved = 0, opened = 0;
    bool allowed = false;
    FUICommand save;
    save.Name = "Scene.Save"; save.Label = "Save scene"; save.Chord = FKeyChord::Parse("Ctrl+S");
    save.Execute = [&] { ++saved; };
    save.CanExecute = [&] { return allowed; };
    list.Map(save);
    FUICommand open;
    open.Name = "Scene.Open"; open.Label = "Open scene"; open.Chord = FKeyChord::Parse("Ctrl+O");
    open.Execute = [&] { ++opened; };
    list.Map(open);
    FKeyEvent key;
    key.Key = 'S'; key.Ctrl = true;
    CHECK(!list.ProcessKey(key) && !saved);
    allowed = true;
    CHECK(list.ProcessKey(key) && saved == 1);
    key.Repeat = true;
    CHECK(list.ProcessKey(key) && saved == 1);
    key.Repeat = false; key.Shift = true;
    CHECK(!list.ProcessKey(key));
    CHECK(list.Search("open").size() == 1 && list.Search("scene").size() == 2);
    CHECK(list.Rebind("Scene.Open", FKeyChord::Parse("Ctrl+S")) == "Scene.Save");
    const auto json = list.SaveChords();
    FUICommandList other;
    other.LoadChords(json);
    other.Map(save);
    other.Map(open);
    key.Shift = false;
    CHECK(other.ProcessKey(key) && opened == 1 && saved == 1);
    list.AddToConsole();
    CHECK(FConsole::Get().Execute("Scene.Save") && saved == 2);
    for (const char* name : {"Scene.Save", "Scene.Open"}) FConsole::Get().RemoveCommand(name);
}
void Messages() {
    auto& manager = FNotificationManager::Get();
    FSlateApplication application;
    application.PollKeyboard = false;
    bool undone = false;
    FNotificationInfo info;
    info.Text = "Deleted"; info.ActionText = "Undo"; info.Duration = 0;
    info.Action = [&] { undone = true; };
    const auto first = manager.Add(info);
    const auto work = manager.Add("Import", ENotification::Progress);
    manager.Find(work)->Duration = 0;
    manager.SetProgress(work, .5f, "5 of 10");
    for (int i = 0; i < 120; ++i) manager.Tick(1.f / 60);
    CHECK(manager.Num() == 2 && manager.Find(work)->Progress == .5f);
    Paint();
    // The first message lies above the second one.
    const float right = 1280 - manager.Offset.X, bottom = 720 - manager.Offset.Y;
    const float second = FNotificationManager::Height(*manager.Sorted()[1].second);
    const FVector2D undo{right - FNotificationManager::Width + 50, bottom - second - 8 - 20};
    CHECK(application.OnMouseDown(undo) && undone);
    application.OnMouseUp(undo);
    manager.Complete(work, true, "Imported");
    for (int i = 0; i < 300; ++i) manager.Tick(1.f / 60);
    CHECK(manager.Num() == 0 && !manager.Find(first));
    for (int i = 0; i < 20; ++i) manager.Add("Many");
    for (int i = 0; i < 60; ++i) manager.Tick(1.f / 60);
    CHECK(manager.Num() == 6);
    for (int i = 0; i < 400; ++i) manager.Tick(1.f / 60);
    CHECK(manager.Num() == 0);
}
void Tools() {
    FSlateApplication application;
    application.PollKeyboard = false;
    TConsoleVariable<int> value("slate.TestValue", 1, "Value of the test");
    FConsoleWindow console(application);
    console.SetOpen(true);
    console.Tick();
    Paint();
    CHECK(console.IsOpen() && application.WantsKeyboard());
    const auto type = [&](const char* text) { for (; *text; ++text) application.OnCharacter(uint32_t(*text)); };
    const auto press = [&](uint32_t key) { FKeyEvent e; e.Key = key; application.OnKeyDown(e); };
    type("slate.te");
    press(VK_TAB);
    type("5");
    press(VK_RETURN);
    CHECK(*value == 5);
    CHECK(!FConsole::Get().History().empty() && FConsole::Get().History().back() == "slate.TestValue 5");
    CHECK(application.WantsKeyboard());
    press(VK_UP);
    press(VK_BACK);
    type("8");
    press(VK_RETURN);
    CHECK(*value == 8);
    console.Tick();
    Paint();
    press(VK_ESCAPE);
    console.Tick();
    CHECK(!console.IsOpen() && !application.WantsKeyboard());
    console.SetOpen(true);
    type("help`");
    console.Tick();
    CHECK(!console.IsOpen());
    // The opening key types its character into the new console, which must stay open.
    application.OnUnhandledKey = [&](const FKeyEvent& e) { return console.OnKey(e); };
    press(VK_OEM_3);
    type("`");
    console.Tick();
    CHECK(console.IsOpen());
    type("`");
    console.Tick();
    CHECK(!console.IsOpen());
    int unused = 0;
    application.OnUnhandledKey = [&](const FKeyEvent& e) { unused += e.Key == VK_F3; return e.Key == VK_F3; };
    press(VK_F3);
    CHECK(unused == 1);
    FProfiler::Get().SetEnabled(true);
    FProfilerOverlay overlay;
    overlay.SetVisible(true);
    for (int i = 0; i < 5; ++i) { FProfiler::Get().BeginFrame(); BPP_PROFILE_SCOPE("Test"); Paint(); }
    CHECK(overlay.IsVisible());
    overlay.SetVisible(false);
    FProfiler::Get().SetEnabled(false);
}
}
/** Everything of the program is larger or smaller. Clicks and texts follow, pages of a game do not. */
void Scale() {
    UserWidget page;
    page.bToolPage = true;
    Button button, large;
    button.Slot = nullptr;
    auto* slot = page.AddChildToCanvas(&button);
    slot->SetPosition({100, 50});
    slot->SetSize({200, 40});
    page.SetOwnsChildren(false);
    page.AddToViewport();
    FSlateApplication app;
    Paint();
    app.OnMouseMove({0, 0});
    int clicks = 0;
    button.OnClicked.Add([&] { ++clicks; });
    const auto click = [&](float x, float y) { app.OnMouseDown({x, y}); app.OnMouseUp({x, y}); };
    for (const float scale : {1.f, .75f, 1.5f}) {
        SetInterfaceScale(scale);
        Paint();
        const auto r = app.GeometryOf(&button);
        CHECK(std::abs(r.X - 100) < .01f && std::abs(r.Y - 50) < .01f && std::abs(r.Width - 200) < .01f && std::abs(r.Height - 40) < .01f);
        clicks = 0;
        click(110 * scale, 60 * scale);
        CHECK(clicks == 1);
        click(95 * scale, 60 * scale);
        click(305 * scale, 60 * scale);
        CHECK(clicks == 1);
    }
    // A page of the running game has the pixels of its picture.
    Viewport::Get().SetGameArea({400, 100, 600, 400});
    UserWidget game;
    game.SetOwnsChildren(false);
    auto* place = game.AddChildToCanvas(&large);
    place->SetPosition({10, 10});
    place->SetSize({50, 50});
    large.OnClicked.Add([&] { clicks += 10; });
    game.AddToViewport(5);
    SetInterfaceScale(.8f);
    Paint();
    clicks = 0;
    click(455, 155);
    CHECK(clicks == 10);
    click(465, 155);
    CHECK(clicks == 10);
    SetInterfaceScale(1);
    game.RemoveFromParent();
    page.RemoveFromParent();
    Viewport::Get().SetGameArea({});
}
int main() {
    std::cout << std::unitbuf;
    Curves();
    Animations();
    Styles();
    Builders();
    Commands();
    Messages();
    Tools();
    Scale();
    return Finish("Slate");
}
