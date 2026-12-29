#include "App/StudioUI.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Slate/Animation.hpp"
#include "Slate/Notifications.hpp"
#include "App/SceneFile.hpp"
#include "App/EditorHud.hpp"
#include "App/PopupLayouts.hpp"
#include <algorithm>
#include <thread>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <system_error>
using namespace EditorHud;
using namespace BPP::SceneEditor;
namespace {
std::string number(float v){std::ostringstream s;s<<std::fixed<<std::setprecision(2)<<v;return s.str();}
std::string shortText(std::string s,size_t max){if(s.size()>max)s=s.substr(0,max-3)+"...";return s;}
float linear(float s){return s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);}
BPP::FLinearColor rgb(int r,int g,int b){return {linear(r/255.f),linear(g/255.f),linear(b/255.f),1.f};}
BPP::FLinearColor back(bool active){return active?rgb(38,93,95):rgb(42,49,59);}
Transform fieldKind(int i){return i<3?Transform::Move:i<6?Transform::Rotate:Transform::Scale;}
float fieldValue(const ObjectData& d,int n){return n<3?d.position[n]:n<6?d.rotation[n-3]:d.scale[n-6];}
}
StudioUI::StudioUI(BppEngine& e,BPP::HudDraw& h,Scene& s):engine(e),hud(h),scene(s),slate(BPP::Viewport::Get(),e.window),console(slate){
    for(size_t i=0;i<hud.widgetIds.size()&&i<hud.allWidgets.size();++i)widgets[hud.widgetIds[i]]=hud.allWidgets[i].get();
    if(!scene.objects.empty())textures["@default"]=scene.objects.front().data.texturePair;
    assetRoot=std::filesystem::absolute("Engine/Content").lexically_normal();assetPath=assetRoot;ReloadAssets();
    FUiHitTreeBuilder::ClearPublishedTree();
    // From now on buttons loaded from hud.hud call the methods of this object.
    BPP::FHudReflection::BindInstance("StudioUI",this);
    input.BindMouseButton(EKeys::LeftMouseButton,IE_Pressed,this,&StudioUI::LeftClick);
    input.BindMouseButton(EKeys::RightMouseButton,IE_Pressed,this,&StudioUI::RightClick);
    input.BindMouseButton(EKeys::MiddleMouseButton,IE_Pressed,[this](int32_t x,int32_t y){if(tool==Tool::None&&scene.preview<0&&InViewport({x,y})&&menu==Menu::None&&scene.mode==Transform::None){middle=true;lastMouse={x,y};SetCapture(engine.window);}});
    input.BindMouseButton(EKeys::MiddleMouseButton,IE_Released,[this](int32_t,int32_t){if(middle){middle=false;if(GetCapture()==engine.window)ReleaseCapture();}});
    input.BindMouseButton(EKeys::LeftMouseButton,IE_Released,[this](int32_t x,int32_t y){LeftRelease(x,y);});
    input.BindMouseMove(this,&StudioUI::MouseMove);input.BindMouseWheel(this,&StudioUI::Wheel);
    MapCommands();
    Resize();Refresh();
}
StudioUI::~StudioUI(){for(const auto& name:consoleCommands)FConsole::Get().RemoveCommand(name);for(auto& [id,widget]:widgets)BPP::Slate::FWidgetAnimator::Get().StopAll(widget);BPP::FHudReflection::UnbindInstance("StudioUI");FUiHitTreeBuilder::ClearPublishedTree();if(GetCapture()==engine.window)ReleaseCapture();}
void StudioUI::Resize(){
    auto e=engine.swapChainExtent;engine.editorViewport={{dockLeft?PanelWidth:0,TitleHeight},{std::max(1u,e.width>PanelWidth?e.width-PanelWidth:1u),std::max(1u,e.height>TitleHeight+StatusHeight+(drawer?DrawerHeight:0)?e.height-TitleHeight-StatusHeight-(drawer?DrawerHeight:0):1u)}};
    // Docking changes the viewport and all associated HUD hit boxes together.
    for(auto& [id,widget]:widgets){
        bool inspector=(id>=16&&id<=18)||id==SceneCount||id==TransformName||id==ObjectPage||
            (id>=50&&id<=72)||(id>=130&&id<=152)||(id>=ObjectRowBase&&id<ObjectRowBase+2*ObjectRows)||
            (id>=FieldRowBase&&id<FieldRowBase+18);
        bool inView=id==14||id==15||id==Path||id==Page||(id>=DrawerFirst&&id<=DrawerLast)||
            (id>=EntryRowBase&&id<EntryRowBase+2*EntryRows);
        if(inspector)widget->RenderTransform.Translation.X=dockLeft?float(PanelWidth)-float(e.width):0.f;
        if(inView)widget->RenderTransform.Translation.X=float(engine.editorViewport.offset.x);
    }
    iboxClear();Rect caption{{int16_t(286),0},{0,0},{int16_t(std::min(e.width,32767u)),0},{0,int16_t(TitleHeight)}};ibox(&caption,2);dirty=true;
}
bool StudioUI::InViewport(glm::vec2 p) const{auto r=engine.editorViewport;return p.x>=r.offset.x&&p.y>=r.offset.y&&p.x<r.offset.x+r.extent.width&&p.y<r.offset.y+r.extent.height;}
glm::vec2 StudioUI::Local(glm::vec2 p) const{return p-glm::vec2(engine.editorViewport.offset.x,engine.editorViewport.offset.y);}
void StudioUI::SetText(uint32_t id,const std::string& text){auto it=widgets.find(id);if(it!=widgets.end())if(auto* w=dynamic_cast<BPP::TextBlock*>(it->second))w->SetText(text);}
void StudioUI::SetVisible(uint32_t id,bool visible){auto it=widgets.find(id);if(it!=widgets.end())it->second->VisibilityState=!visible?BPP::Visibility::Hidden:dynamic_cast<BPP::Button*>(it->second)?BPP::Visibility::Visible:dynamic_cast<BPP::Panel*>(it->second)?BPP::Visibility::SelfHitTestInvisible:BPP::Visibility::HitTestInvisible;}
void StudioUI::Group(uint32_t first,uint32_t last,bool visible){for(uint32_t id=first;id<=last;++id)SetVisible(static_cast<uint32_t>(id),visible);}
void StudioUI::SetButton(uint32_t id,bool enabled,bool active){auto it=widgets.find(id);if(it!=widgets.end())if(auto* b=dynamic_cast<BPP::Button*>(it->second)){b->bIsEnabled=enabled;b->BackgroundColor=back(active); } auto label=widgets.find(static_cast<uint32_t>(id+1));if(label!=widgets.end())if(auto* t=dynamic_cast<BPP::TextBlock*>(label->second))t->ColorAndOpacity=enabled?rgb(223,230,238):rgb(94,103,114); }
void StudioUI::CloseMenus(){menu=Menu::None;category=Category::None;dirty=true;}
void StudioUI::BeginEdit(int f){if(scene.active<0)return;scene.Finish(false);edit=f;editText=number(fieldValue(scene.objects[scene.active].data,f));replaceEdit=true;dirty=true;}
void StudioUI::FinishEdit(bool commit){if(edit<0)return;if(commit&&!replaceEdit){try{size_t count=0;float value=std::stof(editText,&count);if(count==editText.size()){scene.Checkpoint();scene.SetComponent(fieldKind(edit),edit%3,value);}}catch(const std::exception&){status="Invalid transform value";}}edit=-1;dirty=true;}
void StudioUI::LeftClick(int32_t x,int32_t y){glm::vec2 p{x,y};if(scene.mode!=Transform::None){scene.Finish(false);dirty=true;return;}if(edit>=0)FinishEdit(true);
    if(tool!=Tool::None && !(tool==Tool::Custom&&dynamic_cast<BPP::UserWidget*>(widgets.at(toolBase))) && p.y>=toolPos.y && p.y<toolPos.y+34 && p.x>=toolPos.x && p.x<toolPos.x+600){
        dragTool=true;grab=p-toolPos;SetCapture(engine.window);return;
    }
    LimitInput();
    if(slate.OnMouseDown({float(x),float(y)}))return;
    if(tool!=Tool::None)return;
    if(menu!=Menu::None){CloseMenus();return;}
    if(InViewport(p)){auto local=Local(p);int i=scene.Pick(local.x,local.y,float(engine.editorViewport.extent.width),float(engine.editorViewport.extent.height));scene.Select(i,IsInputKeyDown(EKeys::Shift));if(scene.active>=0)objectPage=size_t(scene.active)/ObjectRows;dirty=true;}
}
void StudioUI::LeftRelease(int32_t x,int32_t y){
    if(dragTool){dragTool=false;ReleaseCapture();return;}
    slate.OnMouseUp({float(x),float(y)});
}
/** @brief An open tool window is modal: only its own widgets react. */
void StudioUI::LimitInput(){
    if(console.IsOpen()&&tool!=Tool::None){slate.SetInputRange(0,0);return;}
    slate.SetInputRange(tool==Tool::None?0:toolBase,tool==Tool::None?UINT32_MAX:toolBase+PopupLayouts::Stride-1);
}
bool StudioUI::TickWidgets(float seconds){
    BPP_PROFILE_SCOPE("Interface input");
    LimitInput();
    slate.Tick();
    console.Tick();
    BPP::Slate::FWidgetAnimator::Get().Tick(seconds);
    BPP::Slate::FNotificationManager::Get().Tick(seconds);
    return slate.ConsumeRepaint();
}
void StudioUI::RightClick(int32_t x,int32_t y){if(tool!=Tool::None)return;if(scene.mode!=Transform::None){scene.Finish(true);dirty=true;}else if(edit>=0)FinishEdit(false);else if(menu!=Menu::None)CloseMenus();else if(drawer&&x>=engine.editorViewport.offset.x&&x<engine.editorViewport.offset.x+int(engine.editorViewport.extent.width)&&y>=int(engine.swapChainExtent.height)-StatusHeight-DrawerHeight&&y<int(engine.swapChainExtent.height)-StatusHeight)BrowserMenu(x-engine.editorViewport.offset.x,y);}
void StudioUI::MouseMove(int32_t x,int32_t y){glm::vec2 p{x,y};if(dragTool){toolPos=p-grab;dirty=true;return;}if(middle){auto delta=p-lastMouse;if(IsInputKeyDown(EKeys::Shift))scene.camera.Pan(delta.x,delta.y,float(engine.editorViewport.extent.height));else scene.camera.Orbit(delta.x,delta.y);lastMouse=p;
        auto viewport=engine.editorViewport;
        int left=viewport.offset.x,top=viewport.offset.y;
        int right=left+int(viewport.extent.width)-1,bottom=top+int(viewport.extent.height)-1;
        if(right-left>8&&bottom-top>8&&GetForegroundWindow()==engine.window){
            POINT next{x<=left?right-2:x>=right?left+2:x,y<=top?bottom-2:y>=bottom?top+2:y};
            if(next.x!=x||next.y!=y){
                glm::vec2 wrapped{next.x,next.y};
                ClientToScreen(engine.window,&next);
                if(SetCursorPos(next.x,next.y))lastMouse=wrapped;
            }
        }
    }else if(scene.mode==Transform::None){LimitInput();slate.OnMouseMove({float(x),float(y)});}
    else{scene.Drag(Local(p),float(engine.editorViewport.extent.width),float(engine.editorViewport.extent.height));dirty=true;}}
