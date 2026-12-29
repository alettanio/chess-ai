#include "App/StudioUI.hpp"
#include "App/EditorHud.hpp"
#include "App/ScriptFiles.hpp"
#include <shellapi.h>
#include <algorithm>
namespace fs=std::filesystem;
using namespace EditorHud;
namespace {
std::string clip(std::string s,size_t limit){
    if(s.size()>limit)s=s.substr(0,limit-3)+"...";
    return s;
}
}
void StudioUI::Navigate(fs::path folder){
    assetPath=std::move(folder);
    folderPage=assetPage=0;
    ReloadAssets();
}
void StudioUI::ReloadAssets(){
    assets.clear();folders.clear();dirty=true;
    std::error_code ec;
    fs::create_directories("Engine/Content",ec);
    if(!fs::is_directory(assetPath,ec))assetPath=assetRoot;
    writableFolder=ScriptFiles::Writable(assetPath);
    for(auto p=assetPath;!p.empty();p=p.parent_path()){
        folders.push_back({p,true});
        if(p==assetRoot||p==p.root_path())break;
    }
    std::reverse(folders.begin(),folders.end());
    for(fs::directory_iterator it(assetPath,ec),end;!ec&&it!=end;it.increment(ec)){
        auto p=it->path();
        if(p.filename()==".gitkeep"||(GetFileAttributesW(p.c_str())&FILE_ATTRIBUTE_REPARSE_POINT))continue;
        bool dir=it->is_directory(ec);
        if(ec)break;
        bool pair=false;
        if(!dir&&(p.extension()==".cpp"||p.extension()==".hpp")){
            auto other=p;other.replace_extension(p.extension()==".cpp"?".hpp":".cpp");
            auto attr=GetFileAttributesW(other.c_str());
            pair=!(attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY));
            if(pair&&p.extension()==".hpp")continue;
        }
        assets.push_back({p,dir,pair});
    }
    if(ec)status="Cannot read folder";
    std::sort(assets.begin(),assets.end(),[](auto& a,auto& b){
        return a.directory!=b.directory?a.directory>b.directory:a.path<b.path;
    });
    for(auto& a:assets)if(a.directory)folders.push_back(a);
    assetPage=std::min(assetPage,assets.empty()?size_t(0):(assets.size()-1)/EntryRows);
    folderPage=std::min(folderPage,(folders.size()-1)/FolderRows);
}
void StudioUI::SelectAsset(int i){
    if(i<0||size_t(i)>=assets.size())return;
    auto a=assets[i];
    if(a.directory){Navigate(a.path);return;}
    if(a.path.extension()==".bc7"){ApplyTexture(a.path);return;}
    if(a.pair&&IsInputKeyDown(EKeys::Shift))a.path.replace_extension(".hpp");
    status=clip(a.path.filename().u8string(),48);
    if(a.path.extension()==".cpp"||a.path.extension()==".hpp"){
        if(INT_PTR(ShellExecuteW(engine.window,L"open",a.path.c_str(),nullptr,nullptr,SW_SHOW))<=32){
            auto arg=L"\""+a.path.wstring()+L"\"";
            if(INT_PTR(ShellExecuteW(engine.window,L"open",L"notepad.exe",arg.c_str(),nullptr,SW_SHOW))<=32)status="Cannot open editor";
        }
    }
}
void StudioUI::RefreshBrowser(){
    Group(DrawerFirst,DrawerLast,drawer);
    SetVisible(Path,drawer);SetVisible(Page,drawer);
    SetText(Path,clip(assetPath.lexically_relative(assetRoot.parent_path()).generic_u8string(),45));
    SetText(Page,std::to_string(assetPage+1)+"/"+std::to_string(assets.empty()?1:1+(assets.size()-1)/EntryRows));
    SetButton(3002,true,showEngine);SetButton(3008,assetPath!=assetRoot,false);
    SetButton(3004,assetPage>0,false);SetButton(3006,(assetPage+1)*EntryRows<assets.size(),false);
    SetButton(3014,folderPage>0,false);SetButton(3018,(folderPage+1)*FolderRows<folders.size(),false);
    SetText(3020,writableFolder?"RMB: class menu   |   Shift + click: header":"Engine files  /  browse only");
    auto row=[&](int id,bool present){
        SetVisible(id,drawer&&present);SetVisible(id+1,drawer&&present);return drawer&&present;
    };
    for(int i=0;i<FolderRows;i++){
        size_t n=folderPage*FolderRows+i;int id=FolderRowBase+i*2;
        if(!row(id,n<folders.size()))continue;
        auto& p=folders[n].path;
        SetButton(id,true,p==assetPath);
        SetText(id+1,clip((p==assetRoot?"":p.parent_path()==assetPath?"   > ":" / ")+p.filename().u8string(),19));
    }
    if(browserActions)SetText(3020,oldScript.empty()?"Content actions  /  Esc to return":clip(oldScript,32));
    const char* actions[]={"New C++ class","Rename class","Move to trash","Import image","Refresh","Back to files"};
    for(int i=0;i<EntryRows;i++){
        size_t n=assetPage*EntryRows+i;int id=EntryRowBase+i*2;
        SetButton(id,!browserActions||!(i==1||i==2)||!oldScript.empty(),false);
        if(browserActions){
            row(id,true);SetText(id+1,actions[i]);continue;
        }
        if(!row(id,n<assets.size()))continue;
        auto& a=assets[n];
        SetText(id+1,clip(a.pair?"C++    "+a.path.stem().u8string():(a.directory?"[DIR]  ":"")+a.path.filename().u8string(),28));
    }
}
void StudioUI::BrowserMenu(int x,int y){
    bool writable=ScriptFiles::Writable(assetPath);
    std::string old;
    for(int i=0;i<EntryRows;i++){
        size_t n=assetPage*EntryRows+i;
        if(n>=assets.size()||!assets[n].pair)continue;
        auto* w=widgets[EntryRowBase+2*i];
        if(!w||!w->Slot)continue;
        auto e=engine.swapChainExtent;
        auto r=BPP::CalculateChildGeometry(FVector2D(float(e.width),float(e.height)),w->Slot);
        if(x>=r.X&&x<r.X+r.Width&&y>=r.Y&&y<r.Y+r.Height)old=assets[n].path.stem().u8string();
    }
    if(!writable){status="Choose a writable Content folder";dirty=true;return;}
    oldScript=old;browserActions=!browserActions;dirty=true;
}
