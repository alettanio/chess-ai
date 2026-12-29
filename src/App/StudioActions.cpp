// Commands of the editor. Each one is a reflected function chosen by name in HudEditor.
#include "App/StudioUI.hpp"
#include "App/EditorHud.hpp"
#include "App/PopupLayouts.hpp"
#include "App/SceneFile.hpp"
#include "App/ScriptFiles.hpp"
#include "TextureEngine/TextureLoader.hpp"
#include <algorithm>
#include <cctype>
namespace fs=std::filesystem;
using namespace EditorHud;
using namespace BPP::SceneEditor;

void StudioUI::Begin(bool keepMenus){
    dirty=true;browserActions=false;typing=false;
    if(!keepMenus&&menu!=Menu::None)CloseMenus();
}

// ---- Window ----------------------------------------------------------------
void StudioUI::Exit(){Begin(true);RequestExit();}
void StudioUI::Minimize(){Begin(true);ShowWindow(engine.window,SW_MINIMIZE);}
void StudioUI::Maximize(){Begin(true);ShowWindow(engine.window,IsZoomed(engine.window)?SW_RESTORE:SW_MAXIMIZE);}
void StudioUI::OpenWindow(int32_t window){
    Begin();
    if(window<0||window>=int32_t(PopupLayouts::CustomCount))return;
    const auto base=PopupLayouts::Base(PopupLayouts::Tabs+unsigned(window));
    if(widgets.count(base)){customBase=base;OpenTool(Tool::Custom);}
}

// ---- Menus -----------------------------------------------------------------
void StudioUI::ToggleMenu(Menu next,uint32_t widgetId){
    Begin(true);
    // The menu may have been deleted in HudEditor.
    if(!widgets.count(widgetId))return;
    menu=menu==next?Menu::None:next;category=Category::None;
}
void StudioUI::ToggleCategory(Category next){Begin(true);category=category==next?Category::None:next;}
void StudioUI::ToggleFileMenu(){ToggleMenu(Menu::File,FileFirst);}
void StudioUI::ToggleAddMenu(){ToggleMenu(Menu::Add,AddFirst);}
void StudioUI::ToggleMeshMenu(){ToggleCategory(Category::Mesh);}
void StudioUI::ToggleLightMenu(){ToggleCategory(Category::Light);}
void StudioUI::ToggleCameraMenu(){ToggleCategory(Category::Camera);}

// ---- Tool window -----------------------------------------------------------
void StudioUI::OpenSettings(){Begin();OpenTool(Tool::Preferences);}
void StudioUI::OpenImport(){Begin();OpenTool(Tool::Import);}
void StudioUI::OpenLibrary(){Begin();materials=true;OpenTool(Tool::Library);}
void StudioUI::OpenHelp(){Begin();OpenTool(Tool::Help);}
void StudioUI::CloseTool(){Begin();OpenTool(Tool::None);}
void StudioUI::StartSearch(){Begin();typing=true;}
void StudioUI::PreviousToolPage(){Begin();toolPage=std::max(0,toolPage-1);}
void StudioUI::NextToolPage(){Begin();++toolPage;}
void StudioUI::ShowFirstTab(){ToolTab(0);}
void StudioUI::ShowSecondTab(){ToolTab(1);}
void StudioUI::ToolTab(int index){
    Begin();
    if(tool==Tool::Preferences){tab=index;query.clear();}
    else if(tool==Tool::Library||tool==Tool::Import)OpenTool(index?Tool::Import:Tool::Library);
}
void StudioUI::SelectToolRow(int32_t row){
    Begin();
    if(row<0||row>=int32_t(toolRows.size())||!toolRows[size_t(row)].enabled)return;
    // The command may rebuild the rows, so keep it alive while it runs.
    if(const auto run=toolRows[size_t(row)].run)run();
}

