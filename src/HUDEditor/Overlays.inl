/** @brief Draw the current page with the widgets of the game, scaled to the camera. */
void BuildLivePage(HudBuilder& b) {
    std::vector<BPP::FHudSaveRecord> records(1);
    records[0].WidgetId = 1;
    records[0].TypeMarker = 1;
    for (const auto& n : GEditor.nodes) {
        if (!GEditor.OnPage(n)) continue;
        auto record = GEditor.ToRecord(n);
        record.Events.clear();
        record.ToolTip.clear();
        record.Text = GEditor.PreviewText(n);
        // Popups are hidden until the game opens them, but the editor must show them.
        const bool concealed = n.visibility == BPP::Visibility::Collapsed || n.visibility == BPP::Visibility::Hidden;
        if (concealed && (GEditor.page || GEditor.previewHidden)) record.VisibilityState = BPP::Visibility::Visible;
        if (n.hidden || (!GEditor.PreviewVisible(n) && n.id != GEditor.DocumentId())) record.VisibilityState = BPP::Visibility::Hidden;
        // Caches would keep their own textures for a tree that lives for one redraw only.
        if (n.type == WidgetType::RetainerBox || n.type == WidgetType::InvalidationBox) record.TypeMarker = WidgetTypeToMarker(WidgetType::CanvasPanel);
        const bool selectedTab = (GEditor.page == 6 && n.id == (GEditor.graphics ? 4012u : 4010u)) || (GEditor.page == 7 && n.id == 4112) || (GEditor.page == 8 && n.id == 4210);
        if (selectedTab) record.Color = record.BackgroundColor = UiCol(32, 112, 119);
        records.push_back(std::move(record));
    }
    auto live = BPP::CreateWidget(records);
    auto* content = live->WidgetTree->RootWidget;
    auto screen = std::make_unique<BPP::SizeBox>();
    screen->SetOwnsChildren(false);
    screen->WidthOverride = kDesignWidth;
    screen->HeightOverride = kDesignHeight;
    screen->AddChild(content);
    const auto frame = GEditor.DesignToScreenRect({0, 0, kDesignWidth, kDesignHeight});
    auto* camera = b.Add<BPP::ScaleBox>(frame, 0);
    camera->SetOwnsChildren(false);
    camera->Stretch = BPP::EStretch::UserSpecified;
    camera->UserScale = GEditor.camZoom;
    camera->AddChild(screen.get());
    b.hud.allWidgets.push_back(std::move(screen));
    for (auto& widget : live->Content.allWidgets) b.hud.allWidgets.push_back(std::move(widget));
    live->Content.allWidgets.clear();
    live->Content.rootWidgets.clear();
}

