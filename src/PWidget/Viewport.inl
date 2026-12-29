#include <unordered_map>
#include <stdexcept>
namespace BPP {
void UserWidget::RebuildTree(){
    if(live){
        *live=Slate::SLayer(Content,this,live->ZOrder);
        viewport->Invalidate();
    }
    tree.AllWidgets.empty();
    tree.RootWidget=Content.rootWidgets.empty()?GetChildAt(0):Content.rootWidgets.front();
    if(!Content.allWidgets.empty()){
        for(auto& w:Content.allWidgets)tree.AllWidgets.add(w.get());
    }else{
        for(int i=0;i<GetChildrenCount();++i)tree.AllWidgets.add(GetChildAt(i));
        for(int i=0;i<tree.AllWidgets.num();++i)
            if(auto p=dynamic_cast<Panel*>(tree.AllWidgets[i]))
                for(int j=0;j<p->GetChildrenCount();++j)tree.AllWidgets.add(p->GetChildAt(j));
    }
}
UserWidget::~UserWidget(){RemoveFromParent();}
Slate::SLayer* UserWidget::AddToViewport(int32_t z){return AddToViewport(Viewport::Get(),z);}
Slate::SLayer* UserWidget::AddToViewport(Viewport& target,int32_t z){
    if(viewport==&target&&live){
        if(live->ZOrder!=z){live->ZOrder=z;target.Rebuild();}
        return live.get();
    }
    auto instance=std::make_unique<Slate::SLayer>(Content,this,z);
    // Detached layers may have returned their texture slots to the device.
    for(auto& node:instance->nodes)if(auto* box=node.As<RetainerBox>()){
        box->TextureId=UINT32_MAX;
        box->RequestRender();
    }
    RemoveFromParent();
    live=std::move(instance);
    viewport=&target;target.layers.push_back(this);target.Rebuild();
    return live.get();
}
void UserWidget::RemoveFromParent(){
    if(!viewport)return;
    auto& layers=viewport->layers;
    layers.erase(std::remove(layers.begin(),layers.end(),this),layers.end());
    viewport->Rebuild();viewport=nullptr;live.reset();
}
Viewport& Viewport::Get(){static Viewport instance;return instance;}
Viewport::~Viewport(){Clear();}
void Viewport::Clear(){while(!layers.empty())layers.back()->RemoveFromParent();}
namespace {
Button* HitButton(const Slate::SLayer& layer,size_t index,FRect r,FVector2D point,uint32_t first,uint32_t last){
    auto& node=layer.nodes[index];
    auto* w=node.Source;
    if(!w||!w->IsVisible()||w->VisibilityState==Visibility::HitTestInvisible)return nullptr;
    if(w->Slot){
        if(auto* parent=dynamic_cast<Border*>(w->Slot->Parent);parent&&!parent->bIsEnabled)return nullptr;
        auto local=CalculateChildGeometry({r.Width,r.Height},w->Slot,w->ComputeDesiredSize());
        r={r.X+local.X,r.Y+local.Y,local.Width,local.Height};
    }
    r.X+=w->RenderTransform.Translation.X;r.Y+=w->RenderTransform.Translation.Y;
    r.Width*=w->RenderTransform.Scale.X;r.Height*=w->RenderTransform.Scale.Y;
    if(auto* user=dynamic_cast<UserWidget*>(w)){
        auto p=user->Padding;
        r.X+=p.Left;r.Y+=p.Top;r.Width-=p.Left+p.Right;r.Height-=p.Top+p.Bottom;
    }
    if((node.As<RetainerBox>()||node.As<ScrollBox>())&&!r.Contains(point))return nullptr;
    if(node.arranged){
        if(node.arranged->ClipsChildren()&&!r.Contains(point))return nullptr;
        // Children of a scale box are tested in their own unscaled space.
        const auto scale=node.arranged->ContentScale({r.Width,r.Height});
        point={r.X+(point.X-r.X)/scale.X,r.Y+(point.Y-r.Y)/scale.Y};
    }
    auto* sw=node.As<WidgetSwitcher>();
    for(auto it=node.children.rbegin();it!=node.children.rend();++it){
        if(sw&&layer.nodes[*it].Source!=sw->GetActiveWidget())continue;
        if(node.arranged&&!node.arranged->IsChildShown(int32_t(node.children.rend()-it)-1))continue;
        if(auto* hit=HitButton(layer,*it,r,point,first,last))return hit;
    }
    auto* button=node.As<Button>();
    if(!button||button->VisibilityState!=Visibility::Visible||!r.Contains(point))return nullptr;
    return node.id>=first&&node.id<=last?button:nullptr;
}
}
Button* Viewport::HitTest(FVector2D point,FVector2D size,uint32_t first,uint32_t last) const{
    for(auto it=layers.rbegin();it!=layers.rend();++it){
        auto* instance=(*it)->live.get();
        for(auto root=instance->roots.rbegin();root!=instance->roots.rend();++root)
            if(auto* hit=HitButton(*instance,*root,{0,0,size.X,size.Y},point,first,last))return hit;
    }
    return nullptr;
}
void Viewport::Rebuild(){
    std::stable_sort(layers.begin(),layers.end(),[](auto* a,auto* b){return a->live->ZOrder<b->live->ZOrder;});
    draw.slateLayers.clear();
    for(auto* owner:layers)draw.slateLayers.push_back(owner->live.get());
    ++Revision;
}
} // namespace BPP
