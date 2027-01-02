#pragma once
/*
 * Levels that are larger than the memory. The editor divides them into cells (Details > Scene > Large world). During a game this
 * subsystem reads the cells near the sources in the background, places them in small steps and removes them again.
 *
 *     UWorldPartition::Get()->OnCellLoaded.Add([](const FPartitionCell& Cell) { ... });
 *     Airplane->AddComponent<UStreamingSourceComponent>()->Scale = 3;      // also loads around this actor, three times as far
 */
#include "Gameplay/Components.hpp"
#include "Gameplay/Framework.hpp"
#include "SceneEditor/Partition.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Cells near this actor are loaded. Without any source the player or the camera is one. */
BppClass(Category="World")
class BPP_GAMEPLAY UStreamingSourceComponent : public UActorComponent {
public:
    /** Multiplies the distances of the level. */
    BppProperty(Min=0, Max=100, Category="Streaming")
    float Scale = 1;
};
/** @brief A prefab that only exists while a source is near, for example the inside of a house. */
BppClass(Category="World")
class BPP_GAMEPLAY UStreamingVolumeComponent : public UActorComponent {
public:
    BppProperty(Category="Streaming")
    TAssetRef<EAssetType::Prefab> Prefab;
    /** Distance from the box of this actor at which it is loaded. 0 means that a source has to be inside. */
    BppProperty(Min=0, Max=100000, Category="Streaming")
    float Distance = 0;
    /** Extra distance before it is removed again. */
    BppProperty(Min=0, Max=10000, Category="Streaming")
    float Reserve = 5;
    /** Keep it once it was loaded. */
    BppProperty(Category="Streaming")
    bool bStayLoaded = false;
    BppFunction(Category="Streaming")
    bool IsLoaded() const { return loaded; }
private:
    friend class UWorldPartition;
    bool loaded = false;
};
enum class ECellState : uint8_t { Unloaded, Reading, Placing, Loaded, Removing };

BppClass(Category="World")
class BPP_GAMEPLAY UWorldPartition : public UWorldSubsystem {
public:
    static UWorldPartition* Get();
    TMulticastDelegate<const FPartitionCell&> OnCellLoaded;
    TMulticastDelegate<const FPartitionCell&> OnCellUnloaded;
    /** All places of the world were moved by this much, because the camera was far from the middle. Correct stored places by subtracting it. */
    TMulticastDelegate<FVector> OnOriginShifted;

    /** @brief Load everything that is needed at a place now, for example before the player is moved there. */
    void LoadNow(const FVector& Location);
    BppFunction(Category="World")
    bool IsBusy() const;
    BppFunction(Category="World")
    int NumLoaded() const;
    /** @brief Move the world, so this place becomes the middle. */
    void MoveOrigin(const FVector& NewMiddle);
    /** @brief Present place of the original middle of the level. Place + Origin is the place on the map. */
    FVector GetOrigin() const { return {float(origin.x), float(origin.y), float(origin.z)}; }
    ECellState StateOf(size_t Cell) const { return Cell < entries.size() ? entries[Cell].state : ECellState::Unloaded; }
    /** @brief Boxes of the cells for the editor: green is loaded, yellow is on its way, gray shows its simple model. */
    void DebugShapes(std::vector<OverlayShape>& Shapes) const;
protected:
    void Initialize() override;
    void Tick(float DeltaTime) override;
private:
    struct FEntry {
        int cell = -1;                      ///< In the partition, or -1 for a volume.
        uint32_t volume = 0;
        std::string asset, distant;
        glm::dvec3 low{0}, high{0}, middle{0};      ///< On the map, without the shift of the origin.
        ECellState state = ECellState::Unloaded;
        bool wanted = false, wantsDistant = false;
        TTask<std::shared_ptr<const FJson>> read;
        BPP::SceneEditor::FPlacement placement;
        std::vector<uint32_t> uids, simple;
    };
    std::vector<FEntry> entries;
    glm::dvec3 origin{0};
    float look = 0;
    bool started = false;
    std::vector<std::pair<glm::dvec3, float>> Sources() const;
    void Choose();
    void Work(float milliseconds, bool wait);
    void ShowDistant(FEntry& entry, bool show);
    void Finish(FEntry& entry);
    void Drop(FEntry& entry);
};
