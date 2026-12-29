#include "App/ScriptFiles.hpp"
#include <cassert>
#include <fstream>
namespace fs=std::filesystem;
int main(){
    using ScriptFiles::Change;
    fs::path dir="Engine/Content/Sub";
    if(!fs::create_directories(dir))return 2; // run only in a fresh test directory
    auto rejected=[&](fs::path p,std::string name){
        try{Change(p,"",name);}catch(const std::exception&){return true;}
        return false;
    };
    assert(rejected("Engine","Outside"));
    assert(rejected(dir,"../Outside"));
    assert(rejected(dir,"class"));
    assert(rejected(dir,"COM1"));
    Change(dir,"","TestScript");
    assert(rejected(dir,"TestScript"));
    std::ofstream(dir/"TestScript.cpp",std::ios::app)<<"\n// TestScript preserve custom code\nconst char* label = \"TestScript\";\n";
    Change(dir,"TestScript","DemoScript");
    assert(!fs::exists(dir/"TestScript.hpp")&&!fs::exists(dir/"TestScript.cpp"));
    std::ifstream in(dir/"DemoScript.cpp");
    std::string source((std::istreambuf_iterator<char>(in)),{});
    assert(source.find("preserve custom code")!=source.npos);
    assert(source.find("// TestScript preserve")!=source.npos);
    assert(source.find("\"TestScript\"")!=source.npos);
    assert(source.find("\"DemoScript.hpp\"")!=source.npos);
    assert(source.find("DemoScript::OnStart")!=source.npos);
    assert(source.find("DemoScript::OnFixedUpdate")!=source.npos);
    assert(source.find("DemoScript::OnStop")!=source.npos);
    Change(dir,"","RemoveMe");
    Change(dir,"RemoveMe","");
    assert(!fs::exists(dir/"RemoveMe.hpp")&&!fs::exists(dir/"RemoveMe.cpp"));
}