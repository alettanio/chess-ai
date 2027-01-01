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
        const bool concealed = n.visibility == BPP::Visibility::Collapsed || n.visibility == BPP::Visibility::Hidden;
        if (concealed && GEditor.previewHidden) record.VisibilityState = BPP::Visibility::Visible;
        if (n.hidden || (!GEditor.PreviewVisible(n) && n.id != GEditor.DocumentId())) record.VisibilityState = BPP::Visibility::Hidden;
        // Caches would keep their own textures for a tree that lives for one redraw only.
        if (n.type == WidgetType::RetainerBox || n.type == WidgetType::InvalidationBox) record.TypeMarker = WidgetTypeToMarker(WidgetType::CanvasPanel);
        records.push_back(std::move(record));
    }
    auto live = GEditor.DesignTree(records);
    auto* content = live->WidgetTree->RootWidget;
    auto screen = std::make_unique<BPP::SizeBox>();
    screen->SetOwnsChildren(false);
    screen->WidthOverride = GEditor.layoutSize.X;
    screen->HeightOverride = GEditor.layoutSize.Y;
    screen->AddChild(content);
    const auto frame = GEditor.DesignToScreenRect({0, 0, GEditor.layoutSize.X, GEditor.layoutSize.Y});
    if(GEditor.OnScreen())b.RectOutline(frame,1,UiCol(53,195,182),45);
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
    if (GEditor.gridSize > 0 && GEditor.camZoom>0) {
        float step = GEditor.gridSize*GEditor.camZoom;
        while(step<5) step*=2;
        const auto origin=GEditor.DesignToScreen({0,0});
        const auto first=[step](float value,float edge){return edge+std::fmod(std::fmod(value-edge,step)+step,step);};
        for(float x=first(origin.X,workspace.X);x<workspace.X+workspace.Width;x+=step)
            b.RectFill({x,workspace.Y,1,workspace.Height},UiCol(120,140,160,0.14f),50);
        for(float y=first(origin.Y,workspace.Y);y<workspace.Y+workspace.Height;y+=step)
            b.RectFill({workspace.X,y,workspace.Width,1},UiCol(120,140,160,0.14f),50);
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

// Preview settings change only the designer geometry, never the saved anchors.
void BuildSizeControls(HudBuilder& b,const FRect& ws){
    using Mode=EditorState::SizeMode;
    static constexpr const char* labels[]={"Fill screen","Custom","Custom on screen","Desired","Desired on screen"};
    auto& e=GEditor;
    const auto view=std::as_const(e).View();
    const bool custom=e.CustomMode(), screen=e.OnScreen()||view.mode==Mode::Fill;
    const float x=ws.X+ws.Width-172,y=ws.Y+8;
    const FRect box{x,y,164,float(30+24*(int(custom)+int(screen)))};
    b.currentPanelIdx=b.BeginHitPanel(box,330);
    b.RectFill(box,UiCol(24,30,40),320);
    b.RectOutline(box,1,UiCol(62,80,94),321);
    if(e.sizeHelp && !e.menuOpen && e.paletteDrag<0){
        const float tx=x+164-278,ty=y+box.Height+4;
        b.RectFill({tx,ty,278,44},UiCol(17,21,29),351);
        b.Label({tx+8,ty+5,264,17},"Dostosowuje sposób wypełniania wybranego",11,UiCol(223,232,241),352);
        b.Label({tx+8,ty+22,264,17},"rozmiaru ekranu zawartością widżetów.",11,UiCol(223,232,241),352);
    }
    b.UiButton(e.SizeButton(),std::string(labels[int(view.mode)])+"   v",UiCol(30,93,105),322,[x,y]{
        std::vector<ContextMenuItem> items;
        for(int i=0;i<5;++i)items.push_back(GEditor.Command(labels[i],int(std::as_const(GEditor).View().mode)==i?"On":"",[i]{GEditor.SetPreviewSize(Mode(i));}));
        GEditor.OpenMenu(std::move(items),x-6,y+28);
    },12,true);
    float row=y+28;
    auto sizeRow=[&](bool isScreen){
        const auto size=isScreen?view.screen:view.custom;
        b.Label({x+7,row+3,50,18},isScreen?"Screen":"Widget",11,UiCol(166,187,203),322);
        for(int axis=0;axis<2;++axis){
            const auto key=std::string(isScreen?"screen":"widget")+std::to_string(axis);
            auto text=std::to_string(int(axis?size.Y:size.X));
            const bool editing=e.activeEditKey==key;
            b.UiButton({x+54+55*axis,row,50,20},editing?e.EditDisplay(6):text,editing?UiCol(31,82,110):UiCol(42,51,65),322,[key,text,isScreen,axis]{
                GEditor.StartInlineEdit(key,text,true,[isScreen,axis](const std::string& input){
                    auto& target=isScreen?GEditor.View().screen:GEditor.View().custom;
                    char* end=nullptr;
                    const long v=std::strtol(input.c_str(),&end,10);
                    if(input.empty() || *end || v<1 || v>16384)return;
                    (axis?target.Y:target.X)=float(v);
                    GEditor.SetPreviewSize(GEditor.View().mode);
                });
            },11,true);
        }
        row+=24;
    };
    if(screen)sizeRow(true);
    if(custom)sizeRow(false);
    b.currentPanelIdx=-1;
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

struct ToolbarButton { std::string text; float width; std::function<void(const FRect&)> run; bool on = false; };
std::vector<ToolbarButton> ToolbarButtons() {
    auto grid = [](const FRect& r) {
        std::vector<ContextMenuItem> items;
        for(int size:{0,1,2,4,8,16,24,32,64})
            items.push_back(GEditor.Command(size?std::to_string(size)+" px":"Off",size==GEditor.gridSize?"On":"",[size]{
                GEditor.gridSize=float(size);
                GEditor.hudDirty=true;
                if(GEditor.writeCode)GEditor.RememberFile(GEditor.filePath);
            }));
        GEditor.OpenMenu(std::move(items),r.X,r.Y+r.Height);
    };
    return {
        {"File", 42, [](const FRect& r) { GEditor.OpenMenu(GEditor.FileMenu(), r.X, r.Y + r.Height); }},
        {"Undo", 44, [](const FRect&) { GEditor.History(false); }},
        {"Redo", 44, [](const FRect&) { GEditor.History(true); }},
        {"Align", 44, [](const FRect& r) { GEditor.OpenMenu(GEditor.AlignmentMenu(), r.X, r.Y + r.Height); }},
        {"Snap", 42, [](const FRect&) { GEditor.snapping = !GEditor.snapping; GEditor.hudDirty = true; }, GEditor.snapping},
        {"Grid "+(GEditor.gridSize>0?FormatFloat(GEditor.gridSize):std::string("off")), 62, grid, GEditor.gridSize > 0},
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
