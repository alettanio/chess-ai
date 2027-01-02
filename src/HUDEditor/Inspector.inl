/**
 * @brief Property panel of the selected widgets.
 * Rows change every selected widget of the same type. Extra properties come from WidgetClasses(),
 * so new widgets are editable without changes here.
 */
struct Inspector {
    using Change = std::function<void(EditorNode&)>;
    HudBuilder& b;
    EditorNode& node;
    float x, width, y, top, bottom;
    bool open = true;            ///< Current section.
    static constexpr int32_t z = 200;
    static constexpr float rowHeight = 22.0f;

    BPP::FLinearColor field = UiCol(18, 21, 28), line = UiCol(52, 58, 72), active = UiCol(72, 148, 245), quiet = UiCol(182, 190, 206), control = UiCol(44, 50, 64);

    template<class C> static auto& Channel(C& color, int index) { return index == 0 ? color.R : index == 1 ? color.G : index == 2 ? color.B : color.A; }
    bool Visible(float height = rowHeight) const { return y >= top - 1.0f && y + height <= bottom + 1.0f; }
    /** @brief Apply to the whole selection. Type-specific changes skip other widget types. */
    static void Apply(bool common, const Change& change) {
        const auto* primary = GEditor.FindNode(GEditor.selectedNodeId);
        if (!primary) return;
        const auto type = primary->type;
        const auto ids = GEditor.selection;
        for (const auto id : ids) if (auto* n = GEditor.FindNode(id); n && (common || n->type == type)) change(*n);
        GEditor.hudDirty = true;
    }
    bool Shown(const std::string& label) const { return open && (GEditor.propFilter.empty() || EditorState::Matches(label, GEditor.propFilter)); }

