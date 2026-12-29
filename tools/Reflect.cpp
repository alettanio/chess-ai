#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <set>
namespace fs=std::filesystem;
int main() try {
    fs::create_directories("Engine/Content");
    std::ofstream out("build/Content.generated.cpp"), rsp("build/content.rsp");
    out.exceptions(std::ios::failbit|std::ios::badbit);
    rsp.exceptions(std::ios::failbit|std::ios::badbit);
    out<<"#include \"Core/Script.hpp\"\n";
    std::set<std::string> names;
    const std::regex comments(R"(//[^\n]*|/\*[\s\S]*?\*/|"(\\.|[^"\\])*")");
    const std::regex marker(R"(\bBppClass\s*\(\s*\))");
    const std::regex cls(R"(\bBppClass\s*\(\s*\)\s*class\s+(\w+)\s*(final\s*)?:\s*public\s+BppScript\b)");
    const std::regex fn(R"(\bBppFunction\s*\(\s*\)\s*void\s+(\w+)\s*\()");
    std::set<fs::path> paths;
    if(GetFileAttributesW(L"Engine/Content") & FILE_ATTRIBUTE_REPARSE_POINT)
        throw std::runtime_error("Invalid Content root");
    for(auto it=fs::recursive_directory_iterator("Engine/Content");it!=fs::recursive_directory_iterator();++it){
        if(GetFileAttributesW(it->path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT){it.disable_recursion_pending();continue;}
        if(it->is_regular_file())paths.insert(it->path());
    }
    for(auto& path:paths){
        auto file=path.generic_string();
        if(path.extension()==".cpp")rsp<<'"'<<file<<"\"\n";
        if(path.extension()!=".hpp")continue;
        std::ifstream in(path);
        if(!in)throw std::runtime_error(file);
        std::string source((std::istreambuf_iterator<char>(in)),{});
        source=std::regex_replace(source,comments," ");
        if(!std::regex_search(source,marker))continue;
        std::smatch m;
        if(!std::regex_search(source,m,cls)||std::regex_search(m.suffix().str(),marker))
            throw std::runtime_error(file+": expected one BppClass() class Name : public BppScript");
        std::string name=m[1];
        if(!names.insert(name).second)throw std::runtime_error("Duplicate class "+name);
        out<<"#include \"../"<<file<<"\"\nnamespace {\nBppClass meta_"<<name<<"(\""<<name<<"\");\n"
           <<"BppClassAutoRegistrar reg_"<<name<<"(&meta_"<<name<<");\n";
        for(std::sregex_iterator i(source.begin(),source.end(),fn),end;i!=end;++i){
            std::string method=(*i)[1];
            out<<"BppFunctionAutoRegistrar fn_"<<name<<"_"<<method<<"(&meta_"<<name<<",\""<<method
               <<"\",[](void* obj,void* args){ BppInvokeExecAdapter<"<<name<<">(obj,args,&"<<name<<"::"<<method<<"); });\n";
        }
        out<<"}\n";
    }
    out<<"BppScripts CreateScripts(){ BppScripts scripts;\n";
    for(auto& name:names)out<<"scripts.emplace_back(std::make_unique<"<<name<<">());\n";
    out<<"return scripts; }\n";
    out.close();rsp.close();
    std::cout<<"Content classes: "<<names.size()<<std::endl;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}