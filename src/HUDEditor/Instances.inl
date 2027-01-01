// Class references are leaves in the owning page. Their children belong to a separate widget tree.
std::string paletteTab="Panel", dragClass;
bool CanEmbed(const std::string& name) const {
    if(name.empty() || page>=pages.size())return false;
    std::unordered_set<unsigned> visited;
    const auto visit=[&](auto&& self,unsigned index)->bool{
        if(index==page || index>=pages.size())return false;
        if(!visited.insert(index).second)return true;
        const auto ids=PageNodes(index);
        for(const auto& n:nodes) if(n.type==WidgetType::UserWidget && ids.count(n.id)){
            auto ref=BPP::HudClassRef(n.data);
            if(!ref.empty() && !self(self,FindPage(ref)))return false;
        }
        return true;
    };
    return visit(visit,FindPage(name));
}
std::unique_ptr<BPP::UserWidget> DesignTree(const std::vector<BPP::FHudSaveRecord>& records) const {
    for(const auto& r:records) if(r.TypeMarker==16 && !BPP::HudClassRef(r).empty())
        return BPP::CreateDesignWidget(records,Document());
    return BPP::CreateWidget(records);
}
void Expose(EditorNode& n,bool enabled){
    if(IsPageRoot(n.id))return;
    if(enabled){
        auto name=n.name.empty()?std::string(WidgetTypeName(n.type)):n.name;
        if(FProject::Get().IsOpen() && name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=name.npos)
            name=BPP::MakeClassName(name);
        n.name=UniqueName(name,n.id);
    }
    n.data.bIsVariable=enabled;
}
enum class SizeMode { Fill, Custom, CustomScreen, Desired, DesiredScreen };
/** Size and place on the screen of one tab. Every tab keeps its own while the editor is open. */
struct PageView{
    SizeMode mode=SizeMode::Fill;
    FVector2D custom{640,360},screen{kDesignWidth,kDesignHeight};
    bool visited=false;
    float zoom=0,panX=0,panY=0;
};
std::unordered_map<uint32_t,PageView> views;
PageView& View(){return views[DocumentId()];}
const PageView& View()const{static const PageView start;const auto it=views.find(DocumentId());return it==views.end()?start:it->second;}
bool sizeHelp=false;
FRect SizeButton()const{
    const auto ws=GetWorkspaceRect();
    return {ws.X+ws.Width-168,ws.Y+12,156,22};
}
FVector2D layoutSize{kDesignWidth,kDesignHeight};
bool CustomMode()const{const auto mode=View().mode;return mode==SizeMode::Custom || mode==SizeMode::CustomScreen;}
bool OnScreen()const{const auto mode=View().mode;return mode==SizeMode::CustomScreen || mode==SizeMode::DesiredScreen;}
FVector2D FrameSize()const{return OnScreen()?View().screen:layoutSize;}
void MeasurePage(){
    const auto& view=std::as_const(*this).View();
    layoutSize=CustomMode()?view.custom:view.screen;
    if(view.mode==SizeMode::Desired || view.mode==SizeMode::DesiredScreen){
        const auto it=treeNodes.find(DocumentId());
        if(it!=treeNodes.end()){
            auto desired=it->second->ComputeDesiredSize();
            // The default CanvasPanel has no intrinsic size. Measure its fixed slots
            // against their anchors instead of using Widget's 100 x 32 fallback.
            const auto panel=DefaultParent();
            const auto* root=FindNode(panel);
            if(root && root->type==WidgetType::CanvasPanel){
                desired={0,0};
                for(const auto& child:nodes) if(child.parentId==panel && child.visibility!=BPP::Visibility::Collapsed){
                    const auto live=treeNodes.find(child.id);
                    if(live==treeNodes.end())continue;
                    const auto measured=live->second->ComputeDesiredSize();
                    auto extent=[](float pos,float size,float intrinsic,float a,float b,float align,bool automatic){
                        if(a!=b)return std::max(0.f,(pos+size+intrinsic)/(b-a));
                        const float length=automatic?intrinsic:size;
                        const float left=pos-align*length;
                        float bound=length;
                        if(a>0)bound=std::max(bound,-left/a);
                        if(a<1)bound=std::max(bound,(left+length)/(1-a));
                        return bound;
                    };
                    const auto lo=child.anchors.Minimum,hi=child.anchors.Maximum;
                    desired.X=std::max(desired.X,extent(child.pos.X,child.size.X,measured.X,lo.X,hi.X,child.alignment.X,child.data.bAutoSize));
                    desired.Y=std::max(desired.Y,extent(child.pos.Y,child.size.Y,measured.Y,lo.Y,hi.Y,child.alignment.Y,child.data.bAutoSize));
                }
            }
            layoutSize={std::max(1.f,std::ceil(desired.X)),std::max(1.f,std::ceil(desired.Y))};
        }
    }
}
void SetPreviewSize(SizeMode mode){
    View().mode=mode;
    ComputeAllNodeRects();
    ZoomToFit();
    hudDirty=true;
}
