#pragma once
/*
 * Surface with nodes and connections, used by the material editor and the state machines of animations. It shows what its owner
 * describes and reports what a person does. The owner changes its data and describes it again.
 */
#include "PWidget/Widgets.hpp"
#include "PWidget/Pannels.hpp"
#include <functional>
#include <set>

struct FPinView { std::string Name; BPP::FLinearColor Color; bool Connected = false; std::string Value; };
struct FNodeView {
    uint32_t Id = 0;
    std::string Title, Subtitle, Error;
    BPP::FLinearColor Color;
    FVector2D Place;
    std::vector<FPinView> Inputs, Outputs;
    uint32_t Texture = UINT32_MAX;              ///< Small picture below the title.
    bool Free = false;                          ///< Connections begin and end anywhere at its border, as in a state machine.
    bool Active = false;                        ///< Bright border, for example the present state.
};
struct FLinkView { uint32_t From = 0; int Output = 0; uint32_t To = 0; int Input = 0; BPP::FLinearColor Color; bool Arrow = false; std::string Label; };

class NodeCanvas final : public BPP::Widget {
public:
    NodeCanvas();
    std::vector<FNodeView> Nodes;
    std::vector<FLinkView> Links;
    std::set<uint32_t> Selected;
    int SelectedLink = -1;
    std::string Hint;                           ///< Shown while there are no nodes.

    // ---- What the owner wants to know ----
    std::function<void()> OnSelected;
    /** After nodes were moved. The places in Nodes are new. */
    std::function<void(const std::vector<uint32_t>&)> OnMoved;
    std::function<void(uint32_t from, int output, uint32_t to, int input)> OnConnect;
    std::function<void(const FLinkView&)> OnDisconnect;
    std::function<void(const std::vector<uint32_t>&)> OnDelete;
    std::function<void(uint32_t)> OnOpen;
    /** Right click or a connection that ends in empty space. from is 0 without a connection. */
    std::function<void(FVector2D place, uint32_t from, int pin, bool fromOutput)> OnMenu;
    std::function<void(const std::string& command)> OnCommand;  ///< Copy, Paste, Duplicate, Undo, Redo, Save.

    void Frame();                               ///< Show all nodes.
    FVector2D ToGraph(FVector2D window) const;
    /** @brief Middle of a pin in window pixels, for tests. */
    FVector2D PinPlace(uint32_t node, int pin, bool output) const;
    FRect NodeRect(const FNodeView& node) const;
    float Zoom = 1;
    FVector2D Pan{40, 40};

    bool IsInteractive() const override { return true; }
    bool SupportsKeyboardFocus() const override { return true; }
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseWheel(const BPP::FPointerEvent& event) override;
    BPP::FReply OnKeyDown(const BPP::FKeyEvent& event) override;
    FVector2D ComputeDesiredSize() const override { return {200, 200}; }

    // Used by the painter.
    FRect area;
    struct FHit { uint32_t node = 0; int pin = -1; bool output = false; };
    FHit Find(FVector2D window) const;
    int FindLink(FVector2D window) const;
    enum class EDrag { None, Pan, Move, Link, Box } drag = EDrag::None;
    FHit grabbed;
    FVector2D mouse, start, last;
    bool moved = false, wantsFrame = true;
private:
    std::vector<std::pair<uint32_t, FVector2D>> before;
};
