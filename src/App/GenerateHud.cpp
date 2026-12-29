// Build and run to regenerate the editable binary .hud asset.
#include "Engine/Hud/hud.hpp"
#include "App/EditorHud.hpp"
#include "App/PopupLayouts.hpp"
#include "Core/Core.h"
#include <vector>
#include <iostream>
#include <cmath>
using namespace BPP;
using namespace EditorHud;
namespace {
using Color=FLinearColor;
float linear(unsigned v){float s=v/255.f;return s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);}
Color rgb(unsigned r,unsigned g,unsigned b){return {linear(r),linear(g),linear(b),1.f};}
const Color base=rgb(24,28,35), panel=rgb(31,36,44), field=rgb(42,49,59), line=rgb(55,64,76), ink=rgb(223,230,238), muted=rgb(151,163,177), accent=rgb(86,193,178), disabled=rgb(94,103,114);
std::vector<FHudSaveRecord> records;
/** Function of StudioUI called by a button. Rows of a list share one function and pass their number. */
struct Command { const char* Function; int32_t Row=-1; Command(const char* name,int32_t row=-1):Function(name),Row(row){} };
FHudSaveRecord& widget(uint32_t id,uint8_t type,float x,float y,float w,float h,FVector2D min={0,0},FVector2D max={0,0},bool hidden=false){
    FHudSaveRecord r;r.WidgetId=id;r.ParentId=1;r.TypeMarker=type;r.Offsets={x,y,w,h};r.AnchorMin=min;r.AnchorMax=max;r.VisibilityState=hidden?Visibility::Hidden:Visibility::HitTestInvisible;r.ZOrder=int(records.size());records.push_back(std::move(r));return records.back();
}
void rect(uint32_t id,float x,float y,float w,float h,Color c,FVector2D min={0,0},FVector2D max={0,0},bool hidden=false){widget(id,7,x,y,w,h,min,max,hidden).Color=c;}
void label(uint32_t id,const char* text,float x,float y,float w,float size,Color c,FVector2D anchor={0,0},bool hidden=false){auto& r=widget(id,6,x,y,w,20,anchor,anchor,hidden);r.Text=text;r.FontSize=size;r.Color=c;}
void button(uint32_t id,const char* text,float x,float y,float w,float h,Command action,FVector2D anchor={0,0},bool hidden=false,bool enabled=true,Color bg=field){
    auto& r=widget(id,5,x,y,w,h,anchor,anchor,hidden);r.VisibilityState=hidden?Visibility::Hidden:Visibility::Visible;r.bIsEnabled=enabled;r.BackgroundColor=bg;r.ClickMethod=1;
    r.Events.emplace_back(EHudEventSlot::OnClicked,"StudioUI",action.Function,action.Row<0?std::vector<BppValue>{}:std::vector<BppValue>{BppValue(action.Row)});
    label(static_cast<uint32_t>(id+1),text,x+7,y+3,w-7,13,enabled?ink:disabled,anchor,hidden);
}
}
int main(){Nwxinit();FHudSaveRecord root;root.WidgetId=1;root.TypeMarker=1;root.VisibilityState=Visibility::SelfHitTestInvisible;records.push_back(root);
    // Compact title / menu strip. Native drag region begins after Add.
    rect(2,0,0,0,TitleHeight,base,{0,0},{1,0});rect(3,0,TitleHeight-1,0,1,line,{0,0},{1,0});
    button(4,"",3,3,25,22,"Exit",{0,0},false,true,rgb(78,42,49));button(6,"",30,3,25,22,"Minimize");button(8,"",57,3,28,22,"Maximize");
    for(int i=0;i<3;i++){
        auto& icon=widget(91+i,7,7+i*27+(i==2?2:0),6,16,16);
        icon.ResourceName="window/"+std::to_string(i);icon.Color=ink;
    }
    rect(10,94,7,3,14,accent);label(11,"BPP STUDIO",105,5,85,13,ink);
    button(TopFile,"File",190,3,44,22,"ToggleFileMenu",{0,0},false,true,base);button(TopAdd,"Add",236,3,48,22,"ToggleAddMenu",{0,0},false,true,base);
    label(12,"Scene / Untitled",300,5,210,13,muted);label(13,"Vulkan",-70,5,64,12,muted,{1,0});
    // Viewport label, right inspector, and status bar.
    for(int i=0;i<3;i++)rect(160+i,0,0,1,2,i==0?rgb(249,72,86):i==1?rgb(92,220,117):rgb(75,150,255),{0,0},{0,0},true);
    label(14,"Perspective",12,TitleHeight+8,110,12,muted);label(15,"MMB orbit  |  Shift MMB pan  |  G / R / S",12,TitleHeight+26,380,12,muted);
    rect(16,-PanelWidth,TitleHeight,PanelWidth,StatusHeight,panel,{1,0},{1,1});rect(17,-PanelWidth,TitleHeight,1,StatusHeight,line,{1,0},{1,1});
    label(18,"SCENE",-PanelWidth+12,TitleHeight+9,100,13,accent,{1,0});label(SceneCount,"2 objects",-88,TitleHeight+9,80,12,muted,{1,0});
    button(50,"<",-86,TitleHeight+29,25,20,"PreviousObjects",{1,0});button(52,">",-31,TitleHeight+29,25,20,"NextObjects",{1,0});label(ObjectPage,"1/1",-56,TitleHeight+31,26,12,muted,{1,0});
    for(int i=0;i<ObjectRows;++i)button(ObjectRowBase+i*2,i==0?"Cube":i==1?"Cube.001":"",-PanelWidth+9,TitleHeight+52+i*22,PanelWidth-18,20,{"SelectObjectRow",i},{1,0},i>=2);
    rect(54,-PanelWidth+9,TitleHeight+169,PanelWidth-18,1,line,{1,0});button(140,"Details",-PanelWidth+9,TitleHeight+174,112,23,"ShowDetails",{1,0});
    button(142,"Textures",-PanelWidth+125,TitleHeight+174,118,23,"ShowTextures",{1,0});
    rect(152,-PanelWidth+10,TitleHeight+226,54,54,ink,{1,0},{1,0},true);
    label(144,"BASE COLOR",-PanelWidth+74,TitleHeight+234,165,12,accent,{1,0},true);
    label(145,"None",-PanelWidth+74,TitleHeight+258,165,13,ink,{1,0},true);
    button(146,"Choose texture",-PanelWidth+9,TitleHeight+287,234,25,"OpenLibrary",{1,0},true);
    button(148,"Import image",-PanelWidth+9,TitleHeight+317,234,25,"OpenImport",{1,0},true);
    button(150,"Clear assignment",-PanelWidth+9,TitleHeight+347,234,25,"RemoveTexture",{1,0},true);label(TransformName,"No selection",-PanelWidth+12,TitleHeight+200,230,12,muted,{1,0});
    const char* groups[]={"Location","Rotation (deg)","Scale"};const char* axes[]={"X","Y","Z"};
    for(int a=0;a<3;++a){label(60+a,axes[a],-PanelWidth+14+a*78,TitleHeight+222,45,11,a==0?rgb(229,118,113):a==1?rgb(113,200,141):rgb(114,164,235),{1,0});}
    for(int row=0;row<3;++row){int y=TitleHeight+240+row*49;label(70+row,groups[row],-PanelWidth+12,y,150,12,muted,{1,0});for(int a=0;a<3;++a)button(FieldRowBase+(row*3+a)*2,"--",-PanelWidth+9+a*78,y+18,75,24,{"EditField",row*3+a},{1,0},false,false);}
    button(130,"Play  F5",-PanelWidth+9,TitleHeight+390,106,23,"TogglePlay",{1,0});
    button(132,"Camera  C",-PanelWidth+121,TitleHeight+390,122,23,"TogglePreview",{1,0});
    button(134,"Body: Off",-PanelWidth+9,TitleHeight+418,152,23,"CycleBodyMode",{1,0});
    button(136,"-",-PanelWidth+167,TitleHeight+418,35,23,"Less",{1,0});
    button(138,"+",-PanelWidth+208,TitleHeight+418,35,23,"More",{1,0});
    rect(80,0,-StatusHeight,0,StatusHeight,base,{0,1},{1,1});rect(81,0,-StatusHeight,0,1,line,{0,1},{1,1});
    button(82,"Content",4,-StatusHeight+2,83,18,"ToggleDrawer",{0,1},false,true,panel);label(Status,"Ready",98,-StatusHeight+3,420,12,muted,{0,1});label(Fps,"FPS --",-93,-StatusHeight+3,90,12,accent,{1,1});
    constexpr float top=-StatusHeight-DrawerHeight;
    rect(DrawerFirst,0,top,PanelWidth,DrawerHeight,panel,{0,1},{1,1});
    rect(3001,0,top,PanelWidth,1,line,{0,1},{1,1});
    rect(3010,179,top+6,1,DrawerHeight-12,line,{0,1});
    button(3002,"Show Engine",9,top+7,105,22,"ToggleEngineFolder",{0,1});
    button(3008,"Up",120,top+7,50,22,"ParentFolder",{0,1});
    label(Path,"Content",191,top+10,392,13,accent,{0,1});
    button(3012,"Refresh",588,top+7,78,22,"Rescan",{0,1});
    for(int i=0;i<FolderRows;i++)button(FolderRowBase+i*2,i?"":"Content",9,top+36+i*25,161,22,{"OpenFolder",i},{0,1},i!=0);
    button(3014,"<",9,top+163,24,21,"PreviousFolders",{0,1});
    button(3016,"Textures",41,top+163,94,21,"OpenLibrary",{0,1});
    button(3018,">",144,top+163,26,21,"NextFolders",{0,1});
    for(int i=0;i<EntryRows;++i)button(EntryRowBase+i*2,"",190+(i%2)*241,top+36+(i/2)*42,235,37,{"OpenEntry",i},{0,1},true);
    label(3020,"Right click to add a C++ class",191,top+166,334,12,muted,{0,1});
    button(3004,"<",535,top+163,25,21,"PreviousEntries",{0,1});label(Page,"1/1",570,top+166,67,12,muted,{0,1});button(3006,">",641,top+163,25,21,"NextEntries",{0,1});
    // Popups last so they paint above the scene. Hidden until called by their menu.
    rect(FileFirst,190,TitleHeight,155,138,base,{0,0},{0,0},true);
    button(FileFirst+2,"Settings",195,TitleHeight+4,145,24,"OpenSettings",{0,0},true);button(FileFirst+4,"Import image",195,TitleHeight+30,145,24,"OpenImport",{0,0},true);button(FileFirst+6,"Textures",195,TitleHeight+56,145,24,"OpenLibrary",{0,0},true);
    button(FileFirst+8,"Save    Ctrl S",195,TitleHeight+82,145,24,"SaveScene",{0,0},true);
    button(FileFirst+10,"Load    Ctrl O",195,TitleHeight+108,145,24,"LoadScene",{0,0},true);
    rect(AddFirst,236,TitleHeight,152,112,base,{0,0},{0,0},true);button(AddFirst+2,"<  Mesh",241,TitleHeight+4,142,24,"ToggleMeshMenu",{0,0},true);button(AddFirst+4,"<  Light",241,TitleHeight+30,142,24,"ToggleLightMenu",{0,0},true);button(AddFirst+6,"<  Camera",241,TitleHeight+56,142,24,"ToggleCameraMenu",{0,0},true);
    button(AddFirst+8,"Physics demo",241,TitleHeight+82,142,24,"PhysicsDemo",{0,0},true);
    rect(MeshFirst,86,TitleHeight,150,164,base,{0,0},{0,0},true);button(MeshFirst+2,"Cube",91,TitleHeight+4,140,24,"AddCube",{0,0},true);button(MeshFirst+4,"UV Sphere",91,TitleHeight+30,140,24,"AddSphere",{0,0},true);button(MeshFirst+6,"Plane",91,TitleHeight+56,140,24,"AddPlane",{0,0},true);
    button(MeshFirst+8,"Cylinder",91,TitleHeight+82,140,24,"AddCylinder",{0,0},true);
    button(MeshFirst+10,"Cone",91,TitleHeight+108,140,24,"AddCone",{0,0},true);
    button(MeshFirst+12,"Torus",91,TitleHeight+134,140,24,"AddTorus",{0,0},true);
    auto submenu=[](uint32_t first,int offset,const char* a,const char* ia,const char* b,const char* ib,const char* c,const char* ic){
        int y=TitleHeight+offset;
        rect(first,86,y,150,86,base,{0,0},{0,0},true);
        button(static_cast<uint32_t>(first+2),a,91,y+4,140,24,ia,{0,0},true);
        button(static_cast<uint32_t>(first+4),b,91,y+30,140,24,ib,{0,0},true);
        button(static_cast<uint32_t>(first+6),c,91,y+56,140,24,ic,{0,0},true);
    };
    submenu(LightFirst,26,"Point Light","AddPointLight","Warm  /  Amber","AddWarmLight","Cool  /  Blue","AddCoolLight");
    submenu(CameraFirst,52,"Standard  45","AddCamera","Wide  80","AddWideCamera","Telephoto  25","AddTeleCamera");
    // Tool window layer. Coordinates are translated together during dragging.
    rect(4000,0,0,640,354,base);
    rect(4001,0,0,640,34,field);
    rect(4002,0,34,184,320,panel);
    rect(4003,0,33,640,2,accent);
    label(4004,"Settings",14,8,520,15,ink);
    button(4006,"X",604,5,28,24,"CloseTool");
    button(4008,"Search",10,50,164,26,"StartSearch");
    button(4010,"General",10,91,164,27,"ShowFirstTab");
    button(4012,"Graphics",10,123,164,27,"ShowSecondTab");
    label(4014,"General",201,49,423,14,accent);
    for(int i=0;i<6;i++)button(4020+2*i,"",200,80+i*36,424,30,{"SelectToolRow",i});
    button(4032,"<",200,307,32,25,"PreviousToolPage");
    button(4034,">",240,307,32,25,"NextToolPage");
    label(4036,"",282,312,346,12,muted);
    PopupLayouts::Expand(records);
    const char* path="Engine/assets/hud/hud.hud";std::vector<FHudSaveRecord> check;bool ok=SaveHud(path,records)&&LoadHudRecords(path,check)&&check.size()==records.size();std::cout<<"HUD widgets: "<<check.size()<<"\n";NwxDestroy();return ok?0:1;
}
