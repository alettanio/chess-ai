#pragma once
/*
 * Declarative widget construction, the counterpart of SNew and SAssignNew in Unreal Slate.
 *
 *     auto page = SNew<VerticalBox>()
 *         .Child(SNew<TextBlock>().Set(&TextBlock::Text, "Name"), [](BoxSlot& slot) { slot.SetPadding({4, 4, 4, 4}); })
 *         .Child(SNew<Button>().Assign(save).Style("Button.Primary").On(EHudEventSlot::OnClicked, [] { Save(); })
 *                    .Child(SNew<TextBlock>().Set(&TextBlock::Text, "Save")));
 *     canvas->AddChildToCanvas(page.Take());
 *
 * A widget that is never attached is deleted with its description, so an early return leaks nothing.
 */
#include "PWidget/Widgets.hpp"
#include "Slate/Style.hpp"
#include <memory>
#include <type_traits>
#include <utility>

namespace BPP::Slate {
template<class T> class TWidgetDecl {
public:
    TWidgetDecl() : widget(std::make_unique<T>()) {}
    /** @brief Set a public member. */
    template<class Owner, class Value, class Given> TWidgetDecl Set(Value Owner::* member, Given&& value) && {
        static_assert(std::is_base_of_v<Owner, T>, "The widget has no such member");
        widget.get()->*member = std::forward<Given>(value);
        return std::move(*this);
    }
    TWidgetDecl Style(const std::string& name) && { FSlateStyleSet::Get().Apply(*widget, name); return std::move(*this); }
    TWidgetDecl ToolTip(std::string text) && { widget->ToolTipText = std::move(text); return std::move(*this); }
    TWidgetDecl Visibility(BPP::Visibility value) && { widget->VisibilityState = value; return std::move(*this); }
    /** @brief Call a function on an event of the widget. */
    template<class F> TWidgetDecl On(EHudEventSlot event, F&& run) && {
        if (auto* delegate = widget->FindEvent(event)) delegate->Add(std::forward<F>(run));
        return std::move(*this);
    }
    /** @brief Keep a pointer to the widget (SAssignNew). */
    TWidgetDecl Assign(T*& out) && { out = widget.get(); return std::move(*this); }
    /** @brief Change anything else in place. */
    template<class F> TWidgetDecl With(F&& change) && { change(*widget); return std::move(*this); }
    /** @brief Add a child and set up its slot. */
    template<class C, class F> TWidgetDecl Child(TWidgetDecl<C> child, F&& setup) && {
        static_assert(std::is_base_of_v<Panel, T>, "Only panels have children");
        auto* content = child.Get();
        using Slot = std::remove_pointer_t<decltype(AddTo(*widget, content))>;
        static_assert(std::is_invocable_v<F, Slot&>, "The slot function takes the slot type of this panel");
        // A full or unsuitable panel refuses the child, which is then deleted here.
        if (auto* slot = AddTo(*widget, content)) { child.Take(); setup(*slot); }
        return std::move(*this);
    }
    template<class C> TWidgetDecl Child(TWidgetDecl<C> child) && { return std::move(*this).Child(std::move(child), [](PanelSlot&) {}); }
    /** @brief One child per element, for example rows of a list. */
    template<class Range, class F> TWidgetDecl ForEach(Range&& range, F&& make) && {
        for (auto&& item : range) if (auto child = make(item); AddTo(*widget, child.Get())) child.Take();
        return std::move(*this);
    }
    T* Get() const { return widget.get(); }
    /** @brief Give up ownership, for AddChild and similar functions. */
    T* Take() { return widget.release(); }
    std::unique_ptr<T> TakeUnique() { return std::move(widget); }
private:
    template<class P> static auto* AddTo(P& panel, Widget* child) {
        if constexpr (std::is_base_of_v<CanvasPanel, P>) return panel.AddChildToCanvas(child);
        else return panel.AddChild(child);
    }
    std::unique_ptr<T> widget;
};
template<class T> TWidgetDecl<T> SNew() { return {}; }
/** @brief Text is by far the most frequent leaf. */
inline TWidgetDecl<TextBlock> SText(std::string text, float size = 12.0f, FLinearColor color = {0.8f, 0.84f, 0.9f, 1.0f}) {
    return SNew<TextBlock>().With([&](TextBlock& block) { block.Text = std::move(text); block.Font.Size = size; block.ColorAndOpacity = color; });
}
}