// ---- Scene -----------------------------------------------------------------
void StudioUI::SaveScene(){
    Begin();
    try{
        auto lookup=[&](uint32_t tex)->std::string{
            if(tex==UINT32_MAX)return {};
            for(auto& item:textures)if(item.second==tex)return fs::path(item.first).filename().string();
            throw std::runtime_error("Unknown texture");
        };
        status=SceneFile::Save(scene,"Engine/Content/Studio.scene",lookup)?"Saved Studio.scene":"Save failed";
        ReloadAssets();
    }catch(const std::exception&){status="Scene file operation failed";}
}
void StudioUI::LoadScene(){
    Begin();
    try{
        auto resolve=[&](const std::string& name){
            if(name=="@default")return textures.at(name);
            auto key=(fs::path("Engine/assets/texture")/name).string();
            if(!textures.count(key)){
                vkDeviceWaitIdle(engine.device);
                auto tex=engine.loadCachedTextureFromGPU(key);
                if(tex==UINT32_MAX)return tex;
                textures[key]=tex;
            }
            return textures.at(key);
        };
        if(SceneFile::Load(scene,"Engine/Content/Studio.scene",resolve)){status="Loaded Studio.scene";objectPage=0;}
        else status="Load failed - check scene and textures";
    }catch(const std::exception&){status="Scene file operation failed";}
}
void StudioUI::AddObject(Primitive kind,const std::function<void(Component&)>& setup){
    Begin();
    scene.Finish(false);scene.preview=-1;
    scene.Checkpoint();
    if(scene.Add(kind)){
        if(setup)setup(scene.components.back());
        objectPage=(scene.objects.size()-1)/ObjectRows;
        status="Added "+scene.names.back();
    }else status="Limit: 2048 objects / 8 lights";
    CloseMenus();
}
void StudioUI::AddCube(){AddObject(Primitive::Cube);}
void StudioUI::AddSphere(){AddObject(Primitive::Sphere);}
void StudioUI::AddPlane(){AddObject(Primitive::Plane);}
void StudioUI::AddCylinder(){AddObject(Primitive::Cylinder);}
void StudioUI::AddCone(){AddObject(Primitive::Cone);}
void StudioUI::AddTorus(){AddObject(Primitive::Torus);}
void StudioUI::AddCapsule(){AddObject(Primitive::Capsule);}
void StudioUI::AddPointLight(){AddObject(Primitive::Light);}
void StudioUI::AddWarmLight(){AddObject(Primitive::Light,[](Component& c){c.color={1.f,.45f,.13f};});}
void StudioUI::AddCoolLight(){AddObject(Primitive::Light,[](Component& c){c.color={.24f,.62f,1.f};});}
void StudioUI::AddCamera(){AddObject(Primitive::Camera);}
void StudioUI::AddWideCamera(){AddObject(Primitive::Camera,[](Component& c){c.fov=80;});}
void StudioUI::AddTeleCamera(){AddObject(Primitive::Camera,[](Component& c){c.fov=25;});}
void StudioUI::PhysicsDemo(){
    Begin();
    scene.Checkpoint();
    const bool ok=scene.Demo();
    if(ok)objectPage=size_t(scene.active)/ObjectRows;
    status=ok?"JumpBall: Space to jump after landing":"Demo already present or scene full";
}
void StudioUI::TogglePlay(){
    Begin();
    if(scene.playing)scene.playing=false;else scene.BeginPlay();
    status=scene.playing?"Physics running":"Physics paused";
}
void StudioUI::TogglePreview(){
    Begin();
    if(scene.preview>=0)scene.preview=-1;
    else for(int i=0;i<int(scene.components.size());++i)
        if(scene.components[i].kind==Primitive::Camera){scene.preview=i;if(i==scene.active)break;}
    status=scene.preview<0?"Editor view - Add > Camera to create a camera":"Camera view - C to exit";
}

// ---- Selection -------------------------------------------------------------
void StudioUI::SelectObjectRow(int32_t row){
    Begin();
    const auto index=objectPage*ObjectRows+size_t(std::max(0,row));
    if(row>=0&&row<ObjectRows&&index<scene.objects.size())scene.Select(int(index),IsInputKeyDown(EKeys::Shift));
}
void StudioUI::PreviousObjects(){Begin();if(objectPage)--objectPage;}
void StudioUI::NextObjects(){Begin();if((objectPage+1)*ObjectRows<scene.objects.size())++objectPage;}
void StudioUI::EditField(int32_t field){Begin();if(field>=0&&field<9)BeginEdit(field);}
void StudioUI::CycleBodyMode(){
    Begin();
    if(scene.active<0||!IsMesh(scene.components[scene.active].kind))return;
    using BPP::Physics::Motion;
    scene.Checkpoint();
    auto& body=scene.components[scene.active].body;
    auto& m=body.motion;
    m=m==Motion::Disabled?Motion::Static:m==Motion::Static?Motion::Dynamic:m==Motion::Dynamic?Motion::Kinematic:Motion::Disabled;
    body.velocity={};body.angularVelocity={};body.sleeping=body.grounded=false;
}
void StudioUI::Adjust(float direction){
    Begin();
    if(scene.active<0)return;
    scene.Checkpoint();
    auto& c=scene.components[scene.active];
    if(c.kind==Primitive::Light)c.power=std::clamp(c.power+direction,0.f,50.f);
    else if(c.kind==Primitive::Camera)c.fov=std::clamp(c.fov+5*direction,10.f,150.f);
    else c.body.bounce=std::clamp(c.body.bounce+.05f*direction,0.f,1.f);
}
void StudioUI::Less(){Adjust(-1);}
void StudioUI::More(){Adjust(1);}
void StudioUI::ShowDetails(){Begin();materials=false;}
void StudioUI::ShowTextures(){Begin();materials=true;}
void StudioUI::RemoveTexture(){
    Begin();
    if(scene.active<0)return;
    scene.Checkpoint();
    scene.objects[scene.active].data.texturePair=UINT32_MAX;scene.dataDirty=true;
}

