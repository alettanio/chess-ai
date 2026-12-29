#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace BPP::Physics {
struct Aabb {
    glm::vec3 Min{0}, Max{0};
    bool Overlaps(const Aabb& o) const {
        return Min.x <= o.Max.x && Max.x >= o.Min.x && Min.y <= o.Max.y && Max.y >= o.Min.y && Min.z <= o.Max.z && Max.z >= o.Min.z;
    }
    bool Contains(const Aabb& o) const { return glm::all(glm::lessThanEqual(Min, o.Min)) && glm::all(glm::greaterThanEqual(Max, o.Max)); }
    Aabb Union(const Aabb& o) const { return {glm::min(Min, o.Min), glm::max(Max, o.Max)}; }
    float Area() const { const auto d = Max - Min; return 2 * (d.x * d.y + d.y * d.z + d.z * d.x); }
    /** @brief Distance at which a ray enters the box, or a negative number for a miss. */
    float Enter(glm::vec3 origin, glm::vec3 inverse, float length) const {
        const glm::vec3 a = (Min - origin) * inverse, b = (Max - origin) * inverse;
        const glm::vec3 low = glm::min(a, b), high = glm::max(a, b);
        const float enter = std::max({low.x, low.y, low.z, 0.f}), leave = std::min({high.x, high.y, high.z, length});
        return enter <= leave ? enter : -1.f;
    }
};

/**
 * @brief Dynamic bounding volume tree.
 *
 * Leaves are enlarged by a margin, so a slowly moving object changes the tree only once in a while.
 * New leaves go where the total surface grows least, and rotations keep the tree balanced.
 */
class AabbTree {
public:
    static constexpr int32_t Null = -1;
    float Margin = 0.08f;

    int32_t Insert(const Aabb& box, uint32_t user) {
        const auto leaf = Allocate();
        nodes[size_t(leaf)].box = Fat(box, glm::vec3(0));
        nodes[size_t(leaf)].user = user;
        nodes[size_t(leaf)].height = 0;
        InsertLeaf(leaf);
        ++count;
        return leaf;
    }
    void Remove(int32_t leaf) { RemoveLeaf(leaf); Release(leaf); --count; }
    /**
     * @brief Move a leaf. Returns false while the object is still inside its enlarged box.
     * @param motion Expected movement. The box is extended in that direction.
     */
    bool Move(int32_t leaf, const Aabb& box, glm::vec3 motion = glm::vec3(0)) {
        const auto& old = nodes[size_t(leaf)].box;
        if (old.Contains(box)) {
            // A box that became much too large would produce false pairs forever.
            const Aabb limit{box.Min - glm::vec3(Margin * 4) - glm::abs(motion) * 4.f, box.Max + glm::vec3(Margin * 4) + glm::abs(motion) * 4.f};
            if (limit.Contains(old)) return false;
        }
        RemoveLeaf(leaf);
        nodes[size_t(leaf)].box = Fat(box, motion);
        InsertLeaf(leaf);
        return true;
    }
    uint32_t User(int32_t leaf) const { return nodes[size_t(leaf)].user; }
    void SetUser(int32_t leaf, uint32_t user) { nodes[size_t(leaf)].user = user; }
    size_t Num() const { return count; }
    int32_t Height() const { return root == Null ? 0 : nodes[size_t(root)].height; }
    void Clear() { nodes.clear(); root = free = Null; count = 0; }

    /** @brief Visit users of leaves that overlap the box. Return false from the callback to stop. */
    template<class F> void Query(const Aabb& box, F&& visit) const {
        Stack stack;
        stack.Push(root);
        while (!stack.Empty()) {
            const auto index = stack.Pop();
            if (index == Null) continue;
            const auto& node = nodes[size_t(index)];
            if (!node.box.Overlaps(box)) continue;
            if (node.IsLeaf()) { if (!visit(node.user)) return; }
            else { stack.Push(node.child[0]); stack.Push(node.child[1]); }
        }
    }
    /**
     * @brief Visit leaves hit by a ray, near branches first.
     * The callback receives the user value and the current length and returns the new length.
     */
    template<class F> void Raycast(glm::vec3 origin, glm::vec3 direction, float length, F&& visit) const {
        glm::vec3 inverse;
        for (int i = 0; i < 3; ++i) inverse[i] = std::abs(direction[i]) > 1e-12f ? 1.f / direction[i] : std::copysign(1e12f, direction[i]);
        Stack stack;
        stack.Push(root);
        while (!stack.Empty()) {
            const auto index = stack.Pop();
            if (index == Null) continue;
            const auto& node = nodes[size_t(index)];
            if (node.box.Enter(origin, inverse, length) < 0) continue;
            if (node.IsLeaf()) { length = visit(node.user, length); continue; }
            const float a = nodes[size_t(node.child[0])].box.Enter(origin, inverse, length), b = nodes[size_t(node.child[1])].box.Enter(origin, inverse, length);
            const bool firstNear = a >= 0 && (b < 0 || a <= b);
            if (firstNear) { if (b >= 0) stack.Push(node.child[1]); stack.Push(node.child[0]); }
            else { if (a >= 0) stack.Push(node.child[0]); if (b >= 0) stack.Push(node.child[1]); }
        }
    }
    /** @brief Check links, heights and boxes. Used by tests. */
    bool Validate() const { size_t leaves = 0; return root == Null ? count == 0 : Check(root, Null, leaves) && leaves == count; }
private:
    struct Node {
        Aabb box;
        int32_t parent = Null, child[2] = {Null, Null}, height = 0;
        uint32_t user = 0;
        bool IsLeaf() const { return child[0] == Null; }
    };
    /** @brief Traversal stack that needs no heap for trees of a normal size. */
    struct Stack {
        int32_t fixed[128];
        size_t size = 0;
        std::vector<int32_t> more;
        void Push(int32_t v) { if (size < 128) fixed[size++] = v; else more.push_back(v); }
        int32_t Pop() { if (!more.empty()) { const auto v = more.back(); more.pop_back(); return v; } return fixed[--size]; }
        bool Empty() const { return !size; }
    };
    std::vector<Node> nodes;
    int32_t root = Null, free = Null;
    size_t count = 0;