    bool Section(const std::string& title, bool openByDefault = true) {
        auto [it, unused] = GEditor.sections.emplace(title, openByDefault);
        // While searching, all sections are open.
        open = it->second || !GEditor.propFilter.empty();
        if (!GEditor.propFilter.empty()) return true;
        if (Visible(24)) b.UiButton({x, y, width, 24}, (open ? "v  " : ">  ") + title, UiCol(39, 44, 56), z + 2, [title] {
            GEditor.CommitInlineEdit();
            GEditor.sections[title] = !GEditor.sections[title];
            GEditor.hudDirty = true;
        }, 12.0f, false, &line);
        y += 28;
        return open;
    }
    float LabelWidth() const { return std::floor(width * 0.38f); }
    void Caption(const std::string& text) { b.Label({x, y + 4, LabelWidth() - 4, 18}, Fit(text, LabelWidth() - 6, 11.0f), 11.0f, quiet, z + 2); }
    static std::string Fit(const std::string& text, float space, float size) {
        const auto limit = size_t(std::max(3.0f, space / (size * 0.52f)));
        return text.size() <= limit ? text : text.substr(0, limit - 2) + "..";
    }
    void EditField(const FRect& r, const std::string& key, const std::string& value, bool numeric, std::function<void(const std::string&)> commit) {
        const bool editing = GEditor.activeEditKey == key;
        // While editing, keep the caret visible at the end of long text.
        auto text = editing ? GEditor.EditDisplay(size_t(std::max(4.0f, r.Width / 6.2f))) : Fit(value, r.Width - 8, 11.0f);
        b.UiButton(r, text, editing ? UiCol(30, 58, 96) : field, z + 2, [key, value, numeric, commit = std::move(commit)] {
            GEditor.StartInlineEdit(key, value, numeric, commit);
        }, 11.0f, false, editing ? &active : &line);
    }
    void Text(const std::string& label, const std::string& key, const std::string& value, std::function<void(EditorNode&, const std::string&)> set, bool common = false) {
        if (!Shown(label)) return;
        if (Visible()) {
            Caption(label);
            EditField({x + LabelWidth(), y, width - LabelWidth(), rowHeight}, key, value, false, [set, common](const std::string& text) { Apply(common, [&](EditorNode& n) { set(n, text); }); });
        }
        y += 26;
    }
    void Number(const std::string& label, const std::string& key, float value, float step, std::function<void(EditorNode&, float)> set, bool common = false, int decimals = 3) {
        if (!Shown(label)) return;
        if (Visible()) {
            Caption(label);
            const float left = x + LabelWidth(), right = x + width;
            auto add = [set, common, step, value](float direction) { Apply(common, [&](EditorNode& n) { set(n, value + step * direction); }); };
            b.UiButton({left, y, 19, rowHeight}, "-", control, z + 2, [add] { add(-1); }, 12, true, &line);
            EditField({left + 21, y, right - left - 42, rowHeight}, key, FormatFloat(value, decimals), true, [set, common, value](const std::string& text) {
                float parsed = value;
                if (EditorState::ParseNumber(text, parsed)) Apply(common, [&](EditorNode& n) { set(n, parsed); });
            });
            b.UiButton({right - 19, y, 19, rowHeight}, "+", control, z + 2, [add] { add(1); }, 12, true, &line);
        }
        y += 26;
    }
    void Toggle(const std::string& label, bool value, std::function<void(EditorNode&, bool)> set, bool common = false) {
        if (!Shown(label)) return;
        if (Visible()) {
            Caption(label);
            b.UiButton({x + LabelWidth(), y, width - LabelWidth(), rowHeight}, value ? "On" : "Off", value ? UiCol(32, 99, 110) : control, z + 2,
                [set, common, value] { GEditor.CommitInlineEdit(); Apply(common, [&](EditorNode& n) { set(n, !value); }); }, 11, false, &line);
        }
        y += 26;
    }
    void Choice(const std::string& label, std::vector<std::string> options, int value, std::function<void(EditorNode&, int)> set, bool common = false) {
        if (!Shown(label) || options.empty()) return;
        if (Visible()) {
            Caption(label);
            const FRect r{x + LabelWidth(), y, width - LabelWidth(), rowHeight};
            const auto current = value >= 0 && value < int(options.size()) ? options[size_t(value)] : "?";
            b.UiButton(r, current + "   v", control, z + 2, [options, set, common, r] {
                std::vector<ContextMenuItem> items;
                for (int i = 0; i < int(options.size()); ++i) items.push_back(GEditor.Command(options[size_t(i)], "", [set, common, i] { Apply(common, [&](EditorNode& n) { set(n, i); }); }));
                GEditor.OpenMenu(std::move(items), r.X, r.Y + r.Height);
            }, 11, false, &line);
        }
        y += 26;
    }
    void Color(const std::string& label, const std::string& key, const BPP::FLinearColor& value, std::function<void(EditorNode&, const BPP::FLinearColor&)> set, bool common = false) {
        if (!Shown(label)) return;
        const bool expanded = GEditor.expandedColor == key;
        if (Visible()) {
            Caption(label);
            const float left = x + LabelWidth();
            auto swatch = value;
            swatch.A = 1;
            b.UiButton({left, y, 26, rowHeight}, "", swatch, z + 2, [key, expanded] { GEditor.CommitInlineEdit(); GEditor.expandedColor = expanded ? "" : key; GEditor.hudDirty = true; }, 11, false, expanded ? &active : &line);
            const auto text = GEditor.colorFormat == ColorFormatMode::Hex ? HexText(value) : ColorNumbers(value);
            EditField({left + 29, y, width - LabelWidth() - 29, rowHeight}, key, text, false, [set, common, value](const std::string& typed) {
                auto color = value;
                if (GEditor.ParseColorText(typed, color)) Apply(common, [&](EditorNode& n) { set(n, color); });
            });
        }
        y += 26;
        if (!expanded) return;
        static constexpr const char* names[] = {"R", "G", "B", "A"};
        for (int channel = 0; channel < 4; ++channel) {
            if (Visible(18)) {
                const float amount = Channel(value, channel);
                b.Label({x + LabelWidth() - 16, y + 2, 12, 16}, names[channel], 11, quiet, z + 2);
                const FRect bar{x + LabelWidth(), y + 2, width - LabelWidth(), 14};
                b.UiButton(bar, "", field, z + 2, [bar, key, channel, set, common] {
                    const auto [mx, unusedY] = GetMousePosition();
                    GEditor.BeginScrub(bar, float(mx), [key, channel, set, common](float amount) {
                        auto& color = GEditor.scrubColor;
                        Channel(color, channel) = amount;
                        Apply(common, [&](EditorNode& n) { set(n, color); });
                    });
                }, 11, false, &line);
                BPP::FLinearColor fill{channel == 0 ? .75f : .06f, channel == 1 ? .6f : .06f, channel == 2 ? .8f : .06f, 1};
                if (channel == 3) fill = {.35f, .38f, .42f, 1};
                b.RectFill({bar.X + 1, bar.Y + 1, (bar.Width - 2) * std::clamp(amount, 0.0f, 1.0f), bar.Height - 2}, fill, z + 4);
            }
            y += 19;
        }
        if (!GEditor.scrub) GEditor.scrubColor = value;
        if (Visible()) b.UiButton({x + LabelWidth(), y, width - LabelWidth(), rowHeight}, std::string("Format: ") + ColorFormatName(GEditor.colorFormat), control, z + 2, [] {
            GEditor.CommitInlineEdit();
            GEditor.colorFormat = NextColorFormat(GEditor.colorFormat);
            GEditor.hudDirty = true;
        }, 11, false, &line);
        y += 28;
    }
    static std::string HexText(const BPP::FLinearColor& c) {
        char text[16];
        const auto byte = [](float v) { return int(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
        if (byte(c.A) == 255) std::snprintf(text, sizeof text, "#%02X%02X%02X", byte(c.R), byte(c.G), byte(c.B));
        else std::snprintf(text, sizeof text, "#%02X%02X%02X%02X", byte(c.R), byte(c.G), byte(c.B), byte(c.A));
        return text;
    }
    static std::string ColorNumbers(const BPP::FLinearColor& c) {
        const bool bytes = GEditor.colorFormat != ColorFormatMode::RgbaFloat;
        std::string text;
        for (int i = 0; i < (GEditor.colorFormat == ColorFormatMode::Rgb255 ? 3 : 4); ++i) text += (i ? " " : "") + FormatFloat(Channel(c, i) * (bytes ? 255.0f : 1.0f), bytes ? 0 : 3);
        return text;
    }
    void Wide(const std::string& label, const BPP::FLinearColor& color, std::function<void()> run) {
        if (!Shown(label)) return;
        if (Visible()) b.UiButton({x, y, width, rowHeight}, Fit(label, width - 8, 11), color, z + 2, std::move(run), 11, true, &line);
        y += 26;
    }
    void Note(const std::string& text) {
        if (!open || !GEditor.propFilter.empty()) return;
        if (Visible(18)) b.Label({x + 2, y + 1, width - 4, 18}, Fit(text, width, 11), 11, UiCol(148, 156, 172), z + 2);
        y += 20;
    }
    void MarginRow(const std::string& label, const std::string& key, const BPP::FMargin& value, std::function<void(EditorNode&, const BPP::FMargin&)> set, bool common = false) {
        const auto text = value.Left == value.Top && value.Left == value.Right && value.Left == value.Bottom ? FormatFloat(value.Left) : BPP::FormatNumbers({value.Left, value.Top, value.Right, value.Bottom});
        Text(label, key, text, [set](EditorNode& n, const std::string& typed) {
            const auto v = BPP::ParseNumbers(typed);
            if (v.size() == 1) set(n, BPP::FMargin(v[0]));
            else if (v.size() == 2) set(n, BPP::FMargin(v[0], v[1], v[0], v[1]));
            else if (v.size() == 4) set(n, BPP::FMargin(v[0], v[1], v[2], v[3]));
        }, common);
    }

    void Identity();
    void Hierarchy();
    void Slot();
    void CanvasLayout();
    void Appearance();
    void Content();
    void ClassProperties();
    void InstanceProperties();
    void PropertyRow(const BPP::FWidgetProperty& p,const BppValue& value,const std::string& name,const std::string& ref={});
    void Events();
    void Build();
};

void Inspector::Identity() {
    const auto id = node.id;
    if (Visible(18)) b.Label({x, y + 1, width, 18}, "ID: " + std::to_string(id) + "  (" + WidgetTypeName(node.type) + ")", 11.0f, UiCol(164, 184, 212), z + 2);
    y += 20;
    if (GEditor.selection.size() > 1) Note(std::to_string(GEditor.selection.size()) + " widgets: changes apply to all");
    if (GEditor.propFilter.empty() || EditorState::Matches("Is Variable",GEditor.propFilter)) {
        if (Visible()) {
            Caption("Name");
            const bool editing = GEditor.activeEditKey == "nodeName";
            b.UiButton({x + LabelWidth(), y, width - LabelWidth(), rowHeight}, editing ? GEditor.EditDisplay(24) : node.name.empty() ? "<unnamed>" : Fit(node.name, width - LabelWidth() - 8, 11),
                editing ? UiCol(30, 58, 96) : field, z + 2, [current = node.name] { GEditor.StartInlineEdit("nodeName", current, false); }, 11, false, editing ? &active : &line);
        }
        y += 26;
        if (!GEditor.IsPageRoot(id)) {
            // As in Unreal: a variable can be used by C++ code, any other name exists only in this editor.
            const bool bound = GEditor.IsBoundName(node), variable = bound || node.data.bIsVariable;
            if (Visible()) {
                Caption("Is Variable");
                b.UiButton({x + LabelWidth(), y, width - LabelWidth(), rowHeight}, bound ? "Bound in C++" : variable ? "On   /   Exposed" : "Off   /   Private", variable ? UiCol(32, 90, 96) : control, z + 2, [] {
                    GEditor.CommitInlineEdit();
                    const auto* first = GEditor.FindNode(GEditor.selectedNodeId);
                    const bool next = first && !first->data.bIsVariable;
                    for (const auto selected : GEditor.selection) if (auto* n = GEditor.FindNode(selected); n && !GEditor.IsBoundName(*n)) GEditor.Expose(*n,next);
                    GEditor.Track();
                    GEditor.hudDirty = true;
                }, 11, false, &line);
            }
            y += 26;
        }
        if (Visible()) {
            const float half = std::floor(width / 2);
            b.UiButton({x, y, half - 2, rowHeight}, node.locked ? "Locked" : "Unlocked", node.locked ? UiCol(150, 96, 34) : control, z + 2, [] { GEditor.ToggleSelected(&EditorNode::locked); }, 11, true, &line);
            b.UiButton({x + half, y, width - half, rowHeight}, node.hidden ? "Hidden in editor" : "Shown in editor", node.hidden ? UiCol(150, 96, 34) : control, z + 2, [] { GEditor.ToggleSelected(&EditorNode::hidden); }, 11, true, &line);
        }
        y += 28;
    }
}
void Inspector::Hierarchy() {
    if (!Section("Hierarchy", false)) return;
    auto link = [&](const std::string& prefix, const EditorNode& other, const BPP::FLinearColor& color) {
        Wide(prefix + GEditor.DisplayName(other), color, [id = other.id] { GEditor.CommitInlineEdit(); GEditor.Select(id, false); });
    };
    if (const auto* parent = GEditor.FindNode(node.parentId)) link("Parent: ", *parent, UiCol(48, 64, 88));
    else Note("Parent: root canvas");
    const auto id = node.id;
    for (const auto& child : GEditor.nodes) if (child.parentId == id) link("Child: ", child, UiCol(44, 72, 64));
}
void Inspector::Slot() {
    using namespace BPP;
    const auto live = GEditor.treeNodes.find(node.id);
    const auto* slot = live == GEditor.treeNodes.end() ? nullptr : live->second->Slot;
    if (!slot || dynamic_cast<const CanvasPanelSlot*>(slot)) return;
    const auto* parent = GEditor.FindNode(node.parentId);
    if (!Section("Slot (" + std::string(parent ? WidgetTypeName(parent->type) : "Panel") + ")")) return;
    auto& data = node.data.BoxSlot;
    if (dynamic_cast<const Border*>(slot->Parent)) { Note("Border places its only child"); return; }
    MarginRow("Padding", "slotPadding", data.Padding, [](EditorNode& n, const FMargin& v) { n.data.BoxSlot.Padding = v; });
    const auto parentType = parent ? parent->type : WidgetType::CanvasPanel;
    const bool grid = parentType == WidgetType::GridPanel || parentType == WidgetType::UniformGridPanel;
    if (!grid && parentType != WidgetType::Overlay && parentType != WidgetType::ScrollBox) {
        Toggle("Fill space", data.Fill, [](EditorNode& n, bool v) { n.data.BoxSlot.Fill = v; });
        if (data.Fill) Number("Fill weight", "slotWeight", data.Weight, 0.5f, [](EditorNode& n, float v) { n.data.BoxSlot.Weight = std::clamp(v, 0.0f, 1000.0f); });
    }
    Choice("Horizontal", {"Fill", "Left", "Center", "Right"}, int(node.slotH), [](EditorNode& n, int v) { n.slotH = EHorizontalAlignment(v); });
    Choice("Vertical", {"Fill", "Top", "Center", "Bottom"}, int(node.slotV), [](EditorNode& n, int v) { n.slotV = EVerticalAlignment(v); });
    if (grid) {
        Number("Row", "slotRow", float(data.Row), 1, [](EditorNode& n, float v) { n.data.BoxSlot.Row = int(std::clamp(v, 0.0f, 999.0f)); }, false, 0);
        Number("Column", "slotColumn", float(data.Column), 1, [](EditorNode& n, float v) { n.data.BoxSlot.Column = int(std::clamp(v, 0.0f, 999.0f)); }, false, 0);
        if (parentType == WidgetType::GridPanel) {
            Number("Row span", "slotRowSpan", float(data.RowSpan), 1, [](EditorNode& n, float v) { n.data.BoxSlot.RowSpan = int(std::clamp(v, 1.0f, 999.0f)); }, false, 0);
            Number("Column span", "slotColumnSpan", float(data.ColumnSpan), 1, [](EditorNode& n, float v) { n.data.BoxSlot.ColumnSpan = int(std::clamp(v, 1.0f, 999.0f)); }, false, 0);
        }
    }
    Toggle("Size to content", node.data.bAutoSize, [](EditorNode& n, bool v) { n.data.bAutoSize = v; });
    if (!node.data.bAutoSize) {
        Number("Width", "slotWidth", node.size.X, 10, [](EditorNode& n, float v) { n.size.X = std::clamp(v, 1.0f, 8192.0f); }, false, 1);
        Number("Height", "slotHeight", node.size.Y, 10, [](EditorNode& n, float v) { n.size.Y = std::clamp(v, 1.0f, 8192.0f); }, false, 1);
    }
    if (Visible() && GEditor.propFilter.empty()) {
        const float half = std::floor(width / 2);
        b.UiButton({x, y, half - 2, rowHeight}, "Move earlier", control, z + 2, [] { GEditor.Stack(-1, false); }, 11, true, &line);
        b.UiButton({x + half, y, width - half, rowHeight}, "Move later", control, z + 2, [] { GEditor.Stack(1, false); }, 11, true, &line);
    }
    y += 28;
}
void Inspector::CanvasLayout() {
    if (!GEditor.UsesCanvasSlot(node) || !Section("Layout")) return;
    Number("Position X", "posX", node.pos.X, 10, [](EditorNode& n, float v) { n.pos.X = v; }, true, 1);
    Number("Position Y", "posY", node.pos.Y, 10, [](EditorNode& n, float v) { n.pos.Y = v; }, true, 1);
    if (!node.data.bAutoSize) {
        Number("Width", "sizeW", node.designRect.Width, 10, [](EditorNode& n, float v) { GEditor.SetWidgetSize(n, v, n.designRect.Height); }, true, 1);
        Number("Height", "sizeH", node.designRect.Height, 10, [](EditorNode& n, float v) { GEditor.SetWidgetSize(n, n.designRect.Width, v); }, true, 1);
    }
    Toggle("Size to content", node.data.bAutoSize, [](EditorNode& n, bool v) { n.data.bAutoSize = v; }, true);
    if (node.type == WidgetType::TextBlock || node.type == WidgetType::EditableTextBox)
        Wide("Fit size to text", UiCol(46, 98, 162), [] { Apply(false, [](EditorNode& n) { GEditor.FitSizeToText(n); }); });
    Number("Z order", "zOrder", float(node.zOrder), 1, [](EditorNode& n, float v) { n.zOrder = int32_t(std::round(std::clamp(v, -30000.0f, 30000.0f))); }, true, 0);
    Number("Pivot X", "alignX", node.alignment.X, 0.5f, [](EditorNode& n, float v) { GEditor.SetPivot(n, {v, n.alignment.Y}); }, true);
    Number("Pivot Y", "alignY", node.alignment.Y, 0.5f, [](EditorNode& n, float v) { GEditor.SetPivot(n, {n.alignment.X, v}); }, true);

    // Anchor presets as in the UMG picker: nine points, three stripes in each direction and full stretch.
    if (GEditor.propFilter.empty()) {
        constexpr float cell = 24;
        if (Visible(cell * 4 + 4)) {
            b.Label({x, y + 4, LabelWidth(), 18}, "Anchors", 11, quiet, z + 2);
            for (int row = 0; row < 4; ++row) for (int column = 0; column < 4; ++column) {
                const BPP::FAnchors preset(column < 3 ? column * 0.5f : 0, row < 3 ? row * 0.5f : 0, column < 3 ? column * 0.5f : 1, row < 3 ? row * 0.5f : 1);
                const auto& a = node.anchors;
                const bool chosen = a.Minimum.X == preset.Minimum.X && a.Minimum.Y == preset.Minimum.Y && a.Maximum.X == preset.Maximum.X && a.Maximum.Y == preset.Maximum.Y;
                const FRect r{x + LabelWidth() + column * cell, y + row * cell, cell - 3, cell - 3};
                b.UiButton(r, "", chosen ? UiCol(32, 99, 110) : control, z + 2, [preset] { Apply(true, [&](EditorNode& n) { GEditor.SetAnchorsKeepingPlace(n, preset); }); }, 11, false, &line);
                const float w = column < 3 ? 5 : r.Width - 8, h = row < 3 ? 5 : r.Height - 8;
                const float ix = column < 3 ? (r.Width - 8 - w) * column * 0.5f : 0, iy = row < 3 ? (r.Height - 8 - h) * row * 0.5f : 0;
                b.RectFill({r.X + 4 + ix, r.Y + 4 + iy, w, h}, UiCol(196, 210, 226), z + 4);
            }
        }
        y += cell * 4 + 6;
    }
    auto anchor = [&](const char* label, const char* key, float value, int edge) {
        Number(label, key, value, 0.05f, [edge](EditorNode& n, float v) {
            auto a = n.anchors;
            v = std::clamp(v, 0.0f, 1.0f);
            if (edge == 0) { a.Minimum.X = v; a.Maximum.X = std::max(v, a.Maximum.X); }
            if (edge == 1) { a.Minimum.Y = v; a.Maximum.Y = std::max(v, a.Maximum.Y); }
            if (edge == 2) { a.Maximum.X = v; a.Minimum.X = std::min(v, a.Minimum.X); }
            if (edge == 3) { a.Maximum.Y = v; a.Minimum.Y = std::min(v, a.Minimum.Y); }
            GEditor.SetAnchorsKeepingPlace(n, a);
        }, true, 4);
    };
    anchor("Anchor min X", "ancMinX", node.anchors.Minimum.X, 0);
    anchor("Anchor min Y", "ancMinY", node.anchors.Minimum.Y, 1);
    anchor("Anchor max X", "ancMaxX", node.anchors.Maximum.X, 2);
    anchor("Anchor max Y", "ancMaxY", node.anchors.Maximum.Y, 3);
    Wide("Anchors to widget edges", UiCol(38, 118, 76), [] { Apply(true, [](EditorNode& n) { GEditor.SnapAnchorToCurrentPosition(n); }); });
}
void Inspector::Appearance() {
    using namespace BPP;
    if (!Section("Appearance")) return;
    const auto* info = FindWidgetClass(WidgetTypeToMarker(node.type));
    if (!info->IsGeneric()) Color("Color", "color", node.color, [](EditorNode& n, const FLinearColor& c) { n.color = c; });
    Number("Opacity", "opacity", node.opacity, 0.05f, [](EditorNode& n, float v) { n.opacity = std::clamp(v, 0.0f, 1.0f); }, true);
    Choice("Visibility", {"Visible", "Collapsed", "Hidden", "HitTestInvisible", "SelfHitTestInvisible"}, int(node.visibility), [](EditorNode& n, int v) { n.visibility = Visibility(v); }, true);
    Toggle("Enabled", node.enabled, [](EditorNode& n, bool v) { n.enabled = v; }, true);
    Number("Border width", "borderThick", node.borderThickness, 1, [](EditorNode& n, float v) { n.borderThickness = std::clamp(v, 0.0f, 32.0f); }, true);
    if (node.borderThickness > 0) Color("Border color", "borderColor", node.borderColor, [](EditorNode& n, const FLinearColor& c) { n.borderColor = c; }, true);
    Text("Tooltip", "toolTip", node.data.ToolTip, [](EditorNode& n, const std::string& v) { n.data.ToolTip = v; }, true);
    Number("Rotation", "angle", node.data.Angle, 5, [](EditorNode& n, float v) { n.data.Angle = std::fmod(v, 360.0f); }, true, 1);
    Number("Scale X", "scaleX", node.data.Scale.X, 0.1f, [](EditorNode& n, float v) { n.data.Scale.X = std::clamp(v, -20.0f, 20.0f); }, true);
    Number("Scale Y", "scaleY", node.data.Scale.Y, 0.1f, [](EditorNode& n, float v) { n.data.Scale.Y = std::clamp(v, -20.0f, 20.0f); }, true);
}
void Inspector::Content() {
    using namespace BPP;
    using T = WidgetType;
    const auto type = node.type;
    // Types without fixed fields show everything through ClassProperties().
    if (FindWidgetClass(WidgetTypeToMarker(type))->IsGeneric() || type == T::CanvasPanel || type == T::HorizontalBox || type == T::GridPanel || type == T::ScrollBox) return;
    if (!Section("Content")) return;
    const std::vector<std::string> alignment{"Fill", "Left", "Center", "Right"}, orientation{"Horizontal", "Vertical"};
    switch (type) {
        case T::Border:
            Choice("Content align", alignment, int(node.contentH), [](EditorNode& n, int v) { n.contentH = EHorizontalAlignment(v); });
            MarginRow("Padding", "padding", node.padding, [](EditorNode& n, const FMargin& v) { n.padding = v; });
            Color("Content tint", "contentColor", node.foreground, [](EditorNode& n, const FLinearColor& c) { n.foreground = c; });
            Toggle("Fade if disabled", node.showDisabled, [](EditorNode& n, bool v) { n.showDisabled = v; });
            Number("Content scale X", "desiredX", node.desiredScale.X, .1f, [](EditorNode& n, float v) { n.desiredScale.X = std::max(0.f, v); });
            Number("Content scale Y", "desiredY", node.desiredScale.Y, .1f, [](EditorNode& n, float v) { n.desiredScale.Y = std::max(0.f, v); });
            break;
        case T::UserWidget:
            MarginRow("Padding", "padding", node.padding, [](EditorNode& n, const FMargin& v) { n.padding = v; });
            break;
        case T::Button:
            Choice("Click method", {"DownAndUp", "MouseDown", "MouseUp", "PreciseClick"}, node.clickMethod, [](EditorNode& n, int v) { n.clickMethod = uint8_t(v); });
            break;
        case T::EditableTextBox:
        case T::TextBlock:
            Text("Text", "text", node.text, [](EditorNode& n, const std::string& v) { n.text = v; });
            if (type == T::EditableTextBox) {
                Text("Hint", "hint", node.data.HintText, [](EditorNode& n, const std::string& v) { n.data.HintText = v; });
                Toggle("Read only", node.data.bIsReadOnly, [](EditorNode& n, bool v) { n.data.bIsReadOnly = v; });
                Toggle("Password", node.data.bIsPassword, [](EditorNode& n, bool v) { n.data.bIsPassword = v; });
            }
            Number("Font size", "fontSize", node.fontSize, 1, [](EditorNode& n, float v) { n.fontSize = std::clamp(v, 6.0f, 144.0f); }, false, 1);
            if (type == T::TextBlock) Number("Letter spacing", "spacing", float(node.letterSpacing), 1, [](EditorNode& n, float v) { n.letterSpacing = std::clamp(int32_t(std::round(v)), -10, 40); }, false, 0);
            if (Shown("Font")) {
                if (Visible()) {
                    Caption("Font");
                    const FRect r{x + LabelWidth(), y, width - LabelWidth(), rowHeight};
                    b.UiButton(r, Fit(node.fontPath, r.Width - 8, 11), control, z + 2, [] { GEditor.PickFont(); }, 11, false, &line);
                }
                y += 26;
            }
            break;
        case T::Image:
            if (Shown("Texture")) {
                if (Visible()) {
                    Caption("Texture");
                    const FRect r{x + LabelWidth(), y, width - LabelWidth(), rowHeight};
                    b.UiButton(r, node.resourceName.empty() ? "<none>" : Fit(node.resourceName, r.Width - 8, 11), control, z + 2, [] { GEditor.PickTexture(); }, 11, false, &line);
                }
                y += 26;
            }
            break;
        case T::WidgetSwitcher:
            Number("Active child", "activeIndex", float(node.activeIndex), 1, [](EditorNode& n, float v) { n.activeIndex = int(std::clamp(v, 0.f, 1e6f)); }, false, 0);
            break;
        case T::RetainerBox:
            Number("Redraw every", "phaseCount", float(node.phaseCount), 1, [](EditorNode& n, float v) { n.phaseCount = uint32_t(std::clamp(v, 1.f, 1e6f)); }, false, 0);
            Note("frames");
            break;
        case T::InvalidationBox:
            Toggle("Cache layout", node.canCache, [](EditorNode& n, bool v) { n.canCache = v; });
            break;
        case T::ProgressBar:
            Number("Percent", "percent", node.percent, .05f, [](EditorNode& n, float v) { n.percent = std::clamp(v, 0.0f, 1.0f); });
            Toggle("Marquee", node.data.bIsMarquee, [](EditorNode& n, bool v) { n.data.bIsMarquee = v; });
            break;
        case T::Slider:
            Number("Value", "slVal", node.sliderValue, .1f, [](EditorNode& n, float v) { n.sliderValue = std::clamp(v, n.sliderMin, n.sliderMax); });
            Number("Minimum", "slMin", node.sliderMin, .5f, [](EditorNode& n, float v) { n.sliderMin = v; n.sliderMax = std::max(n.sliderMax, v + 0.001f); n.sliderValue = std::clamp(n.sliderValue, n.sliderMin, n.sliderMax); });
            Number("Maximum", "slMax", node.sliderMax, .5f, [](EditorNode& n, float v) { n.sliderMax = std::max(n.sliderMin + 0.001f, v); n.sliderValue = std::clamp(n.sliderValue, n.sliderMin, n.sliderMax); });
            Number("Step", "slStep", node.data.SliderStep, .01f, [](EditorNode& n, float v) { n.data.SliderStep = std::clamp(v, 0.0f, 1e6f); });
            Choice("Orientation", orientation, node.data.Orientation, [](EditorNode& n, int v) { n.data.Orientation = uint8_t(v); });
            break;
        case T::CheckBox:
            Toggle("Checked", node.checked, [](EditorNode& n, bool v) { n.checked = v; });
            break;
        case T::ComboBoxString:
            for (size_t i = 0; i < node.comboOptions.size(); ++i)
                Text("Option " + std::to_string(i + 1), "option" + std::to_string(i), node.comboOptions[i], [i](EditorNode& n, const std::string& v) {
                    if (i >= n.comboOptions.size()) return;
                    // An empty text removes the option.
                    if (v.empty()) n.comboOptions.erase(n.comboOptions.begin() + std::ptrdiff_t(i));
                    else n.comboOptions[i] = v;
                });
            Wide("Add option", UiCol(46, 98, 162), [] { Apply(false, [](EditorNode& n) { n.comboOptions.push_back("Option " + std::to_string(n.comboOptions.size() + 1)); }); });
            break;
        default: break;
    }
}
void Inspector::PropertyRow(const BPP::FWidgetProperty& p,const BppValue& value,const std::string& name,const std::string& ref){
    using namespace BPP;
    using K=EWidgetPropertyKind;
    const auto key="prop:"+name;
    auto set=[name,ref](EditorNode& n,BppValue v){
        if(ref.empty() || BPP::HudClassRef(n.data)==ref)GEditor.SetProperty(n,name,std::move(v));
    };
    auto asText = [set](EditorNode& n, const std::string& v) { set(n, BppValue(v)); };
    switch (p.Kind) {
        case K::Bool: Toggle(p.Name, value.AsBool(), [set](EditorNode& n, bool v) { set(n, BppValue(v)); }); break;
        case K::Int: case K::Float:
            Number(p.Name, key, float(value.AsFloat()), p.Step, [set, low = p.Min, high = p.Max, whole = p.Kind == K::Int](EditorNode& n, float v) {
                if (low < high) v = std::clamp(v, low, high);
                set(n, whole ? BppValue(int64_t(std::llround(v))) : BppValue(v));
            }, false, p.Kind == K::Int ? 0 : 3);
            break;
        case K::Enum: Choice(p.Name, p.Options, int(value.AsInt()), [set](EditorNode& n, int v) { set(n, BppValue(v)); }); break;
        case K::Color: {
            FLinearColor color;
            ParseColor(value.AsString(), color);
            Color(p.Name == "BrushColor" ? "Fill color" : p.Name, key, color, [set, name](EditorNode& n, const FLinearColor& c) { set(n, BppValue(FormatColor(c))); GEditor.ShowColor(n, name); });
            break;
        }
        case K::List: case K::Text: {
            // One line shows all entries. A new line is written as \n.
            std::string shown;
            for (const char c : value.AsString()) shown += c == '\n' ? "\\n" : std::string(1, c);
            Text(p.Name, key, shown, [set](EditorNode& n, const std::string& v) {
                std::string text;
                for (size_t i = 0; i < v.size(); ++i) if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == 'n') { text += '\n'; ++i; } else text += v[i];
                set(n, BppValue(text));
            });
            if (p.Kind == K::List) Note("Separate items with \\n");
            break;
        }
        default:
            Text(p.Name, key, value.AsString(), asText);
            if (ref.empty() && p.Name == "Icon") Wide("Choose icon...", control, [] { GEditor.CommitInlineEdit(); GEditor.PickIcon(); });
            break;
    }
}

void Inspector::InstanceProperties(){
    const auto ref=BPP::HudClassRef(node.data);
    if(ref.empty())return;
    auto it=GEditor.treeNodes.find(node.id);
    auto* user=it==GEditor.treeNodes.end()?nullptr:dynamic_cast<BPP::UserWidget*>(it->second);
    if(!user)return;
    const auto index=GEditor.FindPage(ref);
    if(index==UINT32_MAX){Section("Missing class");Note(ref);return;}
    if(Section("UserWidget  /  "+ref)){
        Wide("Edit "+ref,UiCol(27,95,104),[index]{GEditor.SwitchPage(index);});
        Note("Changes apply to this instance.");
    }
    int variables=0;
    for(size_t i=0;i<user->Content.widgetIds.size();++i){
        const auto id=user->Content.widgetIds[i];
        auto* source=GEditor.FindNode(id);
        if(!source || source->name.empty() || (!source->data.bIsVariable && !GEditor.IsBoundName(*source)))continue;
        ++variables;
        const auto prefix=BPP::HudOverridePrefix(id);
        const auto changed=std::any_of(node.data.Props.begin(),node.data.Props.end(),[&](const auto& pair){return pair.first.rfind(prefix,0)==0;});
        const auto title=source->name+"   /   "+WidgetTypeName(source->type);
        if(!Section(title,variables==1 || changed))continue;
        if(changed)Wide("Reset to class defaults",UiCol(45,76,88),[prefix,ref]{
            Apply(false,[&](EditorNode& n){
                if(BPP::HudClassRef(n.data)!=ref)return;
                auto& props=n.data.Props;
                props.erase(std::remove_if(props.begin(),props.end(),[&](const auto& p){return p.first.rfind(prefix,0)==0;}),props.end());
            });
        });
        auto& target=*user->Content.allWidgets[i];
        if(const auto* info=BPP::ClassOfWidget(target)){
            // Of a border, its colors are what an instance usually changes.
            auto primary=[border=info->Name=="Border"](const auto& p){
                return (border && p.Category=="Appearance") || p.Name=="Text" || p.Name=="Value" || p.Name=="Percent" || p.Name=="Icon" || p.Name=="HintText" || p.Name=="Items";
            };
            for(const auto* fields:{&info->FixedProperties,&info->Properties})
                for(const auto& p:*fields)if(primary(p))PropertyRow(p,p.Get(target),prefix+p.Name,ref);
            if(!Section("   "+source->name+" details",false))continue;
            for(const auto* fields:{&info->FixedProperties,&info->Properties})
                for(const auto& p:*fields)if(!primary(p))PropertyRow(p,p.Get(target),prefix+p.Name,ref);
        }
        Toggle("Enabled",target.bIsEnabled,[prefix,ref](EditorNode& n,bool value){
            if(BPP::HudClassRef(n.data)==ref)GEditor.SetProperty(n,prefix+"Enabled",BppValue(value));
        });
        Number("Opacity",prefix+"Opacity",target.RenderOpacity,.05f,[prefix,ref](EditorNode& n,float v){
            if(BPP::HudClassRef(n.data)==ref)GEditor.SetProperty(n,prefix+"Opacity",BppValue(std::clamp(v,0.f,1.f)));
        });
    }
    if(!variables)Note("Enable Is Variable in the source widget.");
}
void Inspector::ClassProperties() {
    using namespace BPP;
    using K = EWidgetPropertyKind;
    const auto* info = FindWidgetClass(WidgetTypeToMarker(node.type));
    const auto live = GEditor.treeNodes.find(node.id);
    if (!info || live == GEditor.treeNodes.end()) return;
    std::vector<std::string> categories;
    for (const auto& p : info->Properties) if (std::find(categories.begin(), categories.end(), p.Category) == categories.end()) categories.push_back(p.Category);
    for (const auto& category : categories) {
        Section(info->Name + ": " + category);
        for (const auto& p : info->Properties) {
            if (p.Category != category) continue;
            PropertyRow(p,p.Get(*live->second),p.Name);
        }
        if (GEditor.propFilter.empty() && open) {
            bool changed = false;
            for (const auto& [name, unused] : node.data.Props) if (const auto* p = info->FindProperty(name)) changed |= p->Category == category;
            if (changed) Wide("Reset " + category, control, [info, category] { Apply(false, [&](EditorNode& n) {
                auto& props = n.data.Props;
                props.erase(std::remove_if(props.begin(), props.end(), [&](const auto& v) { const auto* p = info->FindProperty(v.first); return p && p->Category == category; }), props.end());
            }); });
        }
    }
}
void Inspector::Events() {
    const auto* info = BPP::FindWidgetClass(WidgetTypeToMarker(node.type));
    if (!info || info->Events.empty() || !Section("Events")) return;
    const auto id = node.id;
    for (const auto event : info->Events) {
        const auto slot = uint8_t(event);
        const std::string name = BPP::EventSlotName(event);
        if (!Shown(name)) continue;
        const auto it = node.eventBindings.find(slot);
        const auto* binding = it == node.eventBindings.end() ? nullptr : &it->second;
        const auto* fn = binding ? GFunctions.Find(binding->ClassName, binding->FunctionName) : nullptr;
        if (Visible(16)) b.Label({x, y, width, 16}, name, 11.5f, UiCol(205, 220, 244), z + 2);
        y += 17;
        const auto key = "event:" + name;
        if (Visible()) {
            const FRect r{x, y, width - 46, rowHeight};
            if (GEditor.activeEditKey == key) EditField(r, key, "", false, {});
            else {
                const bool unknown = binding && !fn && !GFunctions.All().empty();
                b.UiButton(r, binding ? Fit(EditorState::CallText(*binding), r.Width - 8, 11) : "Choose function...", binding ? unknown ? UiCol(120, 72, 28) : UiCol(38, 77, 102) : field, z + 2,
                    [id, slot] { GEditor.PickFunction(id, slot); }, 11, false, &line);
            }
            // Typing works without the list, for code that was not built yet.
            const auto current = binding && binding->IsBound() ? binding->ClassName + "." + binding->FunctionName : "";
            b.UiButton({x + width - 44, y, 21, rowHeight}, "...", control, z + 2, [key, current, slot] {
                GEditor.StartInlineEdit(key, current, false, [slot](const std::string& text) {
                    const auto dot = text.find('.');
                    Apply(false, [&](EditorNode& n) {
                        if (text.empty()) { n.eventBindings.erase(slot); return; }
                        if (dot == std::string::npos) { GEditor.statusMessage = "Write Class.Function"; return; }
                        auto& target = n.eventBindings[slot];
                        const auto args = target.ClassName + "." + target.FunctionName == text ? target.Args : std::vector<BppValue>{};
                        target = {BPP::EHudEventSlot(slot), text.substr(0, dot), text.substr(dot + 1), args};
                    });
                });
            }, 11, true, &line);
            b.UiButton({x + width - 21, y, 21, rowHeight}, "x", UiCol(120, 44, 48), z + 2, [slot] {
                GEditor.CancelInlineEdit();
                Apply(false, [slot](EditorNode& n) { n.eventBindings.erase(slot); });
            }, 11, true);
        }
        y += 25;
        if (binding) for (size_t i = 0; i < binding->Args.size(); ++i) {
            // The value of the event takes the first parameters that have no argument here.
            const size_t skip = fn && fn->params.size() > binding->Args.size() ? fn->params.size() - binding->Args.size() : 0;
            const auto label = "   " + (fn && i + skip < fn->params.size() ? fn->params[i + skip].name : "Argument " + std::to_string(i + 1));
            const auto type = binding->Args[i].Type();
            auto set = [slot, i](EditorNode& n, BppValue v) { const auto found = n.eventBindings.find(slot); if (found != n.eventBindings.end() && i < found->second.Args.size()) found->second.Args[i] = std::move(v); };
            if (type == EBppType::Bool) Toggle(label, binding->Args[i].AsBool(), [set](EditorNode& n, bool v) { set(n, BppValue(v)); });
            else Text(label, key + std::to_string(i), binding->Args[i].AsString(), [set, type](EditorNode& n, const std::string& v) { set(n, BppValue::Parse(type, v)); });
        }
        if (fn && binding && fn->params.size() > binding->Args.size()) Note("Receives the value of the widget");
        if (fn && !fn->tooltip.empty()) Note(fn->tooltip);
    }
}
void Inspector::Build() {
    Identity();
    InstanceProperties();
    Slot();
    CanvasLayout();
    Content();
    ClassProperties();
    Appearance();
    Events();
    Hierarchy();
}

void BuildPropertiesPanel(HudBuilder& b, EditorNode& node) {
    const float pw = GEditor.GetPropertiesPanelWidth();
    if (pw <= 1.0f) return;
    const float px = float(GEditor.windowW) - pw, py = float(kTitleBarHeight), ph = std::max(1.0f, float(GEditor.windowH) - py);
    constexpr float headerH = 58.0f, footerH = 42.0f, pad = 7.0f;
    const int32_t z = Inspector::z;
    const auto border = UiCol(52, 58, 72);
    b.RectFill({px, py, pw, ph}, UiCol(27, 30, 38, 0.99f), z);
    b.RectFill({px, py, pw, headerH}, UiCol(34, 38, 48), z + 20);
    b.RectFill({px, py + headerH - 1, pw, 1}, border, z + 21);
    b.Label({px + 8, py + 7, pw - 16, 20}, "Properties: " + Inspector::Fit(GEditor.DisplayName(node), pw - 90, 12.5f), 12.5f, UiCol(235, 240, 248), z + 21);
    const bool searching = GEditor.activeEditKey == "propFilter";
    b.UiButton({px + pad, py + 31, pw - pad * 2, 21}, searching ? GEditor.EditDisplay(30) : GEditor.propFilter.empty() ? "Search properties" : GEditor.propFilter,
        searching ? UiCol(30, 58, 96) : UiCol(18, 21, 28), z + 21, [] { GEditor.StartInlineEdit("propFilter", GEditor.propFilter, false); }, 11, false, &border);

    const float viewTop = py + headerH + 4, viewBottom = py + ph - footerH;
    Inspector inspector{b, node, px + pad, pw - pad * 2, viewTop - GEditor.propScrollY, viewTop, viewBottom};
    inspector.Build();
    const float content = inspector.y + GEditor.propScrollY - viewTop, view = std::max(1.0f, viewBottom - viewTop);
    GEditor.propMaxScrollY = std::max(0.0f, content - view);
    if (GEditor.propScrollY > GEditor.propMaxScrollY) { GEditor.propScrollY = GEditor.propMaxScrollY; GEditor.hudDirty = true; }
    if (GEditor.propMaxScrollY > 0) {
        const float size = std::max(20.0f, view * view / content);
        b.RectFill({px + pw - 4, viewTop + (view - size) * GEditor.propScrollY / GEditor.propMaxScrollY, 3, size}, UiCol(88, 98, 118), z + 5);
    }
    // The footer covers rows scrolled below the visible area.
    b.RectFill({px, viewBottom, pw, footerH}, UiCol(27, 30, 38), z + 20);
    b.RectFill({px, viewBottom, pw, 1}, border, z + 21);
    b.UiButton({px + pad, viewBottom + 8, pw - pad * 2, 25}, GEditor.selection.size() > 1 ? "Delete " + std::to_string(GEditor.selection.size()) + " widgets" : "Delete Widget", UiCol(168, 42, 48), z + 21,
        [id = node.id] { if (GEditor.selection.size() > 1) GEditor.DeleteSelection(); else GEditor.DeleteNodeRecursive(id); }, 12.0f, true);
}
