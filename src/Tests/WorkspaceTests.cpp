#include "Core/Core.h"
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
    NwxSetWorkers(0);
    assert(ConvertAndSaveTextureBC7("huj.png","build/check-bc7"));
    auto bytes=NwxReadFile("build/check-bc7/huj.bc7");
    NwxSetWorkers(NwxWorkerLimit()+1);
    assert(NwxWorkers()==NwxWorkerLimit());
    assert(ConvertAndSaveTextureBC7("huj.png","build/check-bc7"));
    assert(!bytes.empty()&&bytes==NwxReadFile("build/check-bc7/huj.bc7"));
    std::cout<<"Two independent windows and BC7 match on "<<NwxWorkers()<<" workers.\n";
    NwxDestroy();
}