/** @brief Panel outlines, selection, resize handles, guides and the selection box. */
void BuildCanvasOverlay(HudBuilder& b) {
    const auto workspace = GEditor.GetWorkspaceRect();
    auto outside = [&](const FRect& r) { return r.X + r.Width < workspace.X || r.X > workspace.X + workspace.Width || r.Y + r.Height < workspace.Y || r.Y > workspace.Y + workspace.Height; };
    for (const auto& n : GEditor.nodes) {
        if (!GEditor.PreviewVisible(n) || n.hidden) continue;
        const auto r = GEditor.DesignToScreenRect(n.designRect);
        if (outside(r)) continue;
        if (GEditor.IsSelected(n.id)) b.RectOutline({r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2}, 2, n.locked ? UiCol(222, 146, 52) : BPP::FLinearColor{0.28f, 0.72f, 1.0f, 1.0f}, 80);
        else if (CanHaveChildren(n.type) && n.type != WidgetType::Button && n.type != WidgetType::CheckBox) b.RectOutline(r, 1, UiCol(62, 157, 157, 0.55f), 60);
    }
    if (GEditor.gridSize > 0 && GEditor.gridSize * GEditor.camZoom >= 5) {
        const float step = GEditor.gridSize;
        const auto from = GEditor.ScreenToDesign(workspace.X, workspace.Y), to = GEditor.ScreenToDesign(workspace.X + workspace.Width, workspace.Y + workspace.Height);
        const auto top = GEditor.DesignToScreen({0, 0}), end = GEditor.DesignToScreen({kDesignWidth, kDesignHeight});
        for (float x = std::max(0.0f, std::ceil(from.X / step) * step); x <= std::min(kDesignWidth, to.X); x += step)
            b.RectFill({GEditor.DesignToScreen({x, 0}).X, top.Y, 1, end.Y - top.Y}, UiCol(120, 140, 160, 0.10f), 50);
        for (float y = std::max(0.0f, std::ceil(from.Y / step) * step); y <= std::min(kDesignHeight, to.Y); y += step)
            b.RectFill({top.X, GEditor.DesignToScreen({0, y}).Y, end.X - top.X, 1}, UiCol(120, 140, 160, 0.10f), 50);
    }
    if (const auto* n = GEditor.ResizableNode()) {
        const auto r = GEditor.DesignToScreenRect(n->designRect);
        for (int i = 0; i < 8; ++i) {
            if ((i % 2) && std::min(r.Width, r.Height) < 28) continue;
            const auto grip = GEditor.GripRect(r, EditorState::Grip(i));
            if (outside(grip)) continue;
            b.RectFill(grip, UiCol(12, 26, 40), 84);
            b.RectFill({grip.X + 1, grip.Y + 1, grip.Width - 2, grip.Height - 2}, UiCol(236, 244, 252), 85);
        }
        // Anchors are drawn while the widget is selected, as in UMG.
        const auto parent = GEditor.GetParentDesignRectFor(*n);
        for (int i = 0; i < 4; ++i) {
            const auto p = GEditor.DesignToScreen({parent.X + parent.Width * (i & 1 ? n->anchors.Maximum.X : n->anchors.Minimum.X), parent.Y + parent.Height * (i & 2 ? n->anchors.Maximum.Y : n->anchors.Minimum.Y)});
            if (outside({p.X, p.Y, 0, 0})) continue;
            b.RectFill({p.X - 4, p.Y - 1, 9, 3}, UiCol(116, 214, 120), 83);
            b.RectFill({p.X - 1, p.Y - 4, 3, 9}, UiCol(116, 214, 120), 83);
        }
    }
    for (const auto& guide : GEditor.guides) {
        const auto a = GEditor.DesignToScreen(guide.vertical ? FVector2D(guide.position, guide.from) : FVector2D(guide.from, guide.position));
        const float length = (guide.to - guide.from) * GEditor.camZoom;
        b.RectFill(guide.vertical ? FRect(a.X, a.Y, 1, length) : FRect(a.X, a.Y, length, 1), UiCol(255, 92, 146), 90);
    }
    if (GEditor.marquee) {
        const auto r = GEditor.MarqueeRect();
        b.RectFill(r, UiCol(72, 160, 240, 0.12f), 92);
        b.RectOutline(r, 1, UiCol(72, 160, 240), 93);
    }
}

