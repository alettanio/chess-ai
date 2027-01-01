#include "App/ScriptFiles.hpp"
#include "Core/Project.hpp"
#include "Engine/Hud/ProjectHud.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "PWidget/WidgetClass.hpp"
#include <windows.h>
#include <fstream>
#include <regex>
#include <stdexcept>
namespace fs=std::filesystem;
namespace ScriptFiles {
bool Writable(const fs::path& folder){
    const auto absolute=[](const std::string& path){return fs::absolute(fs::u8path(path)).lexically_normal().parent_path();};
    const auto content=absolute(FProject::Get().Content()),source=absolute(FProject::Get().Source());
    auto dir=fs::absolute(folder).lexically_normal();
    while(!dir.empty()){
        auto attr=GetFileAttributesW(dir.c_str());
        if((attr&FILE_ATTRIBUTE_REPARSE_POINT)||!(attr&FILE_ATTRIBUTE_DIRECTORY))return false;
        if(dir==content||dir==source)return true;
        if(dir==dir.root_path())break;
        dir=dir.parent_path();
    }
    return false;
}
static void validate(const std::string& s){
    static const std::regex device("(con|prn|aux|nul|com[0-9]|lpt[0-9])",std::regex::icase);
    static const std::string reserved=" alignas alignof and and_eq asm auto bitand bitor bool break case catch char char16_t char32_t class compl const constexpr const_cast continue decltype default delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr operator or or_eq private protected public register reinterpret_cast return short signed sizeof static static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while xor xor_eq BppClass BppFunction BppScript BppScripts OnStart OnUpdate OnFixedUpdate OnStop ";
    if(!std::regex_match(s,std::regex("[A-Za-z][A-Za-z0-9_]{0,62}"))||s.find("__")!=s.npos||
        std::regex_match(s,device)||reserved.find(" "+s+" ")!=s.npos)
        throw std::runtime_error("Invalid C++ class name");
}
static std::string read(const fs::path& path){
    if(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)throw std::runtime_error("Missing or linked file");
    std::ifstream in(path,std::ios::binary);
    in.exceptions(std::ios::badbit|std::ios::failbit);
    std::string data(fs::file_size(path),'\0');
    in.read(data.data(),data.size());
    return data;
}
static void create(const fs::path& path,const std::string& text){
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("File already exists or cannot be created");
    DWORD n=0;
    bool ok=WriteFile(file,text.data(),DWORD(text.size()),&n,nullptr)&&n==text.size();
    if(!CloseHandle(file)||!ok){DeleteFileW(path.c_str());throw std::runtime_error("Write failed");}
}
static std::string renameClass(const std::string& code,const std::string& old,const std::string& name){
    // Leave literals, comments and unrelated include paths intact.
    static const std::regex tokens(R"tok(//[^\n]*|/\*[\s\S]*?\*/|#\s*include\s*"([^"\n]*)"|"([^"\\]|\\.)*"|'([^'\\]|\\.)*'|[A-Za-z_]\w*)tok");
    std::string result;
    size_t pos=0;
    for(std::sregex_iterator it(code.begin(),code.end(),tokens),end;it!=end;++it){
        const auto& m=*it;
        result.append(code,pos,m.position()-pos);
        if(m[1].matched&&m[1].str()==old+".hpp")
            result+=m.str().substr(0,m.position(1)-m.position())+name+".hpp\"";
        else result+=m.str()==old?name:m.str();
        pos=m.position()+m.length();
    }
    return result+code.substr(pos);
}
void CreateWidget(const fs::path& dir,const std::string& name){
    if(!Writable(dir))throw std::runtime_error("Only Content and Source of the project can be changed");
    validate(name);
    const auto h=dir/(name+".hpp"),c=dir/(name+".cpp");
    create(h,"#pragma once\n#include \"PWidget/Widgets.hpp\"\n#include \"Core/ReflectionMarkers.hpp\"\n\n"
        "/** The tab \""+name+"\" of HudEditor. BPP::CreateWidget<"+name+">() builds it from memory. */\n"
        "BppClass()\nclass "+name+" : public BPP::UserWidget {\npublic:\n"
        "    // A member with the name and type of a widget in the tab is connected to it, for example:\n"
        "    //   BppProperty(BindWidget)\n    //   BPP::TextBlock* Title = nullptr;\n"
        "    // A function with this marker can be chosen for a button:\n"
        "    //   BppFunction()\n    //   void Apply();\n\n"
        "protected:\n    /** The widget appears on the screen. */\n    void NativeConstruct() override;\n"
        "    /** Every frame while it is visible. */\n    void NativeTick(float seconds) override;\n};\n");
    try{create(c,"#include \""+name+".hpp\"\n\nvoid "+name+"::NativeConstruct() {\n}\n\nvoid "+name+"::NativeTick(float seconds) {\n}\n");}
    catch(...){DeleteFileW(h.c_str());throw;}
}
// Only Content Browser's UserWidget template opts into generated members.
// Keep hand-written methods, comments and BindWidget declarations intact.
void UpdateHudBindings(const BPP::FHudDocument& document) {
    if (!FProject::Get().IsOpen()) return;
    const auto folder=fs::u8path(FProject::Get().Source("UI"));
    if (!Writable(folder)) return;
    const std::string begin="    // <BPP HUD variables>",end="    // </BPP HUD variables>";
    for(const auto& entry:document.Classes) {
        validate(entry.ClassName);
        const auto header=folder/(entry.ClassName+".hpp");
        if(!fs::exists(header)) continue;
        const auto original=read(header);
        auto code=original;
        const auto newline=code.find('\n');
        const std::string nl=newline!=code.npos && newline>0 && code[newline-1]=='\r'?"\r\n":"\n";
        const auto marker=code.find(begin);
        auto at=marker;
        if(marker!=code.npos){
            const auto stop=code.find(end,marker);
            if(stop==code.npos) throw std::runtime_error("Incomplete HUD variable block in "+entry.ClassName);
            code.erase(marker,stop+end.size()-marker);
        }else{
            if(code.find("of HudEditor. BPP::CreateWidget<")==code.npos) continue;
            const auto start=code.find("class "+entry.ClassName+" : public BPP::UserWidget");
            if(start==code.npos)continue;
            const auto access=code.find("public:",start);
            if(access==code.npos || access>=code.find("};",start))continue;
            at=code.find('\n',access);
            if(at==code.npos || code.find_first_not_of(" \t\r",access+7)!=at)continue;
            ++at;
        }
        const auto manual=std::regex_replace(code,std::regex(R"(//[^\n]*|/\*[\s\S]*?\*/)"),"");
        std::string block;
        for(const auto& r:document.PageRecords(entry.RootId)) {
            if(!r.bIsVariable || r.WidgetId==entry.RootId || r.Name.empty())continue;
            const auto* type=BPP::FindWidgetClass(r.TypeMarker);
            if(!type)continue;
            try {validate(r.Name);} catch(const std::runtime_error&){throw std::runtime_error("Invalid HUD variable name: "+r.Name);}
            if(std::regex_search(manual,std::regex("\\*\\s*"+r.Name+"\\s*[;={]")))continue;
            if(r.Name==entry.ClassName || r.Name=="NativeConstruct" || r.Name=="NativeTick" || r.Name=="NativeOnInitialized")
                throw std::runtime_error("Choose a different variable name: "+r.Name);
            block+="    BppProperty(BindWidgetOptional)"+nl+"    BPP::"+type->Name+"* "+r.Name+" = nullptr;"+nl;
        }
        if(block.empty() && marker==code.npos)continue;
        code.insert(at,begin+nl+block+end+(marker==code.npos?nl:""));
        if(code==original)continue;
        const auto temp=folder/(entry.ClassName+"."+std::to_string(GetCurrentProcessId())+".hudtmp");
        create(temp,code);
        if(read(header)!=original || !ReplaceFileW(header.c_str(),temp.c_str(),nullptr,0,nullptr,nullptr)){
            DeleteFileW(temp.c_str());
            throw std::runtime_error("Cannot update "+entry.ClassName+".hpp");
        }
    }
}

void CreateHud(const std::string& name) {
    validate(name);
    auto& project = FProject::Get();
    if (!project.IsOpen()) throw std::runtime_error("Open a project first");
    const auto folder = fs::u8path(project.Source("UI"));
    const auto file = BPP::ProjectHudFile();
    const auto content = fs::u8path(file).parent_path();
    for (const auto& dir : {folder, content}) {
        if (!Writable(dir.parent_path())) throw std::runtime_error("Invalid project folder");
        fs::create_directory(dir);
        if (!Writable(dir)) throw std::runtime_error("Invalid UI folder");
    }
    BPP::FHudDocument doc;
    const auto package = BPP::ProjectHudPackage();
    if (fs::exists(fs::u8path(package))) {
        BPP::FPackageReader reader;
        if (!reader.Open(package) || !BPP::HudRecord(reader)) throw std::runtime_error("ProjectHUD asset name already taken");
    }
    const auto source = fs::exists(fs::u8path(file)) ? file : package;
    if (fs::exists(fs::u8path(source))) {
        if (BPP::LoadHudDocument(source, doc) != BPP::HResult::SUCES) throw std::runtime_error("Cannot read project HUD");
        BPP::LoadHudNames(file, doc);
    }
    if (doc.FindClass(name) || BPP::FindWidgetClass(name) || BPP::FWidgetLibrary::Get().FindClass(name))
        throw std::runtime_error("This class already exists");
    uint32_t id = 2;
    for (const auto& r : doc.Records) id = (std::max)(id, r.WidgetId + 1);
    BPP::FHudSaveRecord root;
    root.WidgetId = id;
    root.TypeMarker = BPP::FindWidgetClass(std::string("UserWidget"))->Marker;
    root.VisibilityState = BPP::Visibility::SelfHitTestInvisible;
    root.AnchorMax = {1,1};
    root.Offsets = {0,0,0,0};
    auto canvas = root;
    canvas.WidgetId = id + 1;
    canvas.ParentId = id;
    canvas.TypeMarker = BPP::FindWidgetClass(std::string("CanvasPanel"))->Marker;
    doc.Classes.push_back({id,name,name,"UserWidget"});
    doc.Records.push_back(root);
    doc.Records.push_back(canvas);
    CreateWidget(folder,name);
    if (!BPP::SaveHudDocument(file,doc)) {
        if (!fs::exists(fs::u8path(file)) || BPP::LoadHudDocument(file,doc) != BPP::HResult::SUCES || !doc.FindClass(name)) {
            DeleteFileW((folder/(name+".cpp")).c_str());
            DeleteFileW((folder/(name+".hpp")).c_str());
        }
        throw std::runtime_error("Cannot save project HUD or asset package");
    }
}
void CreateClass(const fs::path& dir,const std::string& name,EKind kind){
    if(kind==EKind::Window){CreateWidget(dir,name);return;}
    if(!Writable(dir))throw std::runtime_error("Only Content and Source of the project can be changed");
    validate(name);
    const auto h=dir/(name+".hpp"),c=dir/(name+".cpp");
    const bool actor=kind!=EKind::Global,character=kind==EKind::Character;
    std::string header="#pragma once\n#include \"Gameplay/Game.hpp\"\n\nBppClass()\nclass "+name+" : public "+(character?"ACharacter":actor?"AActor":"BppScript")+" {\npublic:\n";
    std::string source="#include \""+name+".hpp\"\n\n";
    if(actor&&!character)header+="    /** Shown in Details, Scripts. */\n    BppProperty(Min=0, Max=50)\n    float Speed = 5;\n\n";
    if(actor){
        header+="protected:\n    /** Once when the game starts or the actor is spawned. */\n    void BeginPlay() override;\n    /** Every frame. */\n    void Tick(float DeltaTime) override;\n"
            "    /** Connect keys to functions. */\n    void SetupInput(FInputComponent& Input) override;\n"
            "    void OnHit(AActor* Other, const FHitResult& Hit) override;\n";
        const std::string base=character?"ACharacter":"";
        source+="void "+name+"::BeginPlay() {\n"+(character?"    ACharacter::BeginPlay();\n":"")+"}\n\nvoid "+name+"::Tick(float DeltaTime) {\n"+(character?"    ACharacter::Tick(DeltaTime);\n":"")+"}\n\n"
            "void "+name+"::SetupInput(FInputComponent& Input) {\n"+(character?"    ACharacter::SetupInput(Input);\n":"")+"    // Input.AddAction(\"Fire\", {EKeys::LeftMouseButton});\n    // Input.BindAction(\"Fire\", IE_Pressed, this, &"+name+"::Fire);\n}\n\n"
            "void "+name+"::OnHit(AActor* Other, const FHitResult& Hit) {\n}\n";
    }else{
        header+="    /** Once when the game starts. */\n    void OnStart() override;\n    /** Every frame. */\n    void OnUpdate(float DeltaTime) override;\n    void OnStop() override;\n";
        source+="void "+name+"::OnStart() {\n}\n\nvoid "+name+"::OnUpdate(float DeltaTime) {\n}\n\nvoid "+name+"::OnStop() {\n}\n";
    }
    create(h,header+"};\n");
    try{create(c,source);}catch(...){DeleteFileW(h.c_str());throw;}
}
void Change(const fs::path& dir,const std::string& old,const std::string& name){
    if(!Writable(dir))throw std::runtime_error("Only Content and Source of the project can be changed");
    if(old==name)return;
    const auto h=dir/(old+".hpp"),c=dir/(old+".cpp");
    std::string header,source;
    if(!name.empty())validate(name);
    if(old.empty()){
        header="#pragma once\n#include \"Core/Script.hpp\"\n\nBppClass()\nclass "+name+" : public BppScript {\npublic:\n    BppFunction()\n    void OnStart() override;\n    void OnUpdate(float dt) override;\n    void OnFixedUpdate(float dt) override;\n    void OnStop() override;\n};\n";
        source="#include \""+name+".hpp\"\n#include \"SceneEditor/SceneEditor.hpp\"\n\nvoid "+name+"::OnStart() {\n}\n\nvoid "+name+"::OnUpdate(float dt) {\n}\n\nvoid "+name+"::OnFixedUpdate(float dt) {\n}\n\nvoid "+name+"::OnStop() {\n}\n";
    }else{
        validate(old);
        header=read(h);source=read(c);
        if(!name.empty()){
            header=renameClass(header,old,name);
            source=renameClass(source,old,name);
        }
    }
    auto nh=dir/(name+".hpp"),nc=dir/(name+".cpp");
    if(!name.empty()){
        create(nh,header);
        try{create(nc,source);}catch(...){DeleteFileW(nh.c_str());throw;}
    }
    if(old.empty())return;
    try{
        // Keep the previous pair outside the build inputs, including on rename.
        auto backup=fs::u8path(FProject::Get().Trash(old+"-"+std::to_string(GetTickCount64())));
        if(!fs::create_directories(backup))throw std::runtime_error("Backup failed");
        fs::rename(h,backup/h.filename());
        try{fs::rename(c,backup/c.filename());}
        catch(...){fs::rename(backup/h.filename(),h);throw;}
    }catch(...){
        if(!name.empty()){DeleteFileW(nh.c_str());DeleteFileW(nc.c_str());}
        throw;
    }
}
}