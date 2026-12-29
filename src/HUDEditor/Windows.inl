/** @brief Transient tab and preview state. Only widgets and bindings are serialized. */
unsigned firstTab=0;
bool revealTab=true, moreTabs=false, graphics=false;
bool previewFps=true,previewDockLeft=true;
int previewLimit=0,previewWorkers=1,previewSensitivity=5;

std::vector<unsigned> Pages() const {
    std::vector<unsigned> pages;
    pages.push_back(0);
    for(unsigned i=1;i<PopupLayouts::Tabs;++i)if(FindNode(PopupLayouts::Base(i)))pages.push_back(i);
    for(const auto& n:nodes)if(PopupLayouts::Custom(n.id)&&n.id%PopupLayouts::Stride==0)
        pages.push_back(PopupLayouts::Page(n.id));
    std::sort(pages.begin(),pages.end());
    return pages;
}
std::string Title(unsigned index) const {
    if(index<PopupLayouts::Tabs)return PopupLayouts::names[index];
    auto* root=FindNode(PopupLayouts::Base(index));
    if(root&&!root->name.empty())return root->name;
    auto* label=FindNode(PopupLayouts::Base(index)+4);
    if(label&&!label->text.empty())return label->text;
    return "Window "+std::to_string(index-PopupLayouts::Tabs+1);
}
/** @brief An empty tab owns one UserWidget. Its first child becomes RootWidget. */
void AddWindow(std::string name={}){
    unsigned index=PopupLayouts::Tabs;
    while(index<PopupLayouts::Tabs+PopupLayouts::CustomCount&&FindNode(PopupLayouts::Base(index)))++index;
    if(index==PopupLayouts::Tabs+PopupLayouts::CustomCount){statusMessage="Window limit reached";hudDirty=true;return;}
    HandleLeftUp(0,0);CommitInlineEdit();Track();CloseMenu();
    EditorNode n;
    n.id=PopupLayouts::Base(index);n.type=WidgetType::UserWidget;
    n.name=name.empty()?Title(index):SanitizeWidgetName(name);
    n.pos={0,0};n.size={0,0};n.anchors={0,0,1,1};n.color={1,1,1,1};
    nodes.push_back(std::move(n));
    page=index;revealTab=true;Select(0,false);treeScroll=0;
    ComputeAllNodeRects();Track();hudDirty=true;statusMessage="Right-click to add a root widget";
}
/** @brief Delete the frame and incoming links together so undo restores both. */
void DeleteWindow(){
    if(!page){statusMessage="The main HUD cannot be deleted";hudDirty=true;return;}
    HandleLeftUp(0,0);CommitInlineEdit();Track();CloseMenu();
    auto removing=[&](unsigned index){return index==page||((page==7||page==8)&&(index==7||index==8));};
    // Resolve links before deleting their destination.
    for(auto& n:nodes)for(auto it=n.eventBindings.begin();it!=n.eventBindings.end();)
        it=OpensPage(it->second)&&removing(Destination(it->second))?n.eventBindings.erase(it):std::next(it);
    nodes.erase(std::remove_if(nodes.begin(),nodes.end(),[&](const auto& n){
        return removing(PopupLayouts::Page(n.id));
    }),nodes.end());
    page=Pages().back();Select(0,false);treeScroll=0;revealTab=true;
    ComputeAllNodeRects();Track();hudDirty=true;statusMessage="Window deleted  Ctrl+Z to restore";
}
/** @brief Call as written in C++, for example StudioUI.SelectObjectRow(2). */
static std::string CallText(const BPP::FHudEventBinding& b){
    if(!b.IsBound())return b.LegacyId?"Old action #"+std::to_string(b.LegacyId):b.ClassName.empty()?b.FunctionName:b.ClassName+".?";
    std::string text=b.ClassName+"."+b.FunctionName+"(";
    for(size_t i=0;i<b.Args.size();++i)
        text+=(i?", ":"")+(b.Args[i].Type()==EBppType::String?"\""+b.Args[i].AsString()+"\"":b.Args[i].AsString());
    return text+")";
}
/** @brief Short name for menus. Windows and tabs are described by what they show. */
std::string ActionName(const BPP::FHudEventBinding& b) const {
    if(b.FunctionName=="ShowFirstTab"||b.FunctionName=="ShowSecondTab"){
        const bool first=b.FunctionName=="ShowFirstTab";
        if(page==6)return first?"General":"Graphics";
        if(page==7||page==8)return first?"Textures":"Import image";
    }
    const auto* fn=GFunctions.Find(b.ClassName,b.FunctionName);
    if(fn&&fn->opens=="Custom"&&!b.Args.empty())return "Open "+Title(PopupLayouts::Tabs+unsigned(b.Args[0].AsInt()));
    if(b.Args.empty())return b.FunctionName;
    const auto text=CallText(b);
    return text.substr(b.ClassName.size()+(b.ClassName.empty()?0:1));
}
/** @brief True for functions that show another page of this document. */
bool OpensPage(const BPP::FHudEventBinding& b) const {
    const auto* fn=GFunctions.Find(b.ClassName,b.FunctionName);
    return fn&&!fn->opens.empty();
}
/** @brief Page shown by a function. The function itself declares it with BppFunction(Opens="Settings"). */
unsigned Destination(const BPP::FHudEventBinding& b) const {
    if(page>=6&&page<=8&&(b.FunctionName=="ShowFirstTab"||b.FunctionName=="ShowSecondTab"))
        return page==6?6:b.FunctionName=="ShowFirstTab"?8:7;
    if(page==6&&b.FunctionName=="SelectToolRow"&&!b.Args.empty()&&b.Args[0].AsInt()<(graphics?2:5))return page;
    const auto* fn=GFunctions.Find(b.ClassName,b.FunctionName);
    if(!fn||fn->opens.empty())return UINT32_MAX;
    unsigned index=UINT32_MAX;
    if(fn->opens=="Custom"){
        const auto window=b.Args.empty()?-1:b.Args[0].AsInt();
        if(window>=0&&window<int64_t(PopupLayouts::CustomCount))index=PopupLayouts::Tabs+unsigned(window);
    }else for(unsigned i=0;i<PopupLayouts::Tabs;++i)if(fn->opens==PopupLayouts::names[i])index=i;
    return index==0||(index!=UINT32_MAX&&FindNode(PopupLayouts::Base(index)))?index:UINT32_MAX;
}
/** @brief Follow a link inside the editor. The function of the game is not called. */
void PreviewAction(BPP::FHudEventBinding b){
    const auto dest=Destination(b);
    if(dest==UINT32_MAX)return;
    if(b.FunctionName=="SelectToolRow"){
        const int row=int(b.Args[0].AsInt());
        if(graphics){
            if(row==0)previewFps=!previewFps;
            if(row==1)previewLimit=previewLimit==0?30:previewLimit==30?60:previewLimit==60?120:0;
        }else{
            if(row<2)previewWorkers=std::clamp(previewWorkers+(row?1:-1),0,int(NwxWorkerLimit()));
            if(row==2||row==3)previewSensitivity=std::clamp(previewSensitivity+(row==3?1:-1),1,100);
            if(row==4)previewDockLeft=!previewDockLeft;
        }
        CloseMenu();hudDirty=true;return;
    }
    const auto name=ActionName(b);
    if(dest==6)graphics=b.FunctionName=="ShowSecondTab";
    SwitchPage(dest);statusMessage=name;
}
bool PreviewVisible(const EditorNode& n) const {
    if(n.id==DocumentId())return false;
    for(auto* child=&n;child&&child->parentId;){
        auto* parent=FindNode(child->parentId);
        if(parent&&parent->type==WidgetType::WidgetSwitcher){
            int index=0;
            for(auto& sibling:nodes){
                if(child==&sibling)break;
                if(sibling.parentId==parent->id)++index;
            }
            if(index!=parent->activeIndex)return false;
        }
        child=parent;
    }
    return OnPage(n)&&!(page==6&&n.id>=(graphics?4024u:4030u)&&n.id<=4031);
}

std::string PreviewText(const EditorNode& n) const {
    if(page==7||page==8){
        if(n.id%100==4)return "Texture browser";
        if(n.id%100==14)return page==7?"Import image":"Textures";
        if(n.id%100==11)return "Textures";
        if(n.id%100==13)return "Import image";
    }
    if(page!=6)return n.text;
    if(n.id==4014)return graphics?"Graphics":"General";
    if(graphics){
        if(n.id==4021)return previewFps?"FPS counter   /   On":"FPS counter   /   Off";
        if(n.id==4023)return "Frame limit   /   "+(previewLimit?std::to_string(previewLimit)+" FPS":std::string("Unlimited"));
    }else{
        switch(n.id){
            case 4021:return "- Workers   "+std::to_string(previewWorkers);
            case 4023:return "+ Add worker";
            case 4025:return "- Mouse sensitivity   "+std::to_string(previewSensitivity/10.f).substr(0,3);
            case 4027:return "+ Increase sensitivity";
            case 4029:return previewDockLeft?"Inspector   /   Left":"Inspector   /   Right";
        }
    }
    return n.text;
}
