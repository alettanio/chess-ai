#include "App/UI/PickerMenu.hpp"
#include <algorithm>
#include <cctype>
using namespace BPP;

namespace {
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
}
void PickerMenu::Setup(const std::string& title, std::vector<FPickerItem> list, std::function<void(const std::string&)> callback) {
    Caption->Text = title;
    items = std::move(list);
    chosen = std::move(callback);
    BuildRows();
}
void PickerMenu::BuildRows() {
    const auto wanted = Lower(SearchBox->Text);
    rows.clear();
    List->Items.clear();
    List->ItemIcons.clear();
    List->Depths.clear();
    const auto add = [&](const std::string& text, const std::string& icon, int item) { List->Items.push_back(text); List->ItemIcons.push_back(icon); List->Depths.push_back(0); rows.push_back(item); };
    const std::string* category = nullptr;
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        if (Lower(item.Label + " " + item.Category).find(wanted) == std::string::npos) continue;
        if (!item.Category.empty() && (!category || *category != item.Category)) {
            category = &item.Category;
            auto title = item.Category;
            for (auto& c : title) c = char(std::toupper(static_cast<unsigned char>(c)));
            add(title, "", -1);
        }
        add(item.Label, item.Icon, int(i));
    }
    List->ClearSelection();
    List->ScrollOffset = 0;
    ListSize->HeightOverride = std::clamp(float(rows.size()), 1.f, 16.f) * List->ItemHeight;
    hovered = -2;
}
void PickerMenu::NativeTick(float) {
    // The row below the mouse explains itself.
    const int row = List->HoveredRow;
    if (row == hovered) return;
    hovered = row;
    Studio().dirty = true;
    const int item = row >= 0 && size_t(row) < rows.size() ? rows[size_t(row)] : -1;
    Info->Text = rows.empty() ? "Nothing found" : item >= 0 ? items[size_t(item)].ToolTip : std::string();
}
void PickerMenu::SearchChanged(std::string) { BuildRows(); Studio().dirty = true; }
void PickerMenu::ChooseFirst() {
    // A click on a row also ends the writing, but only Enter chooses.
    if (!IsInputKeyDown(EKeys::Enter)) return;
    for (const int item : rows) if (item >= 0) { Choose(item); return; }
}
void PickerMenu::RowChosen() {
    const auto row = List->CurrentRow;
    if (row >= 0 && size_t(row) < rows.size()) Choose(rows[size_t(row)]);
}
void PickerMenu::Choose(int item) {
    if (item < 0 || !chosen) return;
    // The menu is gone when the callback runs.
    const auto value = items[size_t(item)].Value;
    const auto call = std::exchange(chosen, nullptr);
    Studio().CloseMenus();
    call(value);
    Studio().dirty = true;
}
