#pragma once
#include "Engine/Hud/WidgetLibrary.hpp"

namespace BPP {
// Store the reference and the instance's sparse overrides in the existing typed property stream.
// IDs remain stable when a variable is renamed, and are scoped by the referenced class.
inline std::string HudClassRef(const FHudSaveRecord& record) {
    for (const auto& [key,value] : record.Props) if (key=="@class") return value.AsString();
    return {};
}
inline std::string HudOverridePrefix(uint32_t id) { return "@var/"+std::to_string(id)+"/"; }
inline bool HudInstanceKey(const std::string& key) { return key=="@class" || key.rfind("@var/",0)==0; }

// Resolve nested layouts from the current unsaved document without starting game code.
BPP_ENGINE std::unique_ptr<UserWidget> CreateDesignWidget(const std::vector<FHudSaveRecord>& records, const FHudDocument& document);
}
