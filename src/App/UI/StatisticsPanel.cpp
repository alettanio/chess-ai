#include "App/UI/StatisticsPanel.hpp"
#include "Slate/DevTools.hpp"
using namespace BPP;

StatisticsPanel::~StatisticsPanel() { if (Scroll) Scroll->ClearChildren(); }
void StatisticsPanel::NativeOnInitialized() {
    view = Slate::CreateProfilerView();
    Scroll->AddChild(view.get());
}
