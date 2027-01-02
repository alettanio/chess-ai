#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief File or folder in the content browser and in the texture window. */
BppClass(Category="Studio")
class ContentTile : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::SizeBox* Size = nullptr;
    BppProperty(BindWidget)
    BPP::Image* Icon = nullptr;
    BppProperty(BindWidget)
    BPP::Image* Picture = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Label = nullptr;

    void Setup(const StudioUI::Asset& asset, float size);
    BppFunction()
    void Open();
    void NativeOnInitialized() override;
    bool OnDragOver(const BPP::FDragDropOperation&, const BPP::FPointerEvent&) override;
    void OnDragLeave() override;
    bool OnDrop(const BPP::FDragDropOperation&, const BPP::FPointerEvent&) override;
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
private:
    std::filesystem::path path;
    bool folder = false;
    std::string hudClass;
    std::string script;         ///< Class name when the file is a script.
};
