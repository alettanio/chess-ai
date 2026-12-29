#include "HUDEditor/HudEditor.cpp"
#include "Slate/Slate.hpp"
#include <cassert>
#include <iostream>

int main(){
    static_assert(sizeof(BPP::FHudSaveRecord::WidgetId) == 4, "WidgetId must be 32-bit");
    static_assert(sizeof(BPP::FHudSaveRecord::ParentId) == 4, "ParentId must be 32-bit");
    static_assert(sizeof(EditorNode::id) == 4, "EditorNode::id must be 32-bit");
    static_assert(sizeof(EditorNode::parentId) == 4, "EditorNode::parentId must be 32-bit");
    static_assert(sizeof(decltype(BPP::HudDraw::widgetIds)::value_type) == 4, "HudDraw::widgetIds must be 32-bit");
    Nwxinit();
    // A small list keeps the test independent of the game that was built last.
    assert(GFunctions.LoadText(R"({"classes":[{"name":"StudioUI","functions":[
        {"name":"OpenWindow","params":[{"name":"Window","type":"int32_t"}],"meta":{"Opens":"Custom"}},
        {"name":"SelectToolRow","params":[{"name":"Row","type":"int32_t"}]},
        {"name":"SetSensitivity","params":[{"name":"Value","type":"float"}],"meta":{"Tooltip":"Speed"}},
        {"name":"OpenSettings","meta":{"Opens":"Settings"}},{"name":"ShowFirstTab"},{"name":"ShowSecondTab"}]}]})"));
    auto call=[](const char* name,std::vector<BppValue> args={}){
        return BPP::FHudEventBinding{BPP::EHudEventSlot::OnClicked,"StudioUI",name,std::move(args)};
    };
    const char* temp="build/hud-history-test.hud";
    std::vector<BPP::FHudSaveRecord> records;
    assert(BPP::LoadHudRecords(kDefaultHudSavePath,records));
    PopupLayouts::Expand(records);
    assert(!PopupLayouts::Expand(records));
    assert(BPP::SaveHud("build/hud-expanded.hud",records));
    EditorState e;
    assert(e.LoadFromFile("build/hud-expanded.hud"));
    for(unsigned tab=0;tab<PopupLayouts::Tabs;++tab){
        e.SwitchPage(tab);
        assert(std::any_of(e.nodes.begin(),e.nodes.end(),[&](auto& n){return e.OnPage(n);}));
        if(tab<6)continue;
        auto id=PopupLayouts::bases[tab];
        auto* panel=e.FindNode(id);
        auto p=panel->pos;
        auto screen=e.DesignToScreenRect(panel->designRect);
        int x=int(screen.X+screen.Width/2),y=int(screen.Y+8);
        e.HandleLeftDown(x,y);
        assert(!e.isDragging&&e.selectedNodeId);
        e.HandleMouseMove(x+10,y+10);e.HandleLeftUp(x+10,y+10);
        assert(e.FindNode(id)->pos.X==p.X);
        e.HandleLeftDown(x,y);
        assert(e.isDragging&&e.moveWindow);
        for(int i=1;i<=35;i++){e.HandleMouseMove(x+i,y+2*i);e.Track();}
        e.HandleLeftUp(x+35,y+70);
        auto dest=e.FindNode(id)->pos;
        assert(dest.X!=p.X&&dest.Y!=p.Y);
        e.History(false);
        assert(e.FindNode(id)->pos.X==p.X&&e.FindNode(id)->pos.Y==p.Y);
        e.History(true);
        assert(e.FindNode(id)->pos.X==dest.X&&e.FindNode(id+1)->pos.Y==dest.Y);
        assert(e.SaveToFile(temp));
        EditorState restored;assert(restored.LoadFromFile(temp));
        assert(restored.FindNode(id)->pos.X==dest.X&&restored.FindNode(id)->pos.Y==dest.Y);
        e.History(false);
        assert(e.past.empty());
    }
    e.SwitchPage(6);
    auto bg=e.FindNode(4000);
    float oldX=bg->pos.X,other=e.FindNode(4100)->pos.X;
    e.SetOffset(*bg,oldX+49,bg->pos.Y);
    e.Track();
    assert(e.FindNode(4004)->pos.X==oldX+49+14&&e.FindNode(4100)->pos.X==other);
    e.History(false);
    assert(e.FindNode(4000)->pos.X==oldX);
    e.SwitchPage(0);
    auto id=e.CreateWidget(WidgetType::Button,0,350,400);
    e.Track();e.History(false);assert(!e.FindNode(id));
    e.History(true);assert(e.FindNode(id));
    e.DeleteNodeRecursive(id);e.Track();e.History(false);assert(e.FindNode(id));
    e.FindNode(id)->text="Test";e.Track();assert(e.future.empty());
    e.History(false);assert(e.FindNode(id)->text!="Test");
    e.SwitchPage(6);
    auto slot=uint8_t(BPP::EHudEventSlot::OnClicked);
    auto* graphics=e.FindNode(4012);
    assert(e.ActionName(graphics->eventBindings.at(slot))=="Graphics");
    auto r=e.DesignToScreenRect(graphics->designRect);
    e.OpenContextMenu(r.X+5,r.Y+5);
    assert(e.menuItems.front().preview&&e.menuItems.front().preview->FunctionName=="ShowSecondTab");
    auto before=e.past.size();
    e.PreviewAction(*e.menuItems.front().preview);
    assert(e.page==6&&e.graphics&&e.PreviewText(*e.FindNode(4014))=="Graphics");
    assert(!e.PreviewVisible(*e.FindNode(4025))&&e.past.size()==before);
    auto label=e.PreviewText(*e.FindNode(4021));
    e.PreviewAction(call("SelectToolRow",{BppValue(0)}));
    assert(label!=e.PreviewText(*e.FindNode(4021))&&e.past.size()==before);
    e.PreviewAction(call("ShowFirstTab"));
    assert(!e.graphics&&e.PreviewVisible(*e.FindNode(4025)));
    e.AddWindow();
    auto base=PopupLayouts::CustomFirst;
    assert(e.FindNode(base)&&e.Title(e.page)=="Window 1");
    assert(!e.FindNode(base+4)&&e.CanAppend(base));
    e.namingPage=e.page;e.StartInlineEdit("renameTab","Inventory",false);e.CommitInlineEdit();
    auto widget=e.CreateWidget(WidgetType::Button,0,800,400);
    assert(e.OnPage(*e.FindNode(widget)));
    e.Track();e.SwitchPage(0);
    auto& link=e.FindNode(id)->eventBindings[slot];
    link=call("OpenWindow",{BppValue(0)});
    e.Track();e.PreviewAction(link);
    assert(e.Title(e.page)=="Inventory");
    assert(e.SaveToFile(temp));
    EditorState loaded;assert(loaded.LoadFromFile(temp));
    loaded.PreviewAction(loaded.FindNode(id)->eventBindings.at(slot));
    assert(loaded.Title(loaded.page)=="Inventory");
    loaded.DeleteWindow();
    assert(!loaded.FindNode(base)&&!loaded.FindNode(widget)&&!loaded.FindNode(id)->eventBindings.count(slot));
    loaded.History(false);
    assert(loaded.FindNode(widget)&&loaded.FindNode(id)->eventBindings.at(slot).FunctionName=="OpenWindow");
    loaded.History(true);assert(!loaded.FindNode(base));
    for(int i=0;i<24;i++)loaded.AddWindow();
    assert(loaded.Title(loaded.page)=="Window 24");
    GEditor=std::move(loaded);
    GEditor.windowW=420;
    {
        auto hud=BuildEditorHud();
        assert(GEditor.firstTab>0&&!GEditor.moreTabs);
        GEditor.SwitchPage(0);
        hud=BuildEditorHud();
        assert(GEditor.firstTab==0&&GEditor.moreTabs);
        GEditor.ScrollTabs(-120);assert(GEditor.firstTab==1);
        GEditor.ScrollTabs(120);assert(GEditor.firstTab==0);
        GEditor.SwitchPage(6);
        GEditor.Select(4012,false);
        hud=BuildEditorHud();
        GEditor.CleanupBeforeExit();
    }

    {
        EditorState tabs;assert(tabs.LoadFromFile("build/hud-expanded.hud"));
        tabs.DeleteWindow();assert(tabs.FindNode(4000));
        tabs.SwitchPage(8);tabs.DeleteWindow();
        assert(!tabs.FindNode(4100)&&!tabs.FindNode(4200)&&tabs.FindNode(4000));
        assert(tabs.SaveToFile(temp));
        EditorState reopened;assert(reopened.LoadFromFile(temp));
        assert(!reopened.FindNode(4100)&&!reopened.FindNode(4200));
        tabs.History(false);assert(tabs.FindNode(4100)&&tabs.FindNode(4200));
        for(auto index:{1,2,3,4,5,6,8,9,10}){tabs.SwitchPage(index);tabs.DeleteWindow();}
        assert(tabs.Pages()==std::vector<unsigned>{0});
    }
    {
        using namespace BPP;
        using namespace BPP::Slate;
        EditorState doc;
        doc.nextNodeId=80000;
        assert(!doc.CreateWidget(WidgetType::UserWidget,0,0,0));
        doc.AddWindow("Popup");
        auto container=doc.DocumentId();
        auto cache=doc.CreateWidget(WidgetType::InvalidationBox,container,0,0);
        assert(!doc.CreateWidget(WidgetType::Button,0,0,0));
        auto target=doc.CreateWidget(WidgetType::RetainerBox,cache,0,0);
        auto tabs=doc.CreateWidget(WidgetType::WidgetSwitcher,target,0,0);
        auto a=doc.CreateWidget(WidgetType::Image,tabs,0,0);
        auto b=doc.CreateWidget(WidgetType::Button,tabs,0,0);
        assert(doc.PreviewVisible(*doc.FindNode(b))&&!doc.PreviewVisible(*doc.FindNode(a)));
        doc.FindNode(container)->padding=FMargin(2);
        doc.FindNode(target)->phaseCount=3;
        assert(doc.SaveToFile(temp));
        auto source=CreateWidget(temp);
        assert(source&&!source->IsInViewport()&&source->WidgetTree->AllWidgets.num()==7);
        Viewport view;
        auto* live=source->AddToViewport(view,10);
        assert(live==source->AddToViewport(view,10)&&view.Num()==1);
        assert(live->nodes.size()==8&&live->nodes[1].Source==source->WidgetTree->RootWidget);
        auto& widgets=source->Content.allWidgets;
        assert(live->nodes.back().id==b&&live->nodes.back().As<Button>()==widgets.back().get());
        auto* u=dynamic_cast<UserWidget*>(widgets[1].get());
        assert(u&&u->WidgetTree->AllWidgets.num()==5&&u->Padding.Left==2);
        assert(dynamic_cast<CanvasPanelSlot*>(u->Slot)->ZOrder==0&&live->ZOrder==10);
        auto* inv=dynamic_cast<InvalidationBox*>(widgets[2].get());
        auto* box=dynamic_cast<RetainerBox*>(widgets[3].get());
        auto* sw=dynamic_cast<WidgetSwitcher*>(widgets[4].get());
        assert(inv&&box&&sw&&sw->GetActiveWidget()==widgets[6].get());
        assert(view.HitTest({70,70},{800,600})==widgets[6].get());
        assert(sw->SetActiveWidgetIndex(0)&&!sw->SetActiveWidgetIndex(9));
        assert(!view.HitTest({70,70},{800,600}));
        assert(dynamic_cast<WidgetSwitcher*>(source->Content.allWidgets[4].get())->ActiveWidgetIndex==0);
        std::vector<FHudSaveRecord> extra;
        assert(LoadHudRecords(temp,extra));
        auto combined=records;
        combined.insert(combined.end(),extra.begin()+1,extra.end());
        assert(SaveHud("build/viewport-integration.hud",combined));
        int uploads=0;
        RenderTargets hooks;
        hooks.upload=[](const uint32_t* pixels,uint32_t w,uint32_t h,uint32_t,void* context){
            assert(std::any_of(pixels,pixels+size_t(w)*h,[](uint32_t p){return p!=0;}));
            ++*static_cast<int*>(context);return 17u;
        };
        for(unsigned i=0;i<4;i++){
            hooks.frame=i;
            BuildHudGeometry(view.Draw(),{800,600},nullptr,&uploads,&hooks);
            assert(GetVertexCount()==4&&uploads==1+int(i/3));
        }
        assert(inv->LayoutCache);
        auto generation=inv->Generation;
        hooks.frame=4;
        BuildHudGeometry(view.Draw(),{800,600},nullptr,&uploads,&hooks);
        assert(inv->Generation==generation);
        dynamic_cast<CanvasPanelSlot*>(box->Slot)->LayoutData.Offsets.Left+=4;
        BuildHudGeometry(view.Draw(),{800,600},nullptr,&uploads,&hooks);
        assert(inv->Generation>generation);
        inv->InvalidateCache();assert(!inv->LayoutCache);
        auto second=CreateWidget(temp);
        auto top=second->AddToViewport(view,-10);
        assert(view.Draw().slateLayers.front()==top&&view.Num()==2);
        assert(second->AddToViewport(view,20)==top);
        assert(view.Draw().slateLayers.back()==top&&view.Num()==2);
        second->RemoveFromParent();source->RemoveFromParent();
        assert(!source->GetViewportInstance()&&view.Num()==0&&source->WidgetTree->RootWidget);
    }
    {
        EditorState d;
        d.windowW=1440;d.windowH=900;d.camZoom=1;d.camPanX=d.camPanY=0;
        d.AddWindow("Selection");
        auto root=d.CreateWidget(WidgetType::CanvasPanel,0,0,0);
        auto left=d.CreateWidget(WidgetType::Button,root,0,0);
        auto right=d.CreateWidget(WidgetType::Button,root,0,0);
        d.FindNode(left)->pos={70,100};d.FindNode(right)->pos={350,100};
        d.Track();d.Select(0,false);
        int x=int(d.TreeWidth())+80,y=kTitleBarHeight+110;
        d.HandleLeftDown(x,y,false);d.HandleMouseMove(x+55,y);d.HandleLeftUp(x+55,y);
        assert(d.selectedNodeId==left&&d.FindNode(left)->pos.X==70);
        d.HandleLeftDown(x+280,y,true);d.HandleLeftUp(x+280,y);
        assert(d.selection.size()==2);
        d.HandleLeftDown(x,y,false);d.HandleMouseMove(x+42,y+6);d.HandleLeftUp(x+42,y+6);
        assert(d.FindNode(left)->pos.X==112&&d.FindNode(right)->pos.X==392);
        d.History(false);
        assert(d.FindNode(left)->pos.X==70&&d.FindNode(right)->pos.X==350);
        d.History(true);assert(d.FindNode(right)->pos.X==392);
        d.Select(root,true);d.BeginSelectionDrag(left,x,y);d.HandleMouseMove(x+5,y);d.HandleLeftUp(x+5,y);
        assert(d.FindNode(left)->pos.X==112&&d.FindNode(root)->pos.X==5);
        auto border=d.CreateWidget(WidgetType::Border,root,0,0);
        auto row=d.CreateWidget(WidgetType::HorizontalBox,border,0,0);
        assert(!d.CreateWidget(WidgetType::Button,border,0,0));
        auto child=d.CreateWidget(WidgetType::Button,row,0,0);
        d.FindNode(child)->slotH=BPP::EHorizontalAlignment::HAlign_Right;
        d.FindNode(child)->slotV=BPP::EVerticalAlignment::VAlign_Bottom;
        d.FindNode(border)->padding=BPP::FMargin(9);
        assert(d.SaveToFile(temp));
        auto source=BPP::CreateWidget(temp);assert(source);
        auto* live=source->AddToViewport();
        auto* slot=dynamic_cast<BPP::HorizontalBoxSlot*>(live->nodes.back().Source->Slot);
        assert(slot&&slot->HorizontalAlignment==d.FindNode(child)->slotH&&slot->VerticalAlignment==d.FindNode(child)->slotV);
        assert(dynamic_cast<BPP::Border*>(slot->Parent->Slot->Parent)->Padding.Top==9);
        EditorState round;assert(round.LoadFromFile(temp));
        assert(round.FindNode(child)->slotH==d.FindNode(child)->slotH);
    }
    {
        GEditor=EditorState{};
        GEditor.windowW=1200;GEditor.windowH=720;
        auto hud=BuildEditorHud();
        auto click=[&](int x,int y,int button=1){
            auto* target=HitTestUiTree(x,y,button==1?EUiHitFlags::LeftClick:EUiHitFlags::RightClick);
            assert(target&&DispatchUiHit(target,MouseDOWN,button,x,y));
            hud=BuildEditorHud();
        };
        click(1154,45);
        assert(GEditor.activeEditKey=="newTab");
        GEditor.editBuffer="HUD Test";GEditor.CommitInlineEdit();
        hud=BuildEditorHud();
        auto wrapper=GEditor.DocumentId();
        assert(wrapper&&GEditor.nodes.size()==1&&GEditor.Title(GEditor.page)=="HUD Test");
        click(600,300,2);
        assert(GEditor.menuItems.size()==1&&GEditor.menuItems.front().isAdd);
        auto add=GEditor.menuItems.front().rect;
        click(int(add.X+9),int(add.Y+8));
        for(auto& row:GEditor.subMenuItems)assert(row.first!=WidgetType::UserWidget);
        auto canvas=GEditor.subMenuItems.front().second;
        click(int(canvas.X+9),int(canvas.Y+8));
        assert(!GEditor.CanAppend(wrapper)&&GEditor.nodes.size()==2);
        click(11,104);
        assert(GEditor.collapsed.count(wrapper));
        click(11,104);
        assert(!GEditor.collapsed.count(wrapper));
        click(75,127);
        assert(GEditor.selectedNodeId==GEditor.nodes.back().id);
        assert(GEditor.GetPropertiesPanelWidth()>0);
        GEditor.HandleLeftUp(75,127);
        auto root=GEditor.selectedNodeId;
        auto branch=GEditor.CreateWidget(WidgetType::CanvasPanel,root,0,0);
        auto nested=GEditor.CreateWidget(WidgetType::Button,branch,0,0);
        auto destination=GEditor.CreateWidget(WidgetType::Border,root,0,0);
        GEditor.Track();
        hud=BuildEditorHud();
        click(85,151);
        assert(GEditor.branchId==branch);
        assert(!GEditor.CanDropBranch(root,branch)&&!GEditor.CanDropBranch(branch,nested));
        auto target=GEditor.dropButtons.back();
        assert(target.first==destination);
        int px=int(target.second.X+8),py=int(target.second.Y+8);
        GEditor.HandleMouseMove(px,py);
        hud=BuildEditorHud();
        GEditor.HandleLeftUp(px,py);
        assert(GEditor.FindNode(branch)->parentId==destination&&GEditor.FindNode(nested)->parentId==branch);
        assert(!GEditor.CanDropBranch(destination,branch)&&!GEditor.CanDropBranch(nested,destination));
        GEditor.History(false);assert(GEditor.FindNode(branch)->parentId==root);
        GEditor.History(true);assert(GEditor.FindNode(branch)->parentId==destination);
        assert(GEditor.SaveToFile(temp));
        EditorState loaded;assert(loaded.LoadFromFile(temp));
        assert(loaded.FindNode(branch)->parentId==destination&&loaded.FindNode(nested)->parentId==branch);
        hud=BuildEditorHud();
        bool renamed=false;
        for(int x=6;x<1090;x+=3){
            if(!HitTestUiTree(x,44,EUiHitFlags::RightClick))continue;
            click(x,44,2);renamed=true;break;
        }
        assert(renamed&&GEditor.activeEditKey=="renameTab");
        GEditor.editBuffer="Replacement";GEditor.CommitInlineEdit();
        assert(GEditor.Title(GEditor.page)=="Replacement");
        GEditor.CleanupBeforeExit();
    }

    // Verify editor-only widget names stay in sibling .names file and never enter .hud or InitHud().
    {
        EditorState named;
        assert(named.LoadFromFile("build/hud-expanded.hud"));
        named.SwitchPage(0);
        named.nextNodeId=3000000000u;
        const uint32_t namedId = named.CreateWidget(WidgetType::CanvasPanel, 0, 220, 180);
        const uint32_t childId = named.CreateWidget(WidgetType::Button, namedId, 240, 200);
        assert(namedId >= 2 && childId >= 2 && namedId != childId);
        named.Track();

        const std::string sentinel = "EditorOnlySentinelName = 42";
        named.selectedNodeId = namedId;
        named.StartInlineEdit("nodeName", "", false);
        named.editBuffer = sentinel;
        named.CommitInlineEdit();
        named.Track();
        assert(named.FindNode(namedId)->name == sentinel);

        // Undo/Redo preserves rename history.
        named.History(false);
        assert(named.FindNode(namedId)->name.empty());
        named.History(true);
        assert(named.FindNode(namedId)->name == sentinel);

        named.FindNode(childId)->name = "ActionBtn";
        named.Track();

        // Context menu shows the custom widget name.
        named.ComputeAllNodeRects();
        const FRect sr = named.DesignToScreenRect(named.FindNode(namedId)->designRect);
        named.OpenContextMenu(sr.X + 4.f, sr.Y + 4.f);
        assert(std::any_of(named.menuItems.begin(), named.menuItems.end(), [&](const ContextMenuItem& item) {
            return item.targetNodeId == namedId && item.label == ("Properties: " + sentinel);
        }));
        named.CloseMenu();

        // Inject an invalid ID (0) to verify SaveToFile guarantees unique non-zero WidgetIds.
        EditorNode badNode;
        badNode.id = 0;
        badNode.parentId = 0;
        badNode.type = WidgetType::Image;
        badNode.name = "RepairedWidget";
        named.nodes.push_back(badNode);

        const std::string hudOut = "build/hud-names-test.hud";
        const std::string namesOut = EditorState::WidgetNamesPath(hudOut);
        assert(namesOut == "build/hud-names-test.names");
        assert(named.SaveToFile(hudOut));
        assert(std::filesystem::exists(namesOut));

        // 1) Binary .hud must write v1706 (32-bit IDs) and NOT contain the editor-only sentinel name anywhere.
        {
            std::ifstream rawHud(hudOut, std::ios::binary);
            std::string rawBytes((std::istreambuf_iterator<char>(rawHud)), std::istreambuf_iterator<char>());
            assert(rawBytes.size() >= 6);
            uint16_t savedVersion = 0;
            std::memcpy(&savedVersion, rawBytes.data() + 4, sizeof(savedVersion));
            assert(savedVersion == 1706);
            assert(rawBytes.find(sentinel) == std::string::npos);
            assert(rawBytes.find("ActionBtn") == std::string::npos);
            assert(rawBytes.find("RepairedWidget") == std::string::npos);
        }

        // 2) Every widget saved in .hud has a unique non-zero 32-bit WidgetId.
        std::vector<BPP::FHudSaveRecord> savedRecords;
        assert(BPP::LoadHudRecords(hudOut, savedRecords));
        std::unordered_set<uint32_t> seenIds;
        for (const auto& rec : savedRecords) {
            assert(rec.WidgetId >= 1);
            assert(seenIds.insert(rec.WidgetId).second);
        }
        assert(seenIds.count(namedId) == 1);
        assert(seenIds.count(childId) == 1);

        // 3) Reloading in HudEditor restores all names from sibling .names file by WidgetId.
        EditorState reloaded;
        assert(reloaded.LoadFromFile(hudOut));
        assert(reloaded.FindNode(namedId) && reloaded.FindNode(namedId)->name == sentinel);
        assert(reloaded.FindNode(childId) && reloaded.FindNode(childId)->name == "ActionBtn");
        assert(std::any_of(reloaded.nodes.begin(), reloaded.nodes.end(), [](const EditorNode& n) {
            return n.id >= 2 && n.name == "RepairedWidget";
        }));

        // 4) Runtime InitHud() (used by app.exe) works purely from .hud and ignores .names.
        {
            std::error_code ec;
            std::filesystem::remove(namesOut, ec);
            BPP::HResult hr = BPP::HResult::WRONG_FILE;
            BPP::HudDraw runtimeHud = BPP::InitHud(hudOut, hr);
            assert(hr == BPP::HResult::SUCES);
            assert(runtimeHud.widgetIds.size() == savedRecords.size());
            assert(runtimeHud.allWidgets.size() == savedRecords.size());

            // HudEditor also loads cleanly when .names is absent.
            EditorState withoutNames;
            assert(withoutNames.LoadFromFile(hudOut));
            assert(withoutNames.FindNode(namedId) && withoutNames.FindNode(namedId)->name.empty());
        }

        // 5) Deleting a named widget removes its name on save, and Undo restores both.
        reloaded.DeleteNodeRecursive(childId);
        reloaded.Track();
        assert(reloaded.SaveToFile(hudOut));
        {
            EditorState afterDelete;
            assert(afterDelete.LoadFromFile(hudOut));
            assert(!afterDelete.FindNode(childId));
            assert(afterDelete.FindNode(namedId)->name == sentinel);
        }
        reloaded.History(false);
        assert(reloaded.FindNode(childId) && reloaded.FindNode(childId)->name == "ActionBtn");
    }

    std::cout<<"Windows, widget names sidecar, tab scrolling, preview, bindings, drag, save/load and history verified.\n";
    NwxDestroy();
}
