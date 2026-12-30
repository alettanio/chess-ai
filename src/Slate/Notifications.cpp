#include "Slate/Notifications.hpp"
#include "Slate/Painter.hpp"
#include "Slate/Tree.hpp"
#include "PWidget/TextEdit.hpp"
#include <algorithm>

namespace BPP::Slate {
namespace {
constexpr float Gap = 8;
FSlateFontInfo Font(float size) { FSlateFontInfo font; font.Size = size; return font; }
glm::vec4 KindColor(ENotification kind) {
    switch (kind) {
        case ENotification::Success: return {.05f, .5f, .22f, 1};
        case ENotification::Warning: return {.75f, .4f, .03f, 1};
        case ENotification::Error: return {.7f, .06f, .05f, 1};
        default: return {.04f, .35f, .4f, 1};
    }
}
const char* KindIcon(ENotification kind) {
    switch (kind) {
        case ENotification::Success: return "success";
        case ENotification::Warning: return "warning";
        case ENotification::Error: return "error";
        case ENotification::Progress: return "progress";
        default: return "info";
    }
}
FRect ActionRect(const FNotificationManager::Item& item, FRect r) {
    const float width = MeasureTextWidth(item.info.ActionText, Font(12)) + 20;
    return {r.X + 38, r.Y + r.Height - 32, width, 24};
}

/** One widget draws all messages, so none of them needs its own layout. */
class SNotificationList final : public Widget {
public:
    explicit SNotificationList(FNotificationManager& manager) : manager(manager) {}
    bool IsInteractive() const override { return true; }
    FVector2D ComputeDesiredSize() const override {
        float height = 0;
        for (const auto& [handle, item] : manager.Sorted()) height += FNotificationManager::Height(*item) + Gap;
        return {FNotificationManager::Width, height};
    }
    template<class F> void Each(FRect area, F&& visit) const {
        float bottom = area.Y + area.Height;
        auto sorted = manager.Sorted();
        for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
            const float height = FNotificationManager::Height(*it->second);
            visit(it->first, *it->second, FRect{area.X, bottom - height, area.Width, height});
            bottom -= height + Gap;
        }
    }
    FReply OnMouseButtonDown(const FPointerEvent& e) override {
        FHandle hit;
        std::function<void()> action;
        Each(e.Geometry, [&](FHandle handle, const FNotificationManager::Item& item, FRect r) {
            if (!r.Contains(e.Position) || item.closing) return;
            hit = handle;
            if (!item.info.ActionText.empty() && ActionRect(item, r).Contains(e.Position)) action = item.info.Action;
        });
        if (!hit) return FReply::Unhandled();
        manager.Close(hit);
        if (action) action();
        return FReply::Handled();
    }
    FNotificationManager& manager;
};
void PaintNotifications(FPainter& p, SWidget& node, FRect area) {
    auto& list = static_cast<SNotificationList&>(*node.Source);
    list.Each(area, [&](FHandle, const FNotificationManager::Item& item, FRect r) {
        const float shown = std::clamp(item.shown.Value, 0.f, 1.f);
        r.X += (1 - shown) * 60;
        r.Y += item.position.Value;
        const auto accent = KindColor(item.info.Kind);
        p.Shadow(r, 5, 9, {0, 0, 0, .35f * shown});
        p.RoundedRect(r, 5, {.022f, .027f, .037f, shown});
        p.Outline(r, 5, 1, {.09f, .11f, .15f, shown});
        p.RoundedRect({r.X, r.Y, 4, r.Height}, 2, Fade(accent, shown));
        p.Icon({r.X + 14, r.Y + 10, 16, 16}, KindIcon(item.info.Kind), Fade(glm::mix(accent, glm::vec4(1), .25f), shown));
        p.TextIn({r.X + 38, r.Y + 8, r.Width - 66, 20}, item.info.Text, Font(13), {.85f, .88f, .93f, shown});
        float y = r.Y + 29;
        if (!item.info.SubText.empty()) { p.TextIn({r.X + 38, y, r.Width - 50, 17}, item.info.SubText, Font(11.5f), {.42f, .47f, .55f, shown}); y += 19; }
        if (item.info.Progress >= 0) {
            const FRect bar{r.X + 38, y + 4, r.Width - 54, 5};
            p.RoundedRect(bar, 2.5f, {.06f, .075f, .1f, shown});
            p.RoundedRect({bar.X, bar.Y, std::max(5.f, bar.Width * std::min(1.f, item.info.Progress)), bar.Height}, 2.5f, Fade(accent, shown));
        }
        if (!item.info.ActionText.empty()) {
            const auto button = ActionRect(item, r);
            p.RoundedRect(button, 4, {.05f, .065f, .09f, shown});
            p.Outline(button, 4, 1, {.12f, .15f, .2f, shown});
            p.TextIn(button, item.info.ActionText, Font(12), {.8f, .84f, .9f, shown}, 1);
        }
        p.Icon({r.X + r.Width - 24, r.Y + 9, 16, 16}, "close", {.4f, .45f, .52f, shown});
    });
}
}
struct FNotificationManager::Layer {
    UserWidget root;
    SNotificationList* list;
    CanvasPanelSlot* slot;
    explicit Layer(FNotificationManager& manager) : list(new SNotificationList(manager)), slot(root.AddChildToCanvas(list)) {
        root.VisibilityState = Visibility::SelfHitTestInvisible;
        slot->SetAnchors({1, 1, 1, 1});
        slot->SetAlignment({1, 1});
        slot->SetAutoSize(true);
    }
};
FNotificationManager& FNotificationManager::Get() {
    // The viewport is created first and therefore destroyed last.
    Viewport::Get();
    static FNotificationManager manager;
    return manager;
}
FNotificationManager::FNotificationManager() { RegisterWidgetPainter(typeid(SNotificationList), PaintNotifications); }
FNotificationManager::~FNotificationManager() = default;
float FNotificationManager::Height(const Item& item) {
    return 37.f + (item.info.SubText.empty() ? 0 : 19) + (item.info.Progress >= 0 ? 15 : 0) + (item.info.ActionText.empty() ? 0 : 32);
}
std::vector<std::pair<FHandle, FNotificationManager::Item*>> FNotificationManager::Sorted() {
    std::vector<std::pair<FHandle, Item*>> result;
    items.ForEach([&](FHandle handle, Item& item) { result.emplace_back(handle, &item); });
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.second->order < b.second->order; });
    return result;
}
FHandle FNotificationManager::Add(FNotificationInfo info) {
    // A flood of messages must not cover the window.
    auto sorted = Sorted();
    size_t open = 0;
    for (const auto& [handle, item] : sorted) open += !item->closing;
    for (const auto& [handle, item] : sorted) if (open >= 6 && !item->closing) { item->closing = true; --open; }
    Item item;
    item.info = std::move(info);
    item.shown.Target = 1;
    item.order = ++order;
    // Older messages start at their previous place and move up.
    const float space = Height(item) + Gap;
    for (const auto& [handle, other] : sorted) other->position.Value += space;
    const auto handle = items.Add(std::move(item));
    if (!layer) { layer = std::make_unique<Layer>(*this); layer->root.bToolPage = true; layer->root.AddToViewport(9000); }
    RequestRepaint();
    return handle;
}
FNotificationInfo* FNotificationManager::Find(FHandle handle) { auto* item = items.Get(handle); return item && !item->closing ? &item->info : nullptr; }
void FNotificationManager::SetProgress(FHandle handle, float progress, const std::string& subText) {
    auto* info = Find(handle);
    if (!info) return;
    info->Progress = std::clamp(progress, 0.f, 1.f);
    if (!subText.empty()) info->SubText = subText;
    RequestRepaint();
}
void FNotificationManager::Complete(FHandle handle, bool success, const std::string& text) {
    auto* item = items.Get(handle);
    if (!item) return;
    item->info.Kind = success ? ENotification::Success : ENotification::Error;
    item->info.Progress = -1;
    if (!text.empty()) item->info.Text = text;
    item->info.Duration = success ? 2.5f : 6.f;
    item->age = 0;
    RequestRepaint();
}
void FNotificationManager::Close(FHandle handle) { if (auto* item = items.Get(handle)) { item->closing = true; RequestRepaint(); } }
void FNotificationManager::Tick(float seconds) {
    if (!items.Num()) { layer.reset(); return; }
    layer->slot->SetPosition({-Offset.X, -Offset.Y});
    bool moving = false;
    float next = 1e9f;
    std::vector<FHandle> gone;
    for (const auto& [handle, item] : Sorted()) {
        item->age += seconds;
        if (item->info.Duration > 0 && !item->closing) {
            if (item->age >= item->info.Duration) item->closing = true;
            else next = std::min(next, item->info.Duration - item->age);
        }
        item->shown.Target = item->closing ? 0.f : 1.f;
        moving |= item->shown.Tick(seconds, 9);
        moving |= item->position.Tick(seconds, 9);
        if (item->closing && item->shown.Value <= .01f) gone.push_back(handle);
    }
    for (const auto handle : gone) {
        // Messages above the gap fall down smoothly.
        const auto* removed = items.Get(handle);
        const float space = Height(*removed) + Gap;
        const auto age = removed->order;
        for (const auto& [other, item] : Sorted()) if (item->order < age) item->position.Value -= space;
        items.Remove(handle);
    }
    if (moving || !gone.empty()) RequestRepaint();
    else if (next < 1e8f) RequestRepaint(next);
}
}