void StudioUI::Wheel(int32_t delta){auto [x,y]=GetMousePosition();LimitInput();if(slate.OnMouseWheel({float(x),float(y)},float(delta)/120.f))return;if(tool==Tool::None&&scene.preview<0&&menu==Menu::None&&InViewport({x,y})&&scene.mode==Transform::None)scene.camera.Zoom(float(delta)/120.f);}
void StudioUI::Tick(){
    // Keys typed into a widget must not move objects or switch cameras.
    if(slate.WantsKeyboard())return;
    if(tool!=Tool::None){ToolInput();return;}
    if(middle&&GetCapture()!=engine.window)middle=false;
    auto pressed=[](FKey k){return WasInputKeyJustPressed(k);};
    if(edit>=0){if(pressed(EKeys::Escape)){FinishEdit(false);return;}if(pressed(EKeys::Enter)){FinishEdit(true);return;}auto add=[&](char c){if(replaceEdit){editText.clear();replaceEdit=false;}if(editText.size()<14)editText+=c;dirty=true;};
        for(int i=0;i<10;++i)if(pressed(FKey{static_cast<InputValue>(48+i)})||pressed(FKey{static_cast<InputValue>(96+i)}))add(char('0'+i));
        if(pressed(EKeys::Period)||pressed(EKeys::Comma)||pressed(FKey{static_cast<InputValue>(VK_DECIMAL)}))add('.');if(pressed(EKeys::Hyphen)||pressed(FKey{static_cast<InputValue>(VK_SUBTRACT)}))add('-');if(pressed(EKeys::BackSpace)){if(replaceEdit){editText.clear();replaceEdit=false;}else if(!editText.empty())editText.pop_back();dirty=true;}return;}
    if(browserActions&&pressed(EKeys::Escape)){browserActions=false;dirty=true;return;}
    if(pressed(EKeys::Escape)){if(scene.mode!=Transform::None){scene.Finish(true);dirty=true;}else CloseMenus();return;}
    if(menu!=Menu::None||middle)return;auto [x,y]=GetMousePosition();auto p=Local({x,y});
    if(scene.mode!=Transform::None){if(pressed(EKeys::Enter)){scene.Finish(false);dirty=true;return;}for(int axis=0;axis<3;++axis)if(pressed(axis==0?EKeys::X:axis==1?EKeys::Y:EKeys::Z)){scene.Constrain(axis+(IsInputKeyDown(EKeys::Shift)?3:0));scene.Drag(p,float(engine.editorViewport.extent.width),float(engine.editorViewport.extent.height));dirty=true;}return;}
    if(pressed(EKeys::F1)){OpenTool(Tool::Help);return;}
    if(pressed(EKeys::Home)&&IsInputKeyDown(EKeys::Shift)){scene.FrameAll();dirty=true;return;}
    if(pressed(EKeys::Home)){
        scene.preview=-1;
        float sensitivity=scene.camera.sensitivity;
        scene.camera=Camera{};
        scene.camera.sensitivity=sensitivity;
        status="Editor view reset";dirty=true;return;
    }
    bool ctrl=IsInputKeyDown(EKeys::Control),shift=IsInputKeyDown(EKeys::Shift),alt=IsInputKeyDown(EKeys::Alt);
    if(ctrl&&(pressed(EKeys::S)||pressed(EKeys::O))){
        if(pressed(EKeys::S))SaveScene();else LoadScene();
        return;
    }
    if(ctrl&&pressed(EKeys::Z)){
        dirty=shift?scene.Redo():scene.Undo();
        if(dirty)status=shift?"Redo":"Undo";
        return;
    }
    if(shift&&pressed(EKeys::F5)){dirty|=scene.StopPlay();return;}
    if(pressed(EKeys::F5))TogglePlay();
    if(pressed(EKeys::C)||pressed(EKeys::NumPadZero))TogglePreview();
    if(scene.preview>=0||!InViewport({x,y}))return;
    if(shift&&pressed(EKeys::D)){
        if(scene.DuplicateSelected()){
            objectPage=scene.active/ObjectRows;scene.Begin(Transform::Move,p);dirty=true;
        }
        return;
    }
    if(pressed(EKeys::Delete)){
        status=scene.DeleteSelected()?"Deleted selection":"Keep at least one object";
        dirty=true;return;
    }
    if(pressed(EKeys::H)){
        if(alt)scene.UnhideAll();else scene.HideSelected(shift);
        dirty=true;return;
    }
    if(pressed(EKeys::NumPadFive)){scene.camera.ortho=!scene.camera.ortho;dirty=true;}
    if(pressed(EKeys::NumPadNine)){scene.camera.Turn(3.14159265f,-2*scene.camera.pitch);dirty=true;}
    if(pressed(EKeys::NumPadTwo))scene.camera.Turn(0,-.26179939f);
    if(pressed(EKeys::NumPadEight))scene.camera.Turn(0,.26179939f);
    if(pressed(EKeys::NumPadFour))scene.camera.Turn(-.26179939f,0);
    if(pressed(EKeys::NumPadSix))scene.camera.Turn(.26179939f,0);
    if(ctrl&&shift&&pressed(EKeys::Tab)){scene.snap=!scene.snap;status=scene.snap?"Snap on":"Snap off";dirty=true;return;}
    if(alt&&(pressed(EKeys::G)||pressed(EKeys::R)||pressed(EKeys::S))){
        scene.ClearTransform(pressed(EKeys::G)?Transform::Move:pressed(EKeys::R)?Transform::Rotate:Transform::Scale);
        dirty=true;return;
    }
    if(pressed(EKeys::G))dirty|=scene.Begin(Transform::Move,p);if(pressed(EKeys::R))dirty|=scene.Begin(Transform::Rotate,p);if(pressed(EKeys::S))dirty|=scene.Begin(Transform::Scale,p);
    if(pressed(EKeys::NumPadOne))scene.camera.Align(1);if(pressed(EKeys::NumPadThree))scene.camera.Align(3);if(pressed(EKeys::NumPadSeven))scene.camera.Align(7);if(pressed(FKey{static_cast<InputValue>(VK_DECIMAL)})||pressed(EKeys::F))scene.Focus();
    if(pressed(EKeys::A)){
        if(IsInputKeyDown(EKeys::Shift)){menu=Menu::Add;category=Category::None;dirty=true;}
        else if(IsInputKeyDown(EKeys::Alt)){scene.Select(-1,false);dirty=true;}
        else if(!scene.objects.empty()){scene.Select(0,false);for(int i=1;i<int(scene.objects.size());++i)scene.Select(i,true);dirty=true;}
    }
}
void StudioUI::FramePresented(){
    static auto last=std::chrono::steady_clock::now();
    if(frameLimit){
        auto deadline=last+std::chrono::microseconds(1000000/frameLimit);
        std::this_thread::sleep_until(deadline);
    }
    last=std::chrono::steady_clock::now();
    ++frameCount;auto now=std::chrono::steady_clock::now();float elapsed=std::chrono::duration<float>(now-fpsStart).count();if(elapsed>=.6f){fps=uint32_t(frameCount/elapsed+.5f);frameCount=0;fpsStart=now;dirty=true;}}
