#include "App/StudioUI.hpp"
#include "App/ScriptFiles.hpp"
#include "App/EditorHud.hpp"
#include "App/PopupLayouts.hpp"
#include "TextureEngine/TextureLoader.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <thread>
namespace fs=std::filesystem;
using namespace EditorHud;
namespace {
const fs::path library="Engine/assets/texture";
std::string cut(std::string s,size_t n){return s.size()>n?s.substr(0,n-3)+"...":s;}
std::string lower(std::string s){
    for(char& c:s)c=char(std::tolower((unsigned char)c));
    return s;
}
}
bool StudioUI::Allowed(int i) const {
    return scene.axis<0 || scene.axis==i || (scene.axis>=3&&scene.axis-3!=i);
}
void StudioUI::Guides(){
    Group(160,162,false);
    if(scene.mode==BPP::SceneEditor::Transform::None||scene.axis<0||scene.active<0)return;
    auto e=engine.editorViewport.extent;
    glm::vec2 half(e.width*.5f,e.height*.5f);
    auto vp=scene.Projection(half.x/half.y)*scene.View();
    auto p=vp*glm::vec4(scene.objects[scene.active].data.position,1);
    if(p.w<.03f)return;
    auto center=half*(glm::vec2(p)/p.w+1.f);
    for(int i=0;i<3;i++){
        if(!Allowed(i))continue;
        auto d=half*(glm::vec2(vp[i])*p.w-glm::vec2(p)*vp[i].w);
        if(glm::length(d)<.001f)continue;
        d=glm::normalize(d);
        float lo=-1e8f,hi=1e8f;
        for(int k=0;k<2;k++){
            if(std::abs(d[k])<1e-6f){
                if(center[k]<0||center[k]>half[k]*2)hi=lo;
                continue;
            }
            float a=-center[k]/d[k],b=(half[k]*2-center[k])/d[k];
            lo=std::max(lo,std::min(a,b));hi=std::min(hi,std::max(a,b));
        }
        auto* img=widgets[160+i];
        if(!img||hi<=lo)continue;
        auto slot=dynamic_cast<BPP::CanvasPanelSlot*>(img->Slot);
        if(!slot)continue;
        auto mid=center+d*((hi+lo)*.5f);
        slot->SetPosition({engine.editorViewport.offset.x+mid.x-(hi-lo)*.5f,mid.y+TitleHeight-1});
        slot->SetSize({hi-lo,2});
        img->RenderTransform.Angle=glm::degrees(std::atan2(d.y,d.x));
        SetVisible(160+i,true);
    }
}
void StudioUI::OpenTool(Tool kind){
    CloseMenus();dirty=true;tool=kind;typing=false;
    if(dragTool){dragTool=false;ReleaseCapture();}
    tab=toolPage=scriptAction=0;query.clear();notice.clear();files.clear();
    auto size=engine.swapChainExtent;
    toolBase=PopupLayouts::First;
    if(tool==Tool::Custom)toolBase=customBase;
    else if(tool!=Tool::None)toolBase=static_cast<uint32_t>(toolBase+(unsigned(tool)-1)*PopupLayouts::Stride);
    if(tool!=Tool::None&&!widgets.count(toolBase)){tool=Tool::None;return;}
    toolOrigin={0,0};
    toolPos={(float(size.width)-640)/2,(float(size.height)-354)/2};
    if(auto it=widgets.find(toolBase);it!=widgets.end()&&it->second->Slot){
        auto r=BPP::CalculateChildGeometry({float(size.width),float(size.height)},it->second->Slot);
        toolOrigin={r.X,r.Y};
        toolPos=toolOrigin;
    }
    if(tool==Tool::Import||tool==Tool::Library){
        folder=tool==Tool::Import?fs::current_path():fs::absolute(library);
        Scan();
    }
}
void StudioUI::Scan(){
    files.clear();toolPage=0;
    std::error_code ec;
    fs::create_directories(library,ec);
    for(fs::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec)){
        auto path=it->path();
        if(lower(path.filename().u8string()).find(lower(query))==std::string::npos)continue;
        auto extension=lower(path.extension().u8string());
        if(tool==Tool::Library && extension!=".bc7")continue;
        if(tool==Tool::Import&&!it->is_directory(ec)){
            static const std::string formats=" .png .jpg .jpeg .jpe .jfif .bmp .gif .tga .psd .hdr .pic .pnm .pgm .ppm .dib .tpic ";
            if(extension.empty()||formats.find(" "+extension+" ")==std::string::npos)continue;
        }
        if(it->is_regular_file(ec)||(tool==Tool::Import&&it->is_directory(ec)))files.push_back(path);
    }
    std::sort(files.begin(),files.end());
    if(tool==Tool::Import&&folder==folder.root_path()){
        DWORD drives=GetLogicalDrives();
        for(int i=0;i<26;i++)if(drives&(1u<<i))files.insert(files.begin(),fs::path(std::string(1,char('A'+i))+":/"));
    }
    notice=ec?"Folder unavailable":"";
}
void StudioUI::ApplyTexture(fs::path path){
    if(scene.active<0||!IsMesh(scene.components[scene.active].kind)){
        status="Select a mesh to assign a texture";return;
    }
    auto key=path.lexically_relative(fs::current_path()).string();
    if(key.empty())key=path.string();
    auto found=textures.find(key);
    if(found==textures.end()){
        vkDeviceWaitIdle(engine.device);
        auto id=engine.loadCachedTextureFromGPU(key);
        if(id==UINT32_MAX){notice=status="Cannot upload BC7";return;}
        found=textures.emplace(key,id).first;
    }
    scene.Checkpoint();
    scene.objects[scene.active].data.texturePair=found->second;
    scene.dataDirty=dirty=materials=true;
    status="Assigned "+cut(path.filename().u8string(),36);
    OpenTool(Tool::None);
}
void StudioUI::ToolInput(){
    if(dragTool&&GetCapture()!=engine.window)dragTool=false;
    if(WasInputKeyJustPressed(EKeys::Escape)){OpenTool(Tool::None);return;}
    if(!typing)return;
    if(WasInputKeyJustPressed(EKeys::Enter)){
        if(tool==Tool::Scripts&&scriptAction)ApplyScript();
        else typing=false;
        dirty=true;return;
    }
    auto before=query;
    if(WasInputKeyJustPressed(EKeys::BackSpace)&&!query.empty())query.pop_back();
    bool shift=IsInputKeyDown(EKeys::Shift);
    for(int k=48;k<=90&&query.size()<63;k++){
        if(k>57&&k<65)continue;
        if(WasInputKeyJustPressed(FKey{static_cast<InputValue>(k)}))
            query+=char(k>=65&&!shift?k+32:k);
    }
    if(WasInputKeyJustPressed(EKeys::Hyphen))query+=shift?'_':'-';
    if(WasInputKeyJustPressed(EKeys::SpaceBar)&&tool!=Tool::Scripts)query+=' ';
    if(WasInputKeyJustPressed(EKeys::Period)&&tool!=Tool::Scripts)query+='.';
    if(before!=query){
        if(tool==Tool::Import||tool==Tool::Library)Scan();
        dirty=true;
    }
}