void BuildContextMenu(HudBuilder& b) {
    if (!GEditor.menuOpen) return;
    const int32_t z = 500;
    const auto border = UiCol(72, 80, 98), open = UiCol(48, 102, 178), row = UiCol(38, 42, 54);
    auto frame = [&](const FRect& r, int32_t level) {
        b.RectFill({r.X + 4, r.Y + 4, r.Width, r.Height}, {0, 0, 0, 0.45f}, level);
        b.RectFill(r, UiCol(28, 31, 40, 0.99f), level + 1);
        b.RectOutline(r, 1, border, level + 2);
    };
    b.currentPanelIdx = b.BeginHitPanel(GEditor.menuRect, uint32_t(z + 100));
    frame(GEditor.menuRect, z - 1);
    for (const auto& item : GEditor.menuItems) {
        std::function<void()> action = item.run;
        auto color = item.isProperties ? UiCol(42, 56, 78) : row;
        auto submenu = [&](SubMenuKind kind) {
            if (GEditor.subMenuKind == kind) color = open;
            action = [kind, anchor = item.rect] { GEditor.OpenSubMenu(kind, anchor); };
        };
        if (item.preview) action = [binding = *item.preview] { GEditor.PreviewAction(binding); };
        else if (item.isProperties) action = [id = item.targetNodeId] { GEditor.Select(id, false); GEditor.ClampCamera(); GEditor.CloseMenu(); };
        else if (item.isAdd) submenu(SubMenuKind::AddRoot);
        else if (item.isAddChildren) submenu(SubMenuKind::AddChildren);
        else if (item.isWrap) submenu(SubMenuKind::WrapWith);
        b.UiButton(item.rect, item.label, color, z + 2, std::move(action), 12.0f);
        if (!item.shortcut.empty()) b.Label({item.rect.X + item.rect.Width - 8 - float(item.shortcut.size()) * 6.2f, item.rect.Y + 5, 60, 18}, item.shortcut, 11, UiCol(140, 152, 172), z + 4);
    }
    if (GEditor.subMenuKind != SubMenuKind::None) {
        b.currentPanelIdx = b.BeginHitPanel(GEditor.subMenuRect, uint32_t(z + 110));
        frame(GEditor.subMenuRect, z + 9);
        for (const auto& [title, r] : GEditor.subMenuHeaders) b.Label({r.X + 5, r.Y + 4, r.Width - 6, 16}, title, 11, UiCol(126, 176, 196), z + 12);
        for (const auto& [type, r] : GEditor.subMenuItems) b.UiButton(r, WidgetTypeName(type), row, z + 12, [type = type] {
            const auto kind = GEditor.subMenuKind;
            GEditor.CloseMenu();
            if (kind == SubMenuKind::WrapWith) GEditor.WrapWith(type);
            else GEditor.CreateWidget(type, kind == SubMenuKind::AddChildren ? GEditor.addChildrenTargetId : 0u, GEditor.spawnDesignX, GEditor.spawnDesignY);
        }, 11.5f);
    }
    b.currentPanelIdx = -1;
}

void BuildPicker(HudBuilder& b) {
    auto& picker = GEditor.picker;
    if (!picker.open) return;
    const int32_t z = 700;
    const float w = float(GEditor.windowW), h = float(GEditor.windowH);
    // A click outside closes the list and does not reach the canvas.
    b.currentPanelIdx = b.BeginHitPanel({0, 0, w, h}, uint32_t(z));
    b.UiButton({0, 0, w, h}, "", {0, 0, 0, 0.45f}, z, [] { GEditor.ClosePicker(); });
    const float pw = std::min(620.0f, w - 24), ph = std::min(470.0f, h - 60);
    const FRect panel{(w - pw) / 2, (h - ph) / 2, pw, ph};
    b.currentPanelIdx = b.BeginHitPanel(panel, uint32_t(z + 10));
    b.UiButton(panel, "", UiCol(27, 30, 38), z + 2, [] {});
    const auto border = UiCol(72, 80, 98), active = UiCol(72, 148, 245);
    b.RectOutline(panel, 1, border, z + 3);
    const auto matches = GEditor.PickerMatches();
    b.Label({panel.X + 12, panel.Y + 9, pw - 24, 20}, picker.title + "   " + std::to_string(matches.size()), 13, UiCol(235, 240, 248), z + 4);
    const bool typing = GEditor.activeEditKey == "picker";
    b.UiButton({panel.X + 10, panel.Y + 32, pw - 20, 24}, typing ? GEditor.EditDisplay(80) : picker.filter.empty() ? "Search" : picker.filter, typing ? UiCol(30, 58, 96) : UiCol(18, 21, 28), z + 4,
        [filter = picker.filter] { GEditor.StartInlineEdit("picker", filter, false); }, 12, false, typing ? &active : &border);
    constexpr float rowH = 34;
    const int capacity = std::max(1, int((ph - 70) / rowH));
    const int last = std::max(0, int(matches.size()) - capacity);
    if (picker.highlight < picker.scroll && typing) picker.scroll = picker.highlight;
    if (picker.highlight >= picker.scroll + capacity) picker.scroll = picker.highlight - capacity + 1;
    picker.scroll = std::clamp(picker.scroll, 0, last);
    const auto limit = size_t((pw - 34) / 6.0f);
    for (int i = picker.scroll; i < std::min(int(matches.size()), picker.scroll + capacity); ++i) {
        const auto& item = *matches[size_t(i)];
        const FRect r{panel.X + 10, panel.Y + 62 + float(i - picker.scroll) * rowH, pw - 24, rowH - 2};
        b.UiButton(r, "", i == picker.highlight ? UiCol(40, 82, 128) : UiCol(36, 41, 52), z + 4, [i] { GEditor.RunPicker(size_t(i)); });
        b.Label({r.X + 8, r.Y + (item.detail.empty() ? 9.0f : 2.0f), r.Width - 12, 18}, item.label.substr(0, limit), 12, UiCol(230, 236, 246), z + 6);
        if (!item.detail.empty()) b.Label({r.X + 8, r.Y + 17, r.Width - 12, 16}, item.detail.substr(0, limit), 10.5f, UiCol(142, 156, 178), z + 6);
    }
    if (last > 0) {
        const float track = float(capacity) * rowH, size = std::max(18.0f, track * float(capacity) / float(matches.size()));
        b.RectFill({panel.X + pw - 9, panel.Y + 62 + (track - size) * float(picker.scroll) / float(last), 4, size}, UiCol(96, 108, 130), z + 6);
    }
    b.currentPanelIdx = -1;
}

