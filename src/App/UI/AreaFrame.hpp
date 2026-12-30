#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief One area: a header with the editor type and the page of the editor below it. */
BppClass(Category="Studio")
class AreaFrame : public StudioWidget {
public:
    static constexpr float HeaderHeight = 28;
    BppProperty(BindWidget)
    BPP::Button* EditorButton = nullptr;
    BppProperty(BindWidget)
    BPP::Image* EditorIcon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* EditorName = nullptr;
    /** Header items of the editor are placed here. */
    BppProperty(BindWidget)
    BPP::SizeBox* HeaderHost = nullptr;
    /** Shows where a floating area can be grabbed. */
    BppProperty(BindWidget)
    BPP::Image* FloatGrip = nullptr;
    BppProperty(BindWidget)
    BPP::Button* MenuButton = nullptr;
    BppProperty(BindWidget)
    BPP::SizeBox* Body = nullptr;
    ~AreaFrame() override;

    BppFunction(Category="Areas", Tooltip="List of all editors")
    void OpenEditorMenu();
    BppFunction(Category="Areas", Tooltip="Split, join, swap and maximize")
    void OpenAreaMenu();

    int Id = 0;                 ///< ID of the area. Floating areas have negative numbers.
    bool Floating = false;
    /** @brief Create the page of an editor. The old one is moved to the list, because it may still be painted. */
    void SetEditor(const std::string& editor, std::vector<std::unique_ptr<BPP::Widget>>& old);
    const std::string& Editor() const { return editor; }
    StudioWidget* Page() const { return page.get(); }
    /** @brief Null for pages that do not derive from AreaPanel. */
    AreaPanel* Panel() const { return dynamic_cast<AreaPanel*>(page.get()); }
    void SetSize(FVector2D size);

    void NativeOnInitialized() override;
    void OnRefresh() override;
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
private:
    std::string editor;
    std::unique_ptr<StudioWidget> page;
    std::unique_ptr<BPP::TextBlock> missing;
    FVector2D size;
};