void StudioUI::CheckWorkspace(int frame){
    auto click=[this](int x,int y){LeftClick(x,y);LeftRelease(x,y);};
    if(frame==1){
        click(155,TitleHeight+182);
        if(!materials)throw std::runtime_error("Left dock hit test failed");
    }
    if(frame==3){OpenSettings();toolPos+=glm::vec2(23,12);}
    if(frame==6){
        click(int(toolPos.x)+40,int(toolPos.y)+135);
        if(tab!=1)throw std::runtime_error("Settings tab hit test failed");
    }
    if(frame==9){
        click(int(toolPos.x)+620,int(toolPos.y)+16);
        if(tool!=Tool::None)throw std::runtime_error("Settings close failed");
        OpenTool(Tool::Library);
    }
    if(frame==12){
        if(fs::exists(library/"huj.bc7")){
            ApplyTexture(fs::absolute(library/"huj.bc7"));
            if(scene.objects[scene.active].data.texturePair==UINT32_MAX)
                throw std::runtime_error("Texture assignment failed");
        }
        OpenTool(Tool::None);
        scene.Begin(BPP::SceneEditor::Transform::Move,{300,300});
        scene.Constrain(4);dirty=true;
    }
    if(frame==20&&drawer&&writableFolder){
        RightClick(engine.editorViewport.offset.x+25,int(engine.swapChainExtent.height)-StatusHeight-60);
        if(tool!=Tool::None||!browserActions)throw std::runtime_error("Inline content actions failed");
    }
    if(frame==24){browserActions=false;dirty=true;}
    if(frame==30&&widgets.count(PopupLayouts::CustomFirst)){
        if(!BPP::FHudReflection::InvokeReflected("StudioUI","OpenWindow",{BppValue(0)}))throw std::runtime_error("Missing custom window function");
        if(tool!=Tool::Custom||toolBase!=PopupLayouts::CustomFirst)
            throw std::runtime_error("Custom window did not open");
    }
    if(frame==33&&tool==Tool::Custom){
        if(widgets.at(toolBase)->VisibilityState==BPP::Visibility::Hidden)
            throw std::runtime_error("Custom window remained hidden");
        CloseTool();
        if(tool!=Tool::None)throw std::runtime_error("Custom window did not close");
    }
    if(frame==18){scene.Finish(true);dirty=true;}
}
void StudioUI::RefreshWorkspace(){
    Guides();
    SetVisible(Fps,showFps);
    SetButton(140,true,!materials);SetButton(142,true,materials);
    Group(60,62,!materials);Group(70,72,!materials);
    Group(FieldRowBase,FieldRowBase+17,!materials);
    Group(144,151,materials);
    bool mesh=scene.active>=0&&IsMesh(scene.components[scene.active].kind);
    SetButton(146,mesh,false);SetButton(150,mesh,false);
    std::string texture="Select a mesh";
    if(mesh){
        auto id=scene.objects[scene.active].data.texturePair;
        texture=id==UINT32_MAX?"None":"Default texture";
        for(auto& pair:textures)if(pair.second==id&&pair.first!="@default")texture=fs::path(pair.first).filename().u8string();
    }
    auto previewId=mesh?scene.objects[scene.active].data.texturePair&0xffffu:0xffffu;
    SetVisible(152,materials&&previewId!=0xffffu);
    if(auto* image=dynamic_cast<BPP::Image*>(widgets[152])){
        image->Brush.ResourceName="editor/texture";
        image->ColorAndOpacity.R=float(previewId);
    }
    SetText(145,cut(texture,19));
    for(unsigned t=0;t<PopupLayouts::Count;t++){
        uint32_t base=static_cast<uint32_t>(PopupLayouts::First+t*PopupLayouts::Stride);
        Group(base,static_cast<uint32_t>(base+99),tool!=Tool::None&&base==toolBase);
    }
    for(auto& [id,widget]:widgets)if(PopupLayouts::Custom(id)){
        // Preserve the saved visibility of children when showing a UserWidget.
        const auto base=PopupLayouts::Base(PopupLayouts::Page(id));
        auto wrapper=widgets.find(base);
        if(wrapper!=widgets.end()&&dynamic_cast<BPP::UserWidget*>(wrapper->second)){
            if(id==base)widget->VisibilityState=tool==Tool::Custom&&base==toolBase?
                BPP::Visibility::SelfHitTestInvisible:BPP::Visibility::Hidden;
        }else SetVisible(id,tool==Tool::Custom&&base==toolBase);
    }
    if(tool==Tool::None)return;
    if(tool==Tool::Custom&&dynamic_cast<BPP::UserWidget*>(widgets.at(toolBase)))return;
    auto e=engine.swapChainExtent;
    toolPos=glm::clamp(toolPos,glm::vec2(0,TitleHeight),glm::vec2(float(e.width)-640,float(e.height)-354));
    if(auto it=widgets.find(toolBase);it!=widgets.end()&&it->second->Slot){
        auto r=BPP::CalculateChildGeometry({float(e.width),float(e.height)},it->second->Slot);
        toolOrigin={r.X,r.Y};
    }
    for(uint32_t i=toolBase;i<static_cast<uint32_t>(toolBase)+100;++i){
        auto it=widgets.find(static_cast<uint32_t>(i));
        if(it!=widgets.end()&&it->second->Slot&&(!it->second->Slot->Parent||!it->second->Slot->Parent->Slot))it->second->RenderTransform.Translation={toolPos.x-toolOrigin.x,toolPos.y-toolOrigin.y};
    }
    if(tool==Tool::Custom)return;
    auto button=[&](int i,std::string text,bool enabled=true,bool active=false){
        i+=toolBase-4000;
        SetVisible(i,!text.empty());SetVisible(i+1,!text.empty());
        SetButton(i,enabled,active);SetText(i+1,text);
    };
    bool prefs=tool==Tool::Preferences, libraryMode=tool==Tool::Library, importing=tool==Tool::Import;
    bool browsing=libraryMode||importing;
    int total=int(files.size())+int(importing);
    std::string title=prefs?"Editor settings":browsing?"Texture browser":tool==Tool::Scripts?"C++ scripts":"Viewport controls";
    SetText(toolBase+4,title);
    button(4008,tool==Tool::Help?"":query.empty()&&!typing?(tool==Tool::Scripts?"Class name":"Search..."):cut(query+(typing?"|":""),19),true,typing);
    button(4010,browsing?"Textures":prefs?"General":"",true,libraryMode||(prefs&&!tab));
    button(4012,browsing?"Import image":prefs?"Graphics":"",true,importing||(prefs&&tab));
    button(4032,browsing?"<":"",toolPage>0);
    button(4034,browsing?">":"",(toolPage+1)*6<total);
    SetText(toolBase+36,cut(!notice.empty()?notice:browsing?std::to_string(total-int(importing))+" files and folders":"Esc to close",43));
    // Text and command of a row are defined together, so a click never has to guess what the row means.
    toolRows={};
    auto row=[&](int i,std::string text,std::function<void()> run,bool enabled=true){toolRows[size_t(i)]={std::move(text),enabled,std::move(run)};};
    if(prefs){
        auto match=[&](std::string s){return lower(s).find(lower(query))!=std::string::npos;};
        bool gen=match("General CPU workers threads cores mouse sensitivity dock inspector left right");
        bool gfx=match("Graphics FPS frame limit");
        if(!gen&&gfx)tab=1;
        if(!gfx&&gen)tab=0;
        button(4010,gen?"General":"",true,!tab);
        button(4012,gfx?"Graphics":"",true,tab);
        SetText(toolBase+14,!gen&&!gfx?"No matching settings":tab?"Graphics":"General");
        if(tab&&gfx){
            row(0,showFps?"FPS counter   /   On":"FPS counter   /   Off",[this]{showFps=!showFps;});
            row(1,"Frame limit   /   "+(frameLimit?std::to_string(frameLimit)+" FPS":std::string("Unlimited")),
                [this]{SetFrameLimit(frameLimit==0?30:frameLimit==30?60:frameLimit==60?120:0);});
        }else if(!tab&&gen){
            row(0,"-    Workers   "+std::to_string(NwxWorkers())+" / "+std::to_string(NwxWorkerLimit()),
                []{if(NwxWorkers())NwxSetWorkers(NwxWorkers()-1);},NwxWorkers()>0);
            row(1,"+   Add worker",[]{NwxSetWorkers(NwxWorkers()+1);},NwxWorkers()<NwxWorkerLimit());
            row(2,"-    Mouse sensitivity   "+std::to_string(scene.camera.sensitivity).substr(0,3),[this]{SensitivityDown();});
            row(3,"+   Increase sensitivity",[this]{SensitivityUp();});
            row(4,dockLeft?"Inspector   /   Left":"Inspector   /   Right",[this]{dockLeft=!dockLeft;Resize();});
        }
    }else if(browsing){
        SetText(toolBase+14,cut(folder.u8string(),51));
        for(int i=0;i<6;i++){
            int n=toolPage*6+i-int(importing);
            if(n<0){row(i,"..   Parent folder",[this,i]{OpenListed(i);});continue;}
            if(n>=int(files.size()))break;
            std::error_code ec;
            row(i,cut((fs::is_directory(files[n],ec)?"[DIR]  ":"")+(files[n].has_filename()?files[n].filename():files[n]).u8string(),49),[this,i]{OpenListed(i);});
        }
    }else if(tool==Tool::Scripts){
        SetText(toolBase+14,oldScript.empty()?"Content":cut(oldScript,42));
        row(0,"New C++ class",[this]{StartScript(1);});
        row(1,"Rename",[this]{StartScript(2);},!oldScript.empty());
        row(2,"Move to trash",[this]{StartScript(3);},!oldScript.empty());
        if(scriptAction)row(3,scriptAction==3?"Confirm removal":"Apply name",[this]{ApplyScript();});
    }else{
        SetText(toolBase+14,"Navigation and editing");
        const char* lines[]={
            "MMB   Orbit    /    Shift + MMB   Pan    /    Wheel   Zoom",
            "G   Move    /    R   Rotate    /    S   Scale",
            "X Y Z   Lock axis    /    Shift + axis   Exclude",
            "Home   Reset view    /    F   Focus    /    C   Camera",
            "Shift + A   Add    /    F5   Physics    /    Space   Jump",
            "Shift+D   Copy    /    H   Hide    /    Ctrl+Z   Undo"};
        for(int i=0;i<6;i++)row(i,lines[i],{},false);
    }
    for(int i=0;i<6;i++)button(4020+2*i,toolRows[size_t(i)].text,toolRows[size_t(i)].enabled);
}
