#pragma once
#include "PWidget/Pannels.hpp"
#include <unordered_map>
#include <variant>

namespace BPP::Slate {
/** @brief Retained visual node. The owner supplies attributes and delegates. */
struct SWidget {
    using Binding=std::variant<Widget*,UserWidget*,WidgetSwitcher*,RetainerBox*,InvalidationBox*,
        Border*,GridPanel*,ScrollBox*,HorizontalBox*,CanvasPanel*,Button*,Image*,CheckBox*,
        ProgressBar*,Slider*,ComboBoxString*,EditableTextBox*,TextBlock*>;
    Widget* Source;
    Binding binding;
    uint32_t id;
    FRect geometry{};               ///< Painted rectangle in window pixels.
    FRect clip{};                   ///< Visible part of the window for this widget.
    FVector2D scale{1.f,1.f};       ///< Accumulated ScaleBox factor.
    uint64_t pass=0;                ///< Paint pass that last placed the widget. Older nodes are not visible.
    size_t parent=SIZE_MAX;
    std::vector<size_t> children;
    ArrangedPanel* arranged=nullptr;
    void* painter=nullptr;          ///< Resolved by Slate.dll on first use.
    bool painterResolved=false;
    template<class T> T* As() const {
        auto p=std::get_if<T*>(&binding);
        return p?*p:nullptr;
    }
    SWidget(Widget* w,uint32_t key):Source(w),binding(w),id(key){
        if((arranged=w->AsArrangedPanel()))return;
#define BIND_VISUAL(T) if(auto* p=dynamic_cast<T*>(w)){binding=p;return;}
        BIND_VISUAL(UserWidget) BIND_VISUAL(WidgetSwitcher) BIND_VISUAL(RetainerBox)
        BIND_VISUAL(InvalidationBox) BIND_VISUAL(Border) BIND_VISUAL(GridPanel)
        BIND_VISUAL(ScrollBox) BIND_VISUAL(HorizontalBox) BIND_VISUAL(CanvasPanel)
        BIND_VISUAL(Button) BIND_VISUAL(Image) BIND_VISUAL(CheckBox) BIND_VISUAL(ProgressBar)
        BIND_VISUAL(Slider) BIND_VISUAL(ComboBoxString) BIND_VISUAL(EditableTextBox) BIND_VISUAL(TextBlock)
#undef BIND_VISUAL
    }
};

/** @brief Compile the paint and input hierarchy once per viewport attachment. */
struct SLayer {
    int32_t ZOrder;
    /** Page of the running game. It fills the 3D view instead of the window. */
    bool Game=false;
    std::vector<SWidget> nodes;
    std::vector<size_t> roots;
    explicit SLayer(const HudDraw& hud,UserWidget* owner=nullptr,int32_t z=0):ZOrder(z){
        std::unordered_map<Widget*,uint32_t> ids;
        for(size_t i=0;i<hud.allWidgets.size()&&i<hud.widgetIds.size();++i)
            ids.emplace(hud.allWidgets[i].get(),hud.widgetIds[i]);
        nodes.reserve(hud.allWidgets.size()+1);
        std::unordered_map<Widget*,size_t> seen;
        auto append=[&](Widget* w,std::vector<size_t>& list){
            if(!w||!seen.emplace(w,nodes.size()).second)return;
            list.push_back(nodes.size());
            auto it=ids.find(w);
            nodes.emplace_back(w,it==ids.end()?0:it->second);
        };
        if(owner)append(owner,roots);
        else for(auto* root:hud.rootWidgets)append(root,roots);
        for(size_t i=0;i<nodes.size();++i){
            auto* p=dynamic_cast<Panel*>(nodes[i].Source);
            if(!p)continue;
            std::vector<size_t> children;
            auto* u=nodes[i].As<UserWidget>();
            if(u&&!u->Content.rootWidgets.empty()){
                for(auto* root:u->Content.rootWidgets)append(root,children);
            }else for(int j=0;j<p->GetChildrenCount();++j)append(p->GetChildAt(j),children);
            for(auto child:children)nodes[child].parent=i;
            nodes[i].children=std::move(children);
        }
    }
};
} // namespace BPP::Slate