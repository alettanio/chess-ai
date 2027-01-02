// Everything a scene contains, put aside while another one is open.
#define GLM_FORCE_RADIANS
#include "SceneEditor/SceneEditor.hpp"
#include <set>

namespace BPP::SceneEditor {
struct FSceneState {
    Scene::Snapshot content;
    std::vector<Scene::Snapshot> undo, redo;
    Camera camera;
    Physics::Settings physics;
    glm::vec3 gravity{0, -9.81f, 0};
    uint64_t changes = 0;
    /** Prefabs as they were, so instances notice when they have changed since then. */
    std::vector<std::pair<std::string, std::shared_ptr<const FJson>>> prefabs;
};
std::shared_ptr<FSceneState> Scene::Stash() {
    Finish(false);
    auto state = std::make_shared<FSceneState>();
    state->content = Capture();
    state->undo = std::move(undo);
    state->redo = std::move(redo);
    state->camera = camera;
    state->physics = physics;
    state->gravity = gravity;
    state->changes = changes;
    std::set<std::string> known;
    for (const auto& c : components) if (!c.prefab.asset.empty() && known.insert(c.prefab.asset).second) state->prefabs.emplace_back(c.prefab.asset, PrefabParts(c.prefab.asset));
    Clear();
    return state;
}
void Scene::Clear() {
    Finish(true);
    undo.clear();
    redo.clear();
    hasPlayState = false;
    objects.clear(); names.clear(); components.clear();
    attachments.clear(); prefabCache.clear();
    contacts.clear(); beginContacts.clear(); touching.clear(); synced.clear();
    world.Clear();
    environment = {};
    partition = {};
    physics = {};
    gravity = {0, -9.81f, 0};
    const auto old = camera;
    camera = {};
    camera.CopyPreferences(old);
    active = preview = -1;
    playing = false;
    time = 0;
    changes = 0;
    ClearBodies();
    ClearNavigation();
    softMeshes.clear();
    geometryDirty = dataDirty = true;
}
void Scene::Unstash(std::shared_ptr<FSceneState> state) {
    if (!state) return;
    Clear();
    Restore(state->content);
    undo = std::move(state->undo);
    redo = std::move(state->redo);
    const auto old = camera;
    camera = state->camera;
    // Preferences may have been changed in the meantime.
    camera.CopyPreferences(old);
    physics = state->physics;
    gravity = state->gravity;
    changes = state->changes;
    for (const auto& [asset, before] : state->prefabs) if (before && !EqualJson(*before, *PrefabParts(asset))) UpdatePrefabs(asset, *before);
}
}