struct ToolbarButton { const char* text; float width; std::function<void(const FRect&)> run; bool on = false; };
std::vector<ToolbarButton> ToolbarButtons() {
    auto grid = [] {
        static constexpr float sizes[] = {0, 8, 16, 32};
        size_t next = 0;
        for (size_t i = 0; i < 4; ++i) if (GEditor.gridSize == sizes[i]) next = (i + 1) % 4;
        GEditor.gridSize = sizes[next];
        GEditor.statusMessage = sizes[next] > 0 ? "Grid " + FormatFloat(sizes[next]) : "Grid off";
        GEditor.hudDirty = true;
    };
    return {
        {"File", 42, [](const FRect& r) { GEditor.OpenMenu(GEditor.FileMenu(), r.X, r.Y + r.Height); }},
        {"Undo", 44, [](const FRect&) { GEditor.History(false); }},
        {"Redo", 44, [](const FRect&) { GEditor.History(true); }},
        {"Align", 44, [](const FRect& r) { GEditor.OpenMenu(GEditor.AlignmentMenu(), r.X, r.Y + r.Height); }},
        {"Snap", 42, [](const FRect&) { GEditor.snapping = !GEditor.snapping; GEditor.hudDirty = true; }, GEditor.snapping},
        {"Grid", 40, [grid](const FRect&) { grid(); }, GEditor.gridSize > 0},
        {"Fit", 34, [](const FRect&) { GEditor.ZoomToFit(); }},
        {"Preview F5", 76, [](const FRect&) { GEditor.previewRequested = true; }},
    };
}
/** @brief Left edge of the toolbar. The strip before it moves the window. */
float ToolbarLeft(float windowWidth) {
    float x = windowWidth - float(kCloseButtonWidth + kSaveButtonWidth + 10);
    if (windowWidth < 760) return std::max(0.0f, x);
    for (const auto& button : ToolbarButtons()) x -= button.width + 3;
    return x - 5;
}
void BuildToolbar(HudBuilder& b, float windowWidth) {
    float x = ToolbarLeft(windowWidth);
    if (windowWidth < 760) return;
    for (const auto& button : ToolbarButtons()) {
        const FRect r{x, 6, button.width, 24};
        b.UiButton(r, button.text, button.on ? UiCol(32, 112, 119) : UiCol(42, 49, 62), 402, [run = button.run, r] { run(r); }, 11.5f, true);
        x += button.width + 3;
    }
}
