/**
 * @brief Runs the edited interface with real widgets and input.
 * Controls work as in the game. Functions of the game are not present in the editor, so a call is
 * shown at the bottom; functions declared with Opens="..." switch to the window they open.
 */
class PreviewSession {
public:
    PreviewSession(EditorState& editor, HWND window) : editor(editor) {
        auto records = editor.DocumentRecords();
        const auto bindings = [&] {
            std::vector<std::pair<uint32_t, BPP::FHudEventBinding>> all;
            for (auto& record : records) { for (auto& event : record.Events) all.emplace_back(record.WidgetId, event); record.Events.clear(); }
            return all;
        }();
        live = editor.DesignTree(records);
        for (size_t i = 0; i < live->Content.allWidgets.size(); ++i) widgets[live->Content.widgetIds[i]] = live->Content.allWidgets[i].get();
        for (const auto& [id, binding] : bindings) {
            auto* widget = widgets.at(id);
            auto* event = widget->FindEvent(binding.EventSlot);
            if (!event) continue;
            event->Add([this, &editor, widget, binding = binding] {
                std::string text = std::string(BPP::EventSlotName(binding.EventSlot)) + "  ->  " + EditorState::CallText(binding);
                if (EditorState::EventHasValue(binding.EventSlot)) text += "   value: " + widget->EventValue(binding.EventSlot).AsString();
                Report(text);
                if (const auto target = editor.Destination(binding); target != UINT32_MAX) Open(target);
            });
        }
        // Instances of a template keep what they do in their variables, see src/App/UI/Templates.hpp.
        for (auto& widget : live->Content.allWidgets) if (auto* part = dynamic_cast<BPP::UserWidget*>(widget.get())) {
            auto* press = part->GetWidget<BPP::Button>("Press");
            const auto* action = part->GetWidget<BPP::TextBlock>("Action");
            const auto* menu = part->GetWidget<BPP::TextBlock>("Submenu");
            if (!press || !action) continue;
            const auto text = action->Text;
            const auto dot = text.find('.'), end = std::min(text.find('('), text.size());
            BPP::FHudEventBinding binding;
            if (dot != std::string::npos && dot < end) binding = {BPP::EHudEventSlot::OnClicked, text.substr(0, dot), text.substr(dot + 1, end - dot - 1)};
            const auto submenu = menu && !menu->Text.empty() ? editor.FindPage(menu->Text) : UINT32_MAX;
            press->OnClicked.Add([this, &editor, binding, submenu, text, name = menu ? menu->Text : std::string()] {
                Report("OnClicked  ->  " + (text.empty() ? "menu " + name : text));
                if (submenu != UINT32_MAX) Open(submenu);
                else if (binding.IsBound()) if (const auto target = editor.Destination(binding); target != UINT32_MAX) Open(target);
            });
        }
        shown.insert(0u);
        Open(editor.page);
        live->AddToViewport(view, 0);

        chrome = std::make_unique<BPP::UserWidget>();
        std::vector<BPP::FHudSaveRecord> frame(4);
        frame[0].WidgetId = 1; frame[0].TypeMarker = 1; frame[0].VisibilityState = BPP::Visibility::SelfHitTestInvisible;
        frame[1].WidgetId = 2; frame[1].ParentId = 1; frame[1].TypeMarker = 7; frame[1].AnchorMin = {0, 1}; frame[1].AnchorMax = {1, 1};
        frame[1].Offsets = {0, -26, 0, 26}; frame[1].Color = UiCol(22, 25, 32, 0.95f); frame[1].VisibilityState = BPP::Visibility::HitTestInvisible;
        frame[2].WidgetId = 3; frame[2].ParentId = 1; frame[2].TypeMarker = 6; frame[2].AnchorMin = {0, 1}; frame[2].AnchorMax = {1, 1};
        frame[2].Offsets = {10, -21, 120, 20}; frame[2].FontSize = 12.5f; frame[2].Color = UiCol(228, 234, 244); frame[2].VisibilityState = BPP::Visibility::HitTestInvisible;
        frame[3].WidgetId = 4; frame[3].ParentId = 1; frame[3].TypeMarker = 34; frame[3].AnchorMin = frame[3].AnchorMax = {1, 1};
        frame[3].Offsets = {-112, -23, 104, 20}; frame[3].Props = {{"Text", BppValue("Exit preview")}, {"FontSize", BppValue(12.5f)}};
        chrome = BPP::CreateWidget(frame);
        status = static_cast<BPP::TextBlock*>(chrome->Content.allWidgets[2].get());
        chrome->Content.allWidgets[3]->FindEvent(BPP::EHudEventSlot::OnClicked)->Add([this] { finished = true; });
        chrome->AddToViewport(view, 1000);
        Report("Interactive preview. Esc closes it.");
        slate = std::make_unique<BPP::Slate::FSlateApplication>(view, window);
    }
    ~PreviewSession() {
        // Input keeps widget pointers, so it is released before the widgets.
        slate.reset();
        chrome->RemoveFromParent();
        live->RemoveFromParent();
    }
    /** @brief Advance one frame. Returns true when the picture changed. */
    bool Tick() {
        slate->Tick();
        if (WasInputKeyJustPressed(EKeys::Escape) && !slate->WantsKeyboard()) finished = true;
        return slate->ConsumeRepaint();
    }
    BPP::HudDraw& Draw() { return view.Draw(); }
    BPP::Slate::FSlateApplication& Input() { return *slate; }
    bool IsFinished() const { return finished; }
    const std::string& LastCall() const { return status->GetText(); }
    BPP::Widget* Find(uint32_t id) const { const auto it = widgets.find(id); return it == widgets.end() ? nullptr : it->second; }
private:
    BPP::Viewport view;
    std::unique_ptr<BPP::UserWidget> live, chrome;
    std::unique_ptr<BPP::Slate::FSlateApplication> slate;
    std::unordered_map<uint32_t, BPP::Widget*> widgets;
    EditorState& editor;
    std::set<unsigned> shown;
    BPP::TextBlock* status = nullptr;
    bool finished = false;

    void Report(const std::string& text) {
        status->SetText(text);
        if (slate) slate->Invalidate();
    }
    /** @brief The first page stays below the others. Opening a page again closes it. */
    void Open(unsigned target) {
        const bool close = target && shown.count(target) != 0;
        shown = {0u};
        if (target && !close) shown.insert(target);
        for (unsigned i = 0; i < editor.pages.size(); ++i)
            widgets.at(editor.pages[i].RootId)->VisibilityState = shown.count(i) ? BPP::Visibility::SelfHitTestInvisible : BPP::Visibility::Collapsed;
        if (slate) slate->Invalidate();
    }
};