// ---- Content browser -------------------------------------------------------
void StudioUI::ToggleDrawer(){Begin();drawer=!drawer;Resize();}
void StudioUI::ToggleEngineFolder(){
    Begin();
    showEngine=!showEngine;
    assetRoot=fs::absolute(showEngine?"Engine":"Engine/Content");
    Navigate(assetRoot);
}
void StudioUI::Rescan(){Begin();ReloadAssets();}
void StudioUI::ParentFolder(){
    Begin();
    if(assetPath==assetRoot)return;
    assetPath=assetPath.parent_path();assetPage=0;ReloadAssets();
}
void StudioUI::PreviousFolders(){Begin();if(folderPage)--folderPage;}
void StudioUI::NextFolders(){Begin();if((folderPage+1)*FolderRows<folders.size())++folderPage;}
void StudioUI::OpenFolder(int32_t row){
    Begin();
    const auto index=folderPage*FolderRows+size_t(std::max(0,row));
    // Navigate replaces the list, so pass a copy of the path.
    if(row>=0&&row<FolderRows&&index<folders.size())Navigate(fs::path(folders[index].path));
}
void StudioUI::PreviousEntries(){Begin();if(assetPage)--assetPage;}
void StudioUI::NextEntries(){Begin();if((assetPage+1)*EntryRows<assets.size())++assetPage;}
void StudioUI::OpenEntry(int32_t row){
    const bool commands=browserActions;
    Begin(commands);
    if(row<0||row>=EntryRows)return;
    if(!commands){SelectAsset(int(assetPage*EntryRows)+row);return;}
    // After a right click the same rows show commands for the folder.
    if(row<3){OpenTool(Tool::Scripts);StartScript(row+1);}
    else if(row==3)OpenTool(Tool::Import);
    else if(row==4)ReloadAssets();
}

// ---- Settings --------------------------------------------------------------
void StudioUI::SetSensitivity(float value){Begin();if(std::isfinite(value))scene.camera.sensitivity=std::clamp(value,.2f,3.f);}
void StudioUI::SensitivityDown(){SetSensitivity(scene.camera.sensitivity-.1f);}
void StudioUI::SensitivityUp(){SetSensitivity(scene.camera.sensitivity+.1f);}
void StudioUI::SetFrameLimit(int32_t limit){Begin();frameLimit=limit<=0?0:std::clamp(limit,10,1000);}

// ---- C++ scripts -----------------------------------------------------------
void StudioUI::StartScript(int action){
    scriptAction=action;query=action==1?"":oldScript;typing=action!=3;
    notice=action==3?"Confirm removal of "+oldScript:"Type a C++ class name";
}
void StudioUI::ApplyScript(){
    if(!scriptAction)return;
    dirty=true;
    if(scriptAction!=3&&query.empty()){notice="Name required";return;}
    try{
        ScriptFiles::Change(assetPath,scriptAction==1?"":oldScript,scriptAction==3?"":query);
        status=scriptAction==3?"Moved pair to build/Trash":"Rebuild app.exe to apply changes";
        ReloadAssets();OpenTool(Tool::None);
    }catch(const std::exception& e){notice=e.what();}
}

// ---- Texture files ---------------------------------------------------------
void StudioUI::OpenListed(int row){
    int n=toolPage*6+row;
    if(tool==Tool::Import&&n==0){folder=folder.parent_path();query.clear();Scan();return;}
    if(tool==Tool::Import)--n;
    if(n<0||n>=int(files.size()))return;
    const auto path=files[size_t(n)];
    try{
        if(fs::is_directory(path)){folder=path;query.clear();Scan();return;}
        if(tool==Tool::Library){ApplyTexture(path);if(tool==Tool::Library)notice=status;return;}
        ImportFile(path);
    }catch(const std::exception& e){notice=e.what();}
}
void StudioUI::ImportFile(const fs::path& path){
    const fs::path library="Engine/assets/texture";
    // Stage under a unique ASCII name for Core's ANSI file API.
    std::string stem=path.stem().u8string();
    for(auto& c:stem)if(!std::isalnum((unsigned char)c)&&c!='-')c='_';
    stem="tex_"+stem.substr(0,54);
    std::string name=stem;
    for(int i=1;fs::exists(library/(name+".bc7"));i++)name=stem+"_"+std::to_string(i);
    fs::create_directories("build/import");
    const auto tmp=fs::path("build/import")/(name+".image");
    fs::copy_file(path,tmp,fs::copy_options::overwrite_existing);
    const bool ok=ConvertAndSaveTextureBC7(tmp.string(),library.string());
    fs::remove(tmp);
    if(!ok){notice="Unsupported or damaged image";return;}
    const auto out=library/(name+".bc7");
    OpenTool(Tool::Library);notice="Imported "+out.filename().string();
    if(scene.active>=0)ApplyTexture(out);
    ReloadAssets();
}
