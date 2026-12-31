#include "App/UI/ConsolePanel.hpp"
#include "App/Areas.hpp"
#include "Core/Systems/Console.hpp"
using namespace BPP;

ConsolePanel::~ConsolePanel() {
    if (OutputHost) OutputHost->ClearChildren();
    if (InputHost) InputHost->ClearChildren();
}
void ConsolePanel::NativeOnInitialized() {
    console = std::make_unique<Slate::FConsoleView>();
    OutputHost->AddChild(console->Output());
    InputHost->AddChild(console->Input());
}
void ConsolePanel::NativeTick(float) {
    if (console->Tick()) Studio().dirty = true;
    if (console->ConsumeClose()) Studio().Areas().SetFocus(nullptr);
}
void ConsolePanel::FilterChanged(std::string text) { console->SetFilter(text); }
void ConsolePanel::Clear() { FConsole::Get().ClearOutput(); }
void ConsolePanel::Focus() { Studio().Areas().SetFocus(console->Input()); }
void ConsolePanel::FocusFromKey() { Focus(); console->IgnoreNextKey(); }
