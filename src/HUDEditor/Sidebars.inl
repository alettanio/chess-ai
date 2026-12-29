/** @brief Draw the current user widget's hierarchy and persistent inspector. */
void BuildSidebars(HudBuilder& b,float w,float h){
    auto& e=GEditor;
    e.dropButtons.clear();
    const float top=kTitleBarHeight,tw=e.TreeWidth(),pw=e.GetPropertiesPanelWidth();
    const auto body=UiCol(27,30,38),header=UiCol(34,38,48),ink=UiCol(227,233,241);
    const int z=210;
    b.currentPanelIdx=b.BeginHitPanel({0,top,tw,h-top},300);
    b.RectFill({0,top,tw,h-top},body,z);
    b.RectFill({0,top,tw,30},header,z+1);
    if(e.activeEditKey=="treeFilter")b.Label({10,top+7,tw-12,20},"Find: "+e.EditDisplay(20),12,ink,z+2);
    else{
        b.Label({10,top+7,tw-12,20},"Widget Tree",13,ink,z+2);
        if(tw>150)b.UiButton({tw-52,top+5,48,20},e.treeFilter.empty()?"Find":"Clear",UiCol(42,49,62),z+2,[]{
            if(GEditor.treeFilter.empty())GEditor.StartInlineEdit("treeFilter","",false);
            else GEditor.treeFilter.clear();
            GEditor.hudDirty=true;
        },11,true);
    }
    struct Row{uint32_t id;int depth;bool children;};
    std::vector<Row> rows;
    auto visit=[&](auto&& self,BPP::Widget* widget,int depth)->void{
        if(!widget)return;
        auto id=e.treeIds.at(widget);
        auto* panel=dynamic_cast<BPP::Panel*>(widget);
        int count=panel?panel->GetChildrenCount():0;
        rows.push_back({id,depth,count>0});
        if(!e.collapsed.count(id))
            for(int i=0;i<count;++i)self(self,panel->GetChildAt(i),depth+1);
    };
    auto doc=e.DocumentId();
    if(doc){
        auto* user=dynamic_cast<BPP::UserWidget*>(e.treeNodes.at(doc));
        auto* root=user->WidgetTree->RootWidget;
        rows.push_back({doc,0,root!=nullptr});
        if(!e.collapsed.count(doc))visit(visit,root,1);
    }else visit(visit,e.hierarchy->WidgetTree->RootWidget,0);
    if(!e.treeFilter.empty())rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Row& row){
        auto* n=e.FindNode(row.id);
        return !n||!EditorState::Matches(e.DisplayName(*n)+" #"+std::to_string(row.id)+" "+n->text,e.treeFilter);
    }),rows.end());
    int capacity=std::max(1,int((h-top-64)/24));
    e.treeMax=std::max(0,int(rows.size())-capacity);
    e.treeScroll=std::clamp(e.treeScroll,0,e.treeMax);
    for(int i=e.treeScroll;i<std::min(int(rows.size()),e.treeScroll+capacity);++i){
        auto row=rows[i];
        auto id=row.id;
        auto* n=e.FindNode(id);
        float y=top+34+24*(i-e.treeScroll),x=std::min(tw*.45f,4+12.f*row.depth);
        auto bg=e.IsSelected(id)?UiCol(32,99,110):i%2?UiCol(31,35,44):body;
        b.RectFill({0,y,tw-2,23},bg,z+1);
        if(row.children)b.UiButton({x,y,18,22},e.collapsed.count(id)?">":"v",bg,z+2,[id]{
            if(!GEditor.collapsed.erase(id))GEditor.collapsed.insert(id);
            GEditor.hudDirty=true;
        },11,true);
        const bool append=id==1||e.CanAppend(id);
        std::string label=n?e.DisplayName(*n):"CanvasPanel";
        if(n&&n->name.empty()&&!e.IsPageRoot(id))label+=" #"+std::to_string(id);
        // Eye and lock are shown only where the name still fits.
        const float flags=n&&tw>=180&&id!=doc?32.f:0.f;
        const float width=std::max(12.f,tw-x-(append?46:24)-flags);
        if(flags>0){
            auto flag=[&](float at,const char* text,bool on,bool EditorNode::*field){
                b.UiButton({at,y+2,15,18},text,on?UiCol(150,96,34):bg,z+3,[id,field]{
                    if(auto* node=GEditor.FindNode(id))node->*field=!(node->*field);
                    GEditor.hudDirty=true;
                },10,true);
            };
            const float at=tw-(append?25:3)-flags;
            flag(at,"H",n->hidden,&EditorNode::hidden);
            flag(at+16,"L",n->locked,&EditorNode::locked);
        }
        auto limit=std::max<size_t>(2,size_t(width/6));
        if(label.size()>limit)label=label.substr(0,limit-2)+"..";
        b.UiButton({x+18,y,width,22},label,bg,z+2,[id]{
            GEditor.CommitInlineEdit();GEditor.CloseMenu();
            bool shift=IsInputKeyDown(EKeys::Shift);
            GEditor.Select(id==1?0:id,shift);
            auto [mx,my]=GetMousePosition();
            if(!shift)GEditor.StartBranch(id,float(mx),float(my));
        },11);
        if(append){
            FRect plus(tw-23,y,21,22);
            auto parent=id==1?0:id;
            e.dropButtons.emplace_back(parent,plus);
            auto color=UiCol(41,63,76);
            if(e.branchMoving){
                bool hover=plus.Contains(e.branchPointer);
                if(e.CanDropBranch(e.branchId,parent))color=hover?UiCol(11,184,134):UiCol(22,109,91);
                else if(hover)color=UiCol(165,61,72);
            }
            b.UiButton(plus,"+",color,z+2,[id,plus]{
                GEditor.OpenChildPicker(id==1?0:id,plus);
            },12,true);
        }
    }
    b.Label({8,h-24,tw-12,18},std::to_string(e.selection.size())+" selected",11,UiCol(151,176,191),z+2);
    b.currentPanelIdx=b.BeginHitPanel({w-pw,top,pw,h-top},300);
    b.RectFill({w-pw,top,pw,h-top},body,199);
    if(auto* selected=e.FindNode(e.selectedNodeId))BuildPropertiesPanel(b,*selected);
    else{
        b.RectFill({w-pw,top,pw,30},header,z+1);
        b.Label({w-pw+10,top+7,pw-16,20},"Properties",13,ink,z+2);
        b.Label({w-pw+10,top+46,pw-16,20},"Select a widget",12,UiCol(156,170,190),z+2);
    }
    if(e.branchMoving)if(auto* n=e.FindNode(e.branchId)){
        float x=e.branchPointer.X+12,y=e.branchPointer.Y+14;
        b.RectFill({x,y,158,24},UiCol(30,72,86),500);
        b.Label({x+6,y+4,146,18},e.DisplayName(*n).substr(0,21),12,ink,501);
    }
    b.currentPanelIdx=-1;
}