void StudioUI::Refresh(){
    Group(FileFirst,FileLast,menu==Menu::File);Group(AddFirst,AddLast,menu==Menu::Add);Group(MeshFirst,MeshLast,menu==Menu::Add&&category==Category::Mesh);
    Group(LightFirst,LightLast,menu==Menu::Add&&category==Category::Light);
    Group(CameraFirst,CameraLast,menu==Menu::Add&&category==Category::Camera);
    SetButton(AddFirst+2,true,category==Category::Mesh);
    SetButton(AddFirst+4,true,category==Category::Light);
    SetButton(AddFirst+6,true,category==Category::Camera);

    SetButton(TopFile,true,menu==Menu::File);SetButton(TopAdd,true,menu==Menu::Add);
    objectPage=std::min(objectPage,scene.objects.empty()?size_t(0):(scene.objects.size()-1)/ObjectRows);
    SetText(SceneCount,std::to_string(scene.objects.size())+" objects");SetText(ObjectPage,std::to_string(objectPage+1)+"/"+std::to_string(std::max<size_t>(1,(scene.objects.size()+ObjectRows-1)/ObjectRows)));
    for(int i=0;i<ObjectRows;++i){size_t index=objectPage*ObjectRows+i;uint32_t id=static_cast<uint32_t>(ObjectRowBase+i*2);bool present=index<scene.objects.size();SetVisible(id,present);SetVisible(static_cast<uint32_t>(id+1),present);if(present){SetText(static_cast<uint32_t>(id+1),shortText((scene.components[index].hidden?"[H] ":"")+scene.names[index],23));SetButton(id,true,scene.objects[index].data.selected!=0);}}
    bool selected=scene.active>=0;SetText(TransformName,selected?shortText(scene.names[scene.active],27):"No selection");for(int f=0;f<9;++f){uint32_t id=static_cast<uint32_t>(FieldRowBase+f*2);SetButton(id,selected,edit==f);SetText(static_cast<uint32_t>(id+1),edit==f?shortText(editText+"|",10):selected?number(fieldValue(scene.objects[scene.active].data,f)):"--");}
    SetText(131,scene.playing?"Pause  F5":"Play  F5");
    SetButton(130,true,scene.playing);
    SetText(133,scene.preview>=0?"Exit view  C":"Camera  C");
    SetButton(132,true,scene.preview>=0);
    SetText(14,scene.preview>=0?scene.names[scene.preview]:scene.camera.ortho?"Orthographic":"Perspective");
    SetText(15,scene.preview>=0?"C  |  Return to editor":"MMB orbit  |  Shift MMB pan  |  G / R / S");
    SetButton(136,selected,false);SetButton(138,selected,false);
    bool mesh=false;
    std::string info="Select object";
    if(selected){
        auto& c=scene.components[scene.active];
        if(c.kind==Primitive::Light)info="Power "+number(c.power);
        else if(c.kind==Primitive::Camera)info="FOV "+number(c.fov);
        else {
            mesh=true;
            using BPP::Physics::Motion;
            info=c.body.motion==Motion::Dynamic?"Dynamic":c.body.motion==Motion::Static?"Static":c.body.motion==Motion::Kinematic?"Kinematic":"Body off";
            info+="  B "+number(c.body.bounce);
        }
    }
    SetButton(134,mesh,false);SetText(135,info);
    RefreshBrowser();
    RefreshWorkspace();
    if(auto* img=dynamic_cast<BPP::Image*>(widgets[93]))img->Brush.ResourceName=IsZoomed(engine.window)?"window/3":"window/2";
    std::string msg=status;if(scene.mode!=Transform::None){msg=scene.mode==Transform::Move?(scene.axis<0?"Move / Screen plane":"Move"):scene.mode==Transform::Rotate?"Rotate":"Scale";if(scene.axis>=0){msg+=" / ";for(int i=0;i<3;i++)if(Allowed(i))msg+=char('X'+i);}msg+="  |  LMB confirm / RMB cancel";}else if(edit>=0)msg="Enter value / Enter confirm / Esc cancel";SetText(Status,msg);SetText(Fps,"FPS "+std::to_string(fps));
}
