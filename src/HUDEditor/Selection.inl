/** @brief Return the wrapper for a user-created tab, excluding legacy flat layouts. */
uint32_t DocumentId() const{
    auto id=PopupLayouts::Base(page);
    auto* n=page>=PopupLayouts::Tabs?FindNode(id):nullptr;
    return n&&n->type==WidgetType::UserWidget?id:0;
}
float TreeWidth() const{return std::clamp(windowW*.19f,88.f,230.f);}
bool IsSelected(uint32_t id) const{
    return std::find(selection.begin(),selection.end(),id)!=selection.end();
}
bool CanAppend(uint32_t id) const{
    if(!id)return !DocumentId();
    auto* n=FindNode(id);
    if(!n||!CanHaveChildren(n->type))return false;
    if(n->type==WidgetType::UserWidget||n->type==WidgetType::Border)
        return std::none_of(nodes.begin(),nodes.end(),[&](auto& child){return child.parentId==id;});
    return true;
}
/** @brief Shift toggles membership. The last selected node drives Properties. */
void Select(uint32_t id,bool shift){
    if(!shift)selection.clear();
    auto it=std::find(selection.begin(),selection.end(),id);
    if(it!=selection.end())selection.erase(it);
    else if(id&&FindNode(id))selection.push_back(id);
    selectedNodeId=selection.empty()?0:selection.back();
    propScrollY=0;hudDirty=true;
}
/** @brief Move only selection roots, so descendants never receive the delta twice. */
void BeginSelectionDrag(uint32_t id,float x,float y){
    Track();
    dragRoots.clear();
    auto base=PopupLayouts::Base(page);
    moveWindow=page&&!DocumentId()&&selection.size()==1&&
        (id==base||(page>=6&&(id==base+1||id==base+4))||IsInputKeyDown(EKeys::Alt));
    for(auto& n:nodes){
        if(moveWindow){
            if(!n.parentId&&OnPage(n))dragRoots.push_back(n.id);
            continue;
        }
        if(!IsSelected(n.id))continue;
        auto* p=FindNode(n.parentId);
        while(p&&!IsSelected(p->id))p=FindNode(p->parentId);
        if(!p)dragRoots.push_back(n.id);
    }
    isDragging=true;dragNodeId=id;dragStartMouseX=x;dragStartMouseY=y;
    if(auto* n=FindNode(id))dragStartRect=n->designRect;
    if(GController.EnginePtr)SetCapture(GController.EnginePtr->window);
}
void HandleLeftDown(int x,int y,bool shift=IsInputKeyDown(EKeys::Shift)){
    if(menuOpen)CloseMenu();
    if(picker.open){ClosePicker();return;}
    CommitInlineEdit();
    if(InGesture()||!GetWorkspaceRect().Contains({float(x),float(y)}))return;
    ComputeAllNodeRects();
    if(!shift&&BeginResize(float(x),float(y)))return;
    auto hits=HitTestNodesScreen(float(x),float(y));
    // Dragging from an empty place or from a newly selected panel draws a selection box.
    auto startBox=[&]{marqueePossible=true;marquee=false;marqueeAdd=shift;marqueeStart=marqueeEnd={float(x),float(y)};};
    if(hits.empty()){if(!shift)Select(0,false);startBox();return;}
    auto id=hits.front();
    if(shift||!IsSelected(id)){
        if(CanHaveChildren(FindNode(id)->type))startBox();
        Select(id,shift);return;
    }
    BeginSelectionDrag(id,float(x),float(y));
}

void OpenChildPicker(uint32_t id,FRect rect){
    CommitInlineEdit();CloseMenu();ComputeAllNodeRects();
    addChildrenTargetId=id;
    auto* parent=FindNode(id);
    spawnDesignX=parent?parent->designRect.X+16:80;
    spawnDesignY=parent?parent->designRect.Y+16:80;
    menuRect=rect;menuOpen=true;menuItems.clear();
    OpenSubMenu(id?SubMenuKind::AddChildren:SubMenuKind::AddRoot,rect);
}