#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/**
 * @brief Page that fills an area, see EditorTypes().
 * Pages deriving only from StudioWidget work as well. They have an empty header.
 */
BppClass(Category="Studio")
class AreaPanel : public StudioWidget {
public:
    /** Moves to the header of the area, beside the button that chooses the editor. */
    BppProperty(BindWidgetOptional)
    BPP::HorizontalBox* HeaderItems = nullptr;
    /** @brief The place below the header has a new size. */
    virtual void OnAreaResized(FVector2D) {}
    /** @brief Someone asked for this editor, for example to type a command. */
    virtual void Focus() {}
    /** @brief Call it in NativeTick after widgets were added or removed. */
    void RebuildPage() {
        // The page on top owns the list of everything that is painted.
        for (const auto* layer : BPP::Viewport::Get().Draw().slateLayers) for (const auto& node : layer->nodes) if (node.Source == this) {
            if (auto* page = layer->roots.empty() ? nullptr : dynamic_cast<BPP::UserWidget*>(layer->nodes[layer->roots[0]].Source)) page->RebuildTree();
            Studio().dirty = true;
            return;
        }
    }
};
