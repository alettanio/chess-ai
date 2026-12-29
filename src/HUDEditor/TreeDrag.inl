/** @brief Drag a single branch by its label onto a visible parent button. */
uint32_t branchId=0;
FVector2D branchStart{},branchPointer{};
bool branchMoving=false;
std::vector<std::pair<uint32_t,FRect>> dropButtons;

bool CanMoveBranch(uint32_t id) const{
    auto* n=FindNode(id);
    return n&&id!=1&&n->type!=WidgetType::UserWidget&&OnPage(*n)&&
        (!page||id!=PopupLayouts::Base(page));
}
bool CanDropBranch(uint32_t id,uint32_t parent) const{
    if(!CanMoveBranch(id)||!CanAppend(parent)||FindNode(id)->parentId==parent)return false;
    if(!parent)return PopupLayouts::Page(id)==page;
    auto* p=FindNode(parent);
    if(!p||!OnPage(*p))return false;
    for(;p;p=FindNode(p->parentId))if(p->id==id)return false;
    return true;
}
void StartBranch(uint32_t id,float x,float y){
    if(isDragging||!CanMoveBranch(id))return;
    branchId=id;branchStart=branchPointer={x,y};branchMoving=false;
    if(GController.EnginePtr)SetCapture(GController.EnginePtr->window);
}
void CancelBranch(){
    if(!branchId)return;
    branchId=0;branchMoving=false;hudDirty=true;
    if(GController.EnginePtr&&GetCapture()==GController.EnginePtr->window)ReleaseCapture();
}
/** @brief Preserve fixed sizes or stretched margins in the new parent's coordinate system. */
bool MoveBranch(uint32_t id,uint32_t parent){
    if(!CanDropBranch(id,parent))return false;
    Track();
    ComputeAllNodeRects();
    auto* n=FindNode(id);
    auto old=n->designRect;
    AdjustSwitcherOnRemoval(id);
    if(auto* p=FindNode(parent);p&&p->type==WidgetType::WidgetSwitcher)
        p->activeIndex=int(std::count_if(nodes.begin(),nodes.end(),[&](auto& c){return c.parentId==parent;}));
    n->parentId=parent;
    auto box=GetParentDesignRectFor(*n);
    old.X=std::clamp(old.X,box.X,box.X+std::max(0.f,box.Width-old.Width));
    old.Y=std::clamp(old.Y,box.Y,box.Y+std::max(0.f,box.Height-old.Height));
    PlaceNode(*n,old);

    // Keep parent records ahead of children in both the editor and the HUD file.
    std::unordered_set<uint32_t> branch{id};
    for(auto& child:nodes)if(branch.count(child.parentId))branch.insert(child.id);
    std::stable_partition(nodes.begin(),nodes.end(),[&](auto& child){return !branch.count(child.id);});
    collapsed.erase(parent?parent:1);
    Select(id,false);
    ComputeAllNodeRects();
    Track();
    statusMessage="Widget moved";
    return true;
}
void FinishBranch(float x,float y){
    auto id=branchId;
    bool moved=branchMoving||std::abs(x-branchStart.X)>=4||std::abs(y-branchStart.Y)>=4;
    CancelBranch();
    if(moved)for(auto& [parent,rect]:dropButtons)
        if(rect.Contains({x,y})){MoveBranch(id,parent);break;}
}