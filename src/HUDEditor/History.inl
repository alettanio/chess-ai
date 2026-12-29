// EditorState members. Exclude derived rectangles, zoom, hover and selection-only changes.
struct Revision {
    std::vector<EditorNode> nodes;
    uint32_t next, selection;
    unsigned page;
    std::vector<uint32_t> group;
};
unsigned page=0;
std::vector<Revision> past,future;
Revision baseline{};
bool moveWindow=false;
static auto Fields(const EditorNode& n){
    return std::tie(n.id,n.parentId,n.type,n.name,n.anchors.Minimum.X,n.anchors.Minimum.Y,
        n.anchors.Maximum.X,n.anchors.Maximum.Y,n.pos.X,n.pos.Y,n.size.X,n.size.Y,
        n.alignment.X,n.alignment.Y,n.zOrder,n.color.R,n.color.G,n.color.B,n.color.A,
        n.opacity,n.visibility,n.enabled,n.borderThickness,n.borderColor.R,n.borderColor.G,
        n.borderColor.B,n.borderColor.A,n.text,n.resourceName,n.fontPath,n.fontSize,
        n.letterSpacing,n.clickMethod,n.percent,n.sliderValue,n.sliderMin,n.sliderMax,
        n.slotH,n.slotV,n.contentH,n.desiredScale.X,n.desiredScale.Y,n.showDisabled,
        n.checked,n.comboOptions,n.activeIndex,n.phaseCount,n.canCache,n.padding.Left,n.padding.Top,n.padding.Right,n.padding.Bottom,
        n.foreground.R,n.foreground.G,n.foreground.B,n.foreground.A);
}
/** @brief Record fields edited in place, without a copy in EditorNode. */
static auto Extra(const BPP::FHudSaveRecord& r){
    const auto& s=r.BoxSlot;
    return std::tie(s.Padding.Left,s.Padding.Top,s.Padding.Right,s.Padding.Bottom,s.Fill,s.Weight,s.Row,s.Column,
        s.RowSpan,s.ColumnSpan,s.Layer,r.ToolTip,r.Props,r.bAutoSize,r.Translation.X,r.Translation.Y,r.Scale.X,r.Scale.Y,
        r.Angle,r.HintText,r.bIsReadOnly,r.bIsPassword,r.SliderStep,r.Orientation,r.bIsMarquee);
}
static bool Same(const EditorNode& a,const EditorNode& b){
    if(Fields(a)!=Fields(b)||Extra(a.data)!=Extra(b.data)||a.eventBindings.size()!=b.eventBindings.size())return false;
    for(const auto& [key,v]:a.eventBindings){
        auto it=b.eventBindings.find(key);
        if(it==b.eventBindings.end())return false;
        const auto& w=it->second;
        if(std::tie(v.EventSlot,v.LegacyId,v.ClassName,v.FunctionName,v.Args)!=
           std::tie(w.EventSlot,w.LegacyId,w.ClassName,w.FunctionName,w.Args))return false;
    }
    return true;
}
bool OnPage(const EditorNode& n) const{
    auto* root=&n;
    while(root->parentId){
        auto* p=FindNode(root->parentId);
        if(!p)break;
        root=p;
    }
    return PopupLayouts::Page(root->id)==page;
}
Revision Current() const{return {nodes,nextNodeId,selectedNodeId,page,selection};}
void SetOffset(EditorNode& node,float x,float y){
    const auto base=PopupLayouts::Base(page);
    if(page&&node.id==base){
        float dx=x-node.pos.X,dy=y-node.pos.Y;
        for(auto& child:nodes)if(!child.parentId&&OnPage(child)){
            child.pos.X+=dx;child.pos.Y+=dy;
        }
    }else node.pos={x,y};
}
/** @brief Commit one revision per completed gesture or property edit. */
void Track(){
    if(InGesture())return;
    if(!std::equal(nodes.begin(),nodes.end(),baseline.nodes.begin(),baseline.nodes.end(),Same)){
        if(past.size()==64)past.erase(past.begin());
        past.push_back(std::move(baseline));
        future.clear();
        baseline=Current();
    }else{
        baseline.selection=selectedNodeId;baseline.group=selection;
        baseline.page=page;
    }
}
/**
 * @brief Restore document state without recording navigation as an edit.
 * @param redo Select the redo stack instead of the undo stack.
 */
void History(bool redo){
    HandleLeftUp(0,0);
    CommitInlineEdit();Track();CloseMenu();
    auto& from=redo?future:past;
    auto& to=redo?past:future;
    if(from.empty())return;
    to.push_back(std::move(baseline));
    baseline=std::move(from.back());from.pop_back();
    nodes=baseline.nodes;nextNodeId=baseline.next;page=baseline.page;revealTab=true;
    selectedNodeId=baseline.selection;
    selection=baseline.group;propScrollY=0;treeScroll=0;
    ComputeAllNodeRects();
    statusMessage=redo?"Redo":"Undo";hudDirty=true;
}
void SwitchPage(unsigned target){
    HandleLeftUp(0,0);
    CommitInlineEdit();Track();CloseMenu();
    page=target;revealTab=true;Select(0,false);treeScroll=0;propScrollY=0;
    Track();hudDirty=true;
    statusMessage=page?"Drag background to move popup":"HUD";
}
uint32_t AllocateId(){
    if(page){
        uint32_t base=PopupLayouts::Base(page);
        uint32_t last=base+(page<6?20u:100u);
        for(uint32_t id=base+(page<6?10u:40u);id<last;++id)
            if(!FindNode(static_cast<uint32_t>(id)))return static_cast<uint32_t>(id);
        statusMessage="Tab full";return 0;
    }
    uint64_t candidate=std::max(nextNodeId,5000u);
    while(candidate<=UINT32_MAX&&(FindNode(uint32_t(candidate))||PopupLayouts::Custom(uint32_t(candidate))))++candidate;
    if(candidate>UINT32_MAX){
        candidate=5000;
        while(candidate<=UINT32_MAX&&(FindNode(uint32_t(candidate))||PopupLayouts::Custom(uint32_t(candidate))))++candidate;
    }
    if(candidate>UINT32_MAX){statusMessage="ID limit reached";return 0;}
    nextNodeId=candidate<UINT32_MAX?static_cast<uint32_t>(candidate+1):static_cast<uint32_t>(UINT32_MAX);
    return static_cast<uint32_t>(candidate);
}
