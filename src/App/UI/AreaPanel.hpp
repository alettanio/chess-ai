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
};
