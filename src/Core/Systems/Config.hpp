#pragma once
/*
 * Settings in JSON files with three layers. A later layer only contains what differs:
 * Engine/Config, then Config of the project, then Saved/Config of the person who plays.
 *
 *     auto& Waves = FConfig::File("Waves");                        // Waves.json of every layer
 *     const int Count = Waves.Get("Enemies/Count", 5);
 *     Waves.Set("Enemies/Count", 8);                               // written to Saved/Config by Save()
 *     Waves.OnChanged = [](const std::string& Key) { ... };
 */
#include "Core/Api.hpp"
#include "Core/Json.hpp"
#include "Core/Types.hpp"
#include <functional>
#include <string>

class BPP_CORE FConfig {
public:
    enum class ELayer : uint8_t { Engine, Project, Player };
    /** @brief The settings with this name. They are read once. */
    static FConfig& File(const std::string& Name);
    /** @brief Forget all files, for example when another project opens. */
    static void Forget();

    /** @brief Value of the last layer that has it. The path of a value uses '/'. */
    const FJson& Find(const std::string& Path) const;
    template<class T> T Get(const std::string& Path, T Default) const { const auto& json = Find(Path); if (!json.IsNull()) TBppJson<T>::From(json, Default); return Default; }
    std::string Get(const std::string& Path, const char* Default) const { return Get<std::string>(Path, Default); }
    template<class T> void Set(const std::string& Path, const T& Value, ELayer Layer = ELayer::Player) { SetJson(Path, TBppJson<T>::To(Value), Layer); }
    void Set(const std::string& Path, const char* Value, ELayer Layer = ELayer::Player) { SetJson(Path, FJson(Value), Layer); }
    void SetJson(const std::string& Path, FJson Value, ELayer Layer = ELayer::Player);
    /** @brief Return to the value of the layers below. */
    void Reset(const std::string& Path, ELayer Layer = ELayer::Player);
    /** @brief Write the changed layers. */
    bool Save();
    /** @brief Read the files again. Values that were set and not saved are lost. */
    void Reload();
    /** Called with the path after a value was set or reset. An empty path means everything. */
    std::function<void(const std::string&)> OnChanged;
private:
    std::string name;
    FJson layers[3], merged;
    bool changed[3]{};
    std::string PathOf(ELayer layer) const;
    void Merge();
};
