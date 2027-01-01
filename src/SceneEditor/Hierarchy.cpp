// Parents and children. The renderer and physics know only places in the world, so children are moved after their parents.
#include "SceneEditor/SceneEditor.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>

namespace BPP::SceneEditor {
int Scene::ParentOf(int i) const { return i < 0 || i >= int(components.size()) || !components[size_t(i)].parent ? -1 : IndexOf(components[size_t(i)].parent); }
std::vector<int> Scene::ChildrenOf(int i) const {
    std::vector<int> found;
    if (i < 0 || i >= int(components.size()) || !components[size_t(i)].uid) return found;
    for (size_t k = 0; k < components.size(); ++k) if (components[k].parent == components[size_t(i)].uid) found.push_back(int(k));
    return found;
}
std::vector<int> Scene::TreeOf(int i) const {
    std::vector<int> all;
    if (i < 0 || i >= int(components.size())) return all;
    all.push_back(i);
    // A damaged file could contain a circle, so nothing is added twice.
    for (size_t k = 0; k < all.size(); ++k) for (const int child : ChildrenOf(all[k])) if (std::find(all.begin(), all.end(), child) == all.end()) all.push_back(child);
    return all;
}
bool Scene::SetParent(int child, int parent) {
    if (child < 0 || child >= int(components.size()) || parent >= int(components.size()) || child == parent) return false;
    EnsureIds();
    const auto tree = TreeOf(child);
    if (parent >= 0 && std::find(tree.begin(), tree.end(), parent) != tree.end()) return false;
    components[size_t(child)].parent = parent < 0 ? 0 : components[size_t(parent)].uid;
    UpdateHierarchy();
    return true;
}
void Scene::UpdateHierarchy() {
    size_t count = 0;
    for (const auto& component : components) count += component.parent != 0;
    if (!count) { attachments.clear(); return; }
    // Parents come before their children.
    std::vector<int> order;
    order.reserve(count);
    std::vector<int8_t> state(components.size());
    std::vector<int> path;
    for (int i = 0; i < int(components.size()); ++i) {
        for (int k = i; k >= 0 && !state[size_t(k)]; k = ParentOf(k)) { state[size_t(k)] = 1; path.push_back(k); }
        for (; !path.empty(); path.pop_back()) if (components[size_t(path.back())].parent) order.push_back(path.back());
    }
    std::vector<FAttachment> next;
    next.reserve(count);
    for (const int i : order) {
        auto& component = components[size_t(i)];
        const int p = IndexOf(component.parent);
        if (p < 0) { component.parent = 0; continue; }
        auto& own = objects[size_t(i)].data;
        const auto& above = objects[size_t(p)].data;
        const auto known = std::find_if(attachments.begin(), attachments.end(), [&](const auto& a) { return a.child == component.uid && a.parent == component.parent; });
        auto link = known == attachments.end() ? FAttachment{component.uid, component.parent} : *known;
        const bool moved = known == attachments.end() || own.position != link.position || own.rotation != link.rotation || own.scale != link.scale;
        const bool parentMoved = known != attachments.end() && (above.position != link.parentPosition || above.rotation != link.parentRotation || above.scale != link.parentScale);
        const auto turn = glm::quat(glm::radians(above.rotation));
        // Moved together, for example while both are selected: the new places are right already.
        if (parentMoved && !moved) {
            own.position = above.position + turn * (link.localPosition * above.scale);
            own.rotation = glm::degrees(glm::eulerAngles(turn * link.localRotation));
            own.scale = glm::clamp(link.localScale * above.scale, glm::vec3(.001f), glm::vec3(1000.f));
            Wake(i);
        } else if (moved || parentMoved) {
            const auto back = glm::conjugate(turn);
            link.localPosition = back * (own.position - above.position) / above.scale;
            link.localRotation = back * glm::quat(glm::radians(own.rotation));
            link.localScale = own.scale / above.scale;
        }
        link.position = own.position; link.rotation = own.rotation; link.scale = own.scale;
        link.parentPosition = above.position; link.parentRotation = above.rotation; link.parentScale = above.scale;
        next.push_back(link);
    }
    attachments = std::move(next);
}
}
