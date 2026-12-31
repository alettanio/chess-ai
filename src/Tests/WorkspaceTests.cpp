#include "Core/Core.h"
#include "Core/Assets/Package.hpp"
#include "TextureEngine/TextureLoader.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
namespace fs=std::filesystem;
static LRESULT CALLBACK ToolProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    return DefWindowProcW(h,msg,w,l);
}
int main(){
    Nwxinit();
    int a=1,b=2;
    auto first=NwxCreateToolWindow(nullptr,1,1,ToolProc,&a);
    auto second=NwxCreateToolWindow(nullptr,1,1,ToolProc,&b);
    assert(first&&second&&first!=second);
    assert(GetWindowLongPtrW(first,GWLP_USERDATA)==LONG_PTR(&a));
    assert(GetWindowLongPtrW(second,GWLP_USERDATA)==LONG_PTR(&b));
    NwxDestroyWindow(first);
    MSG msg{};
    assert(IsWindow(second)&&!PeekMessageW(&msg,nullptr,WM_QUIT,WM_QUIT,PM_NOREMOVE));
    NwxDestroyWindow(second);
    fs::create_directories("build/check-bc7");
    // A picture without a pattern, so every block is different work.
    FImage image{512,512,{}};
    for(uint32_t i=0,random=1;i<512*512*4;++i){random=random*1664525u+1013904223u;image.Pixels.push_back(i%4==3?255:uint8_t((i/4%512)/4+(random>>25)));}
    const auto convert=[&]{BPP::FPackageWriter package;return AddTexture(package,"Picture",image)&&package.Save("build/check-bc7/Picture.bppasset");};
    NwxSetWorkers(0);
    assert(convert());
    auto bytes=NwxReadFile("build/check-bc7/Picture.bppasset");
    NwxSetWorkers(NwxWorkerLimit()+1);
    assert(NwxWorkers()==NwxWorkerLimit());
    assert(convert());
    assert(!bytes.empty()&&bytes==NwxReadFile("build/check-bc7/Picture.bppasset"));
    std::cout<<"Two independent windows and BC7 match on "<<NwxWorkers()<<" workers.\n";
    NwxDestroy();
}
