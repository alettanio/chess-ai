#pragma once
#include "Engine/Hud/hud.hpp"
#include <algorithm>
namespace PopupLayouts {
// Order matches StudioUI::Tool. Each tool owns a separate block of 32-bit widget IDs.
constexpr uint32_t First=4000, Stride=100;
constexpr unsigned Count=5;
constexpr uint32_t bases[]={0,2000,2020,2040,2080,2100,4000,4100,4200,4300,4400};
constexpr const char* names[]={"HUD","File","Add","Mesh","Light","Camera","Settings","Import","Textures","Help","Scripts"};
constexpr unsigned Tabs=sizeof(bases)/sizeof(*bases);
/** @brief Keep 32-bit custom window IDs (50000..62799) stable across deletion, save and undo. */
constexpr uint32_t CustomFirst=50000;
constexpr unsigned CustomCount=128, OpenFirst=1000;
constexpr uint32_t Base(unsigned page){
    return page<Tabs?bases[page]:static_cast<uint32_t>(CustomFirst+(page-Tabs)*Stride);
}
constexpr bool Custom(uint32_t id){
    return id>=CustomFirst&&id<static_cast<uint32_t>(CustomFirst)+CustomCount*Stride;
}
inline unsigned Page(uint32_t id){
    if(Custom(id))return Tabs+(id-CustomFirst)/Stride;
    for(unsigned i=1;i<Tabs;++i)
        if(id>=bases[i]&&id<bases[i]+(i<6?20u:Stride))return i;
    return 0;
}
inline bool Expand(std::vector<BPP::FHudSaveRecord>& records){
    auto has=[&](uint32_t id){return std::any_of(records.begin(),records.end(),[&](auto& r){return r.WidgetId==id;});};
    if(!has(First)||has(static_cast<uint32_t>(First+Stride)))return false;
    // Only the original unexpanded layout used absolute local coordinates.
    for(auto& r:records)if(r.WidgetId==First&&r.AnchorMin.X==.5f)return false;
    std::vector<BPP::FHudSaveRecord> layout;
    for(auto& r:records)if(r.WidgetId>=First&&r.WidgetId<=First+36){
        // Legacy widgets used local offsets relative to the runtime window center.
        r.AnchorMin=r.AnchorMax={.5f,.5f};
        r.Offsets.Left-=320;r.Offsets.Top-=177;
        layout.push_back(r);
    }
    for(unsigned t=1;t<Count;t++)for(auto r:layout){
        r.WidgetId=static_cast<uint32_t>(r.WidgetId+Stride*t);
        if(r.ParentId>=First)r.ParentId=static_cast<uint32_t>(r.ParentId+Stride*t);
        if(r.WidgetId%Stride==4)r.Text=names[6+t];
        if(!has(r.WidgetId))records.push_back(std::move(r));
    }
    return true;
}
}