    Aabb Fat(const Aabb& box, glm::vec3 motion) const {
        Aabb fat{box.Min - glm::vec3(Margin), box.Max + glm::vec3(Margin)};
        fat.Min += glm::min(motion * 2.f, glm::vec3(0));
        fat.Max += glm::max(motion * 2.f, glm::vec3(0));
        return fat;
    }
    Node& At(int32_t i) { return nodes[size_t(i)]; }
    int32_t Allocate() {
        if (free == Null) { nodes.emplace_back(); return int32_t(nodes.size()) - 1; }
        const auto index = free;
        free = At(index).parent;
        At(index) = Node{};
        return index;
    }
    void Release(int32_t index) { At(index) = Node{}; At(index).parent = free; At(index).height = -1; free = index; }
    void InsertLeaf(int32_t leaf) {
        At(leaf).parent = Null;
        if (root == Null) { root = leaf; return; }
        const auto box = At(leaf).box;
        auto index = root;
        while (!At(index).IsLeaf()) {
            const float area = At(index).box.Area(), combined = At(index).box.Union(box).Area();
            // Cost of a new parent here, against passing the growth down to a child.
            const float here = 2 * combined, inherited = 2 * (combined - area);
            float cost[2];
            for (int i = 0; i < 2; ++i) {
                const auto& child = At(At(index).child[i]);
                cost[i] = child.box.Union(box).Area() - (child.IsLeaf() ? 0 : child.box.Area()) + inherited;
            }
            if (here < cost[0] && here < cost[1]) break;
            index = At(index).child[cost[0] <= cost[1] ? 0 : 1];
        }
        const auto sibling = index, parent = Allocate(), old = At(sibling).parent;
        At(parent).parent = old;
        At(parent).box = box.Union(At(sibling).box);
        At(parent).height = At(sibling).height + 1;
        At(parent).child[0] = sibling;
        At(parent).child[1] = leaf;
        At(sibling).parent = At(leaf).parent = parent;
        if (old == Null) root = parent; else At(old).child[At(old).child[0] == sibling ? 0 : 1] = parent;
        Refit(parent);
    }
    void RemoveLeaf(int32_t leaf) {
        if (leaf == root) { root = Null; return; }
        const auto parent = At(leaf).parent, above = At(parent).parent;
        const auto sibling = At(parent).child[At(parent).child[0] == leaf ? 1 : 0];
        At(sibling).parent = above;
        if (above == Null) root = sibling;
        else { At(above).child[At(above).child[0] == parent ? 0 : 1] = sibling; }
        Release(parent);
        if (above != Null) Refit(above);
    }
    void Refit(int32_t index) {
        while (index != Null) {
            index = Balance(index);
            auto& node = At(index);
            const auto &a = At(node.child[0]), &b = At(node.child[1]);
            node.height = 1 + std::max(a.height, b.height);
            node.box = a.box.Union(b.box);
            index = node.parent;
        }
    }
    /** @brief Rotate the taller child up when the heights differ by more than one. */
    int32_t Balance(int32_t a) {
        if (At(a).IsLeaf() || At(a).height < 2) return a;
        const int difference = At(At(a).child[1]).height - At(At(a).child[0]).height;
        if (difference >= -1 && difference <= 1) return a;
        const int high = difference > 0 ? 1 : 0;
        const auto up = At(a).child[high];
        const auto left = At(up).child[0], right = At(up).child[1];
        // The taller grandchild stays with the raised node, the other one moves down.
        const bool keepLeft = At(left).height > At(right).height;
        const auto keep = keepLeft ? left : right, give = keepLeft ? right : left;
        At(up).child[0] = a;
        At(up).child[1] = keep;
        At(up).parent = At(a).parent;
        At(a).parent = up;
        if (At(up).parent == Null) root = up;
        else { auto& above = At(At(up).parent); above.child[above.child[0] == a ? 0 : 1] = up; }
        At(a).child[high] = give;
        At(give).parent = a;
        const auto other = At(a).child[1 - high];
        At(a).box = At(other).box.Union(At(give).box);
        At(a).height = 1 + std::max(At(other).height, At(give).height);
        return up;
    }
    bool Check(int32_t index, int32_t parent, size_t& leaves) const {
        const auto& node = nodes[size_t(index)];
        if (node.parent != parent) return false;
        if (node.IsLeaf()) { ++leaves; return node.height == 0; }
        const auto &a = nodes[size_t(node.child[0])], &b = nodes[size_t(node.child[1])];
        return node.height == 1 + std::max(a.height, b.height) && node.box.Contains(a.box) && node.box.Contains(b.box)
            && Check(node.child[0], index, leaves) && Check(node.child[1], index, leaves);
    }
};
}
