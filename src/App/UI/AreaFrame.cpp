#include "App/UI/AreaFrame.hpp"
#include "App/Areas.hpp"
#include "App/UI/Colors.hpp"
using namespace BPP;

AreaFrame::~AreaFrame() {
    RemoveFromParent();
    if (HeaderHost) HeaderHost->ClearChildren();
    if (Body) Body->ClearChildren();
}
void AreaFrame::NativeOnInitialized() { ColorAndOpacity = ForegroundColor = {1, 1, 1, 1}; }
void AreaFrame::OpenEditorMenu() { Studio().Areas().OpenEditorMenu(Id); }
void AreaFrame::OpenAreaMenu() { Studio().Areas().OpenAreaMenu(Id); }

void AreaFrame::SetEditor(const std::string& next, std::vector<std::unique_ptr<Widget>>& old) {
    if (editor == next) return;
    editor = next;
    HeaderHost->ClearChildren();
    Body->ClearChildren();
    if (page) old.push_back(std::move(page));
    if (missing) old.push_back(std::move(missing));
    const auto* type = FindEditorType(editor);
    if (!type) return;
    EditorIcon->Icon = type->Icon;
    EditorName->Text = type->Label;
    auto created = CreateWidget<StudioWidget>(std::string(type->PageClass));
    if (!created || !created->MissingWidgets.empty()) {
        missing = std::make_unique<TextBlock>();
        missing->Text = "  The page " + std::string(type->PageClass) + " is missing or incomplete. See bpp-engine.log";
        missing->ColorAndOpacity = Colors::Danger;
        missing->VisibilityState = Visibility::HitTestInvisible;
        Body->AddChild(missing.get());
        return;
    }
    page = std::move(created);
    // The page of the window has its own tint already.
    page->ColorAndOpacity = page->ForegroundColor = {1, 1, 1, 1};
    auto* slot = Body->AddChild(page.get());
    if (!dynamic_cast<AreaPanel*>(page.get())) slot->SetPadding({6, 4, 4, 4});
    // In HudEditor the header is the first row of the page. Here it stands beside the editor button.
    if (auto* panel = Panel(); panel && panel->HeaderItems) HeaderHost->AddChild(panel->HeaderItems);
    if (size.X > 0) { const auto now = size; size = {}; SetSize(now); }
}
void AreaFrame::SetSize(FVector2D next) {
    if (next.X == size.X && next.Y == size.Y) return;
    size = next;
    if (auto* panel = Panel()) panel->OnAreaResized({size.X, std::max(0.f, size.Y - HeaderHeight)});
    // Header items need the space of a narrow area.
    const auto* panel = Panel();
    SetShown(EditorName, !panel || !panel->HeaderItems || size.X >= 560);
    if (EditorName->VisibilityState == Visibility::Visible) EditorName->VisibilityState = Visibility::HitTestInvisible;
}
void AreaFrame::OnRefresh() {
    FloatGrip->VisibilityState = Floating ? Visibility::HitTestInvisible : Visibility::Collapsed;
    if (!page) return;
    page->RefreshCommands();
    page->OnRefresh();
}
FReply AreaFrame::OnMouseButtonDown(const FPointerEvent& event) {
    // Clicks on free space of the page are used up, so the scene never reacts to them.
    if (event.Local().Y > HeaderHeight) return event.Button == 0 && editor != ViewportEditor ? FReply::Handled() : FReply::Unhandled();
    if (event.Button == 1) { Studio().Areas().OpenAreaMenu(Id, true); return FReply::Handled(); }
    if (event.Button != 0) return FReply::Unhandled();
    if (event.ClickCount == 2) { Studio().Areas().Maximize(Id); return FReply::Handled(); }
    if (!Floating || !Studio().Areas().BeginFloatingMove(Id, event.Position)) return FReply::Handled();
    return FReply::Handled().CaptureMouse();
}
FReply AreaFrame::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed) return FReply::Unhandled();
    Studio().Areas().DragTo(event.Position);
    return FReply::Handled();
}
FReply AreaFrame::OnMouseButtonUp(const FPointerEvent&) { Studio().Areas().EndDrag(); return FReply::Handled(); }
