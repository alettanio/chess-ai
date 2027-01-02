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
    assert(GFunctions.LoadText(R"({"classes":[
        {"name":"StudioUI","file":"src/App/StudioUI.hpp","functions":[
            {"name":"OpenWindow","params":[{"name":"Class","type":"string"}],"meta":{"Opens":"Custom"}},
            {"name":"SetSensitivity","params":[{"name":"Value","type":"float"}],"meta":{"Tooltip":"Speed"}},
            {"name":"OpenSettings","meta":{"Opens":"SettingsWindow"}}]},
        {"name":"SettingsWindow","super":"UserWidget","widget":true,"file":"src/App/UI/SettingsWindow.hpp","functions":[],
            "properties":[{"name":"Title","type":"TextBlock","meta":{"BindWidget":""}}]}]})"));
    auto call=[](const char* name,std::vector<BppValue> args={}){
        return BPP::FHudEventBinding{BPP::EHudEventSlot::OnClicked,"StudioUI",name,std::move(args)};
    };
    const char* temp="build/hud-history-test.hud";
    const auto slot=uint8_t(BPP::EHudEventSlot::OnClicked);

    // The layout of the engine: every tab is a class, and saving it again changes no value.
    {
        BPP::FHudDocument disk,again;
        assert(BPP::LoadHudDocument(kDefaultHudSavePath,disk)==BPP::HResult::SUCES&&disk.Classes.size()>=16);
        EditorState editor;
        assert(editor.LoadFromFile(kDefaultHudSavePath)&&!editor.IsModified());
        assert(editor.pages.size()==disk.Classes.size()&&editor.nodes.size()==disk.Records.size());
        for(unsigned tab=0;tab<editor.pages.size();++tab){
            editor.SwitchPage(tab);
            assert(editor.DocumentId()&&editor.FindNode(editor.DocumentId())->type==WidgetType::UserWidget);
            editor.ComputeAllNodeRects();
        }
        assert(editor.past.empty());
        assert(editor.SaveToFile(temp)&&BPP::LoadHudDocument(temp,again)==BPP::HResult::SUCES);
        assert(BPP::LoadHudNames(kDefaultHudSavePath,disk)&&BPP::LoadHudNames(temp,again));
        for(size_t i=0;i<disk.Records.size();++i)assert(disk.Records[i].Name==again.Records[i].Name);
        assert(EditorState::SamePages(disk.Classes,again.Classes)&&disk.Records.size()==again.Records.size());
        std::unordered_map<uint32_t,uint8_t> types;
        for(const auto& record:disk.Records)types[record.WidgetId]=record.TypeMarker;
        for(const auto& entry:disk.Classes){
            const auto before=BPP::CreateWidget(disk.PageRecords(entry.RootId)),after=BPP::CreateWidget(again.PageRecords(entry.RootId));
            const auto& a=before->Content.allWidgets;const auto& b=after->Content.allWidgets;
            assert(a.size()==b.size());
            for(size_t i=0;i<a.size();++i){
                assert(before->Content.widgetIds[i]==after->Content.widgetIds[i]&&a[i]->VisibilityState==b[i]->VisibilityState);
                const auto* type=BPP::FindWidgetClass(types.at(before->Content.widgetIds[i]));
                for(const auto* list:{&type->Properties,&type->FixedProperties})for(const auto& property:*list)
                    if(property.Get(*a[i]).AsString()!=property.Get(*b[i]).AsString()){
                        std::cerr<<entry.ClassName<<" "<<type->Name<<" #"<<before->Content.widgetIds[i]<<" "<<property.Name<<": "<<property.Get(*a[i]).AsString()<<" became "<<property.Get(*b[i]).AsString()<<'\n';
                        assert(!"a property changed while saving");
                    }
            }
        }
    }
    // Files from old editors: ID ranges become classes and numbers become functions.
    {
        std::vector<BPP::FHudSaveRecord> old(7);
        const uint32_t ids[]={1,10,4000,4010,50000,50040,2005};
        const uint8_t types[]={1,5,7,5,16,5,5};
        for(size_t i=0;i<old.size();++i){old[i].WidgetId=ids[i];old[i].TypeMarker=types[i];old[i].ParentId=i?1:0;}
        old[5].ParentId=50000;
        old[2].VisibilityState=old[3].VisibilityState=BPP::Visibility::Hidden;
        BPP::FHudEventBinding number;number.EventSlot=BPP::EHudEventSlot::OnClicked;number.LegacyId=1000;
        old[1].Events.push_back(number);
        number.LegacyId=404;old[3].Events.push_back(number);
        assert(BPP::SaveHud(temp,old));
        EditorState editor;assert(editor.LoadFromFile(temp));
        assert(editor.pages.size()==4&&editor.pages[0].ClassName=="MainHud");
        const auto settings=editor.FindPage("SettingsWindow"),custom=editor.FindPage("CustomWindow1");
        assert(settings<4&&custom<4&&editor.FindPage("FileMenu")<4&&editor.pages[custom].RootId==50000);
        assert(editor.FindNode(10)->eventBindings.at(slot).FunctionName=="OpenWindow"&&editor.FindNode(10)->eventBindings.at(slot).Args[0].AsString()=="CustomWindow1");
        assert(editor.FindNode(4010)->eventBindings.at(slot).FunctionName=="CloseWindow"&&editor.FindNode(4010)->visibility==BPP::Visibility::Visible);
        editor.PreviewAction(editor.FindNode(10)->eventBindings.at(slot));
        assert(editor.page==custom&&editor.OnPage(*editor.FindNode(50040))&&!editor.OnPage(*editor.FindNode(10)));
        assert(editor.SaveToFile(temp));
        EditorState converted;assert(converted.LoadFromFile(temp)&&EditorState::SamePages(converted.pages,editor.pages));
    }

    EditorState e;
    e.NewDocument();
    assert(e.pages.size()==1&&e.pages[0].ParentClass=="UserWidget"&&e.nodes.size()==2&&!e.IsModified()&&e.past.empty());
    auto id=e.CreateWidget(WidgetType::Button,0,350,400);
    assert(e.FindNode(id)->parentId==e.nodes[1].id&&e.FindNode(id)->pos.X==350);
    e.Track();e.History(false);assert(!e.FindNode(id));
    e.History(true);assert(e.FindNode(id));
    e.DeleteNodeRecursive(id);e.Track();e.History(false);assert(e.FindNode(id));
    e.FindNode(id)->text="Test";e.Track();assert(e.future.empty());
    e.History(false);assert(e.FindNode(id)->text!="Test");
    // "+" adds a class. Its name follows the text of the tab.
    e.AddWindow();
    const auto base=e.DocumentId();
    assert(e.page==1&&e.Title(1)=="Window 1"&&e.pages[1].ClassName=="Window1"&&e.pages[1].ParentClass=="UserWidget");
    assert(e.FindNode(base)->type==WidgetType::UserWidget&&e.CanAppend(base));
    e.FindNode(id)->eventBindings[slot]=call("OpenWindow",{BppValue("Window1")});
    e.Track();
    e.namingPage=1;e.StartInlineEdit("renameTab","My inventory",false);e.CommitInlineEdit();e.Track();
    assert(e.Title(1)=="My inventory"&&e.pages[1].ClassName=="MyInventory");
    assert(e.FindNode(id)->eventBindings.at(slot).Args[0].AsString()=="MyInventory");
    e.History(false);assert(e.pages[1].ClassName=="Window1"&&e.FindNode(id)->eventBindings.at(slot).Args[0].AsString()=="Window1");
    e.History(true);assert(e.pages[1].ClassName=="MyInventory");
    auto widget=e.CreateWidget(WidgetType::CanvasPanel,0,800,400);
    assert(e.OnPage(*e.FindNode(widget))&&e.FindNode(widget)->parentId==base&&!e.CanAppend(base));
    // Names of engine classes and widget types are taken. The class of the engine keeps its name.
    e.AddWindow("SettingsWindow");assert(e.pages[2].ClassName=="SettingsWindow_2");
    e.AddWindow("Button");assert(e.pages[3].ClassName=="Button_2");
    e.AddWindow("Button");assert(e.pages[4].ClassName=="Button_3");
    e.pages[2].ClassName="SettingsWindow";
    e.RenamePage(2,"Options");assert(e.Title(2)=="Options"&&e.pages[2].ClassName=="SettingsWindow");
    assert(e.Destination(call("OpenSettings"))==2&&e.MissingWidgets(2)==std::vector<std::string>{"Title"}&&e.MissingWidgets(1).empty());
    e.Track();
    e.SwitchPage(0);
    auto before=e.past.size();
    auto& link=e.FindNode(id)->eventBindings.at(slot);
    assert(e.ActionName(link)=="Open My inventory");
    e.ComputeAllNodeRects();
    auto r=e.DesignToScreenRect(e.FindNode(id)->designRect);
    e.OpenContextMenu(r.X+5,r.Y+5);
    assert(!e.menuItems.empty() && e.menuItems.front().label=="Rename");
    e.CloseMenu();
    e.PreviewAction(e.FindNode(id)->eventBindings.at(slot));
    assert(e.page==1&&e.past.size()==before);
    assert(e.SaveToFile(temp)&&!e.IsModified());
    EditorState loaded;assert(loaded.LoadFromFile(temp));
    loaded.PreviewAction(loaded.FindNode(id)->eventBindings.at(slot));
    assert(loaded.Title(loaded.page)=="My inventory");
    loaded.DeleteWindow();
    assert(!loaded.FindNode(base)&&!loaded.FindNode(widget)&&!loaded.FindNode(id)->eventBindings.count(slot)&&loaded.pages.size()==4);
    loaded.History(false);
    assert(loaded.FindNode(widget)&&loaded.pages.size()==5&&loaded.FindNode(id)->eventBindings.at(slot).FunctionName=="OpenWindow");
    loaded.History(true);assert(!loaded.FindNode(base)&&loaded.pages.size()==4);
    loaded.SwitchPage(0);loaded.DeleteWindow();assert(loaded.pages.size()==4);
    for(int i=0;i<24;i++)loaded.AddWindow();
    assert(loaded.Title(loaded.page)=="Window 24"&&loaded.Pages().size()==28);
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
        GEditor.Select(id,false);
        hud=BuildEditorHud();
        GEditor.CleanupBeforeExit();
    }
    {
        using namespace BPP;
        using namespace BPP::Slate;
        EditorState doc;
        doc.nextNodeId=80000;
        const auto page=[&](const char* file){BPP::FHudDocument d;assert(LoadHudDocument(file,d)==HResult::SUCES);d.Records.front().ParentId=0;return CreateWidget(d.Records);};
        assert(!doc.CreateWidget(WidgetType::UserWidget,0,0,0));
        doc.AddWindow("Popup");
        auto container=doc.DocumentId();
        auto cache=doc.CreateWidget(WidgetType::InvalidationBox,container,0,0);
        auto target=doc.CreateWidget(WidgetType::RetainerBox,cache,0,0);
        auto tabs=doc.CreateWidget(WidgetType::WidgetSwitcher,target,0,0);
        auto a=doc.CreateWidget(WidgetType::Image,tabs,0,0);
        auto b=doc.CreateWidget(WidgetType::Button,tabs,0,0);
        assert(doc.PreviewVisible(*doc.FindNode(b))&&!doc.PreviewVisible(*doc.FindNode(a)));
        doc.FindNode(container)->padding=FMargin(2);
        doc.FindNode(target)->phaseCount=3;
        assert(doc.SaveToFile(temp));
        auto source=page(temp);
        assert(source&&!source->IsInViewport()&&source->WidgetTree->AllWidgets.num()==6);
        Viewport view;
        auto* live=source->AddToViewport(view,10);
        assert(live==source->AddToViewport(view,10)&&view.Num()==1);
        assert(live->nodes.size()==7&&live->nodes[1].Source==source->WidgetTree->RootWidget);
        auto& widgets=source->Content.allWidgets;
        assert(live->nodes.back().id==b&&live->nodes.back().As<Button>()==widgets.back().get());
        auto* u=dynamic_cast<UserWidget*>(widgets[0].get());
        assert(u&&u->WidgetTree->AllWidgets.num()==5&&u->Padding.Left==2);
        assert(live->ZOrder==10);
        auto* inv=dynamic_cast<InvalidationBox*>(widgets[1].get());
        auto* box=dynamic_cast<RetainerBox*>(widgets[2].get());
        auto* sw=dynamic_cast<WidgetSwitcher*>(widgets[3].get());
        assert(inv&&box&&sw&&sw->GetActiveWidget()==widgets[5].get());
        assert(view.HitTest({70,70},{800,600})==widgets[5].get());
        assert(sw->SetActiveWidgetIndex(0)&&!sw->SetActiveWidgetIndex(9));
        assert(!view.HitTest({70,70},{800,600}));
        assert(dynamic_cast<WidgetSwitcher*>(source->Content.allWidgets[3].get())->ActiveWidgetIndex==0);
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
        auto second=page(temp);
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
        d.gridSize=0; // Test unconstrained group dragging.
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
        BPP::FHudDocument document;assert(BPP::LoadHudDocument(temp,document)==BPP::HResult::SUCES);
        auto source=BPP::CreateWidget(document.Records);assert(source);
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
        GEditor.AddWindow("HUD Test");
        hud=BuildEditorHud();
        auto wrapper=GEditor.DocumentId();
        assert(wrapper&&GEditor.nodes.size()==1&&GEditor.Title(GEditor.page)=="HUD Test");
        click(16,151);
        assert(GEditor.paletteDrag==int(WidgetType::CanvasPanel));
        GEditor.HandleMouseMove(600,300);
        GEditor.HandleLeftUp(600,300);
        hud=BuildEditorHud();
        const int offset=int(GEditor.TreeTop())-60;
        assert(!GEditor.CanAppend(wrapper)&&GEditor.nodes.size()==2);
        click(11,104+offset);
        assert(GEditor.collapsed.count(wrapper));
        click(11,104+offset);
        assert(!GEditor.collapsed.count(wrapper));
        click(75,127+offset);
        assert(GEditor.selectedNodeId==GEditor.nodes.back().id);
        assert(GEditor.GetPropertiesPanelWidth()>0);
        GEditor.HandleLeftUp(75,127+offset);
        auto root=GEditor.selectedNodeId;
        auto branch=GEditor.CreateWidget(WidgetType::CanvasPanel,root,0,0);
        auto nested=GEditor.CreateWidget(WidgetType::Button,branch,0,0);
        auto destination=GEditor.CreateWidget(WidgetType::Border,root,0,0);
        GEditor.Track();
        hud=BuildEditorHud();
        click(85,151+offset);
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

    // Code finds widgets by name, so names are part of the file and unique on a page.
    {
        EditorState named;
        named.NewDocument();
        named.nextNodeId=3000000000u;
        const uint32_t panel=named.CreateWidget(WidgetType::CanvasPanel,0,220,180),child=named.CreateWidget(WidgetType::Button,panel,240,200);
        assert(panel>=3000000000u&&child>=2&&panel!=child);
        named.Track();
        named.Select(panel,false);
        named.StartInlineEdit("nodeName","",false);
        named.editBuffer="Inventory list";
        named.CommitInlineEdit();named.Track();
        assert(named.FindNode(panel)->name=="Inventory list");
        named.History(false);assert(named.FindNode(panel)->name.empty());
        named.History(true);assert(named.FindNode(panel)->name=="Inventory list");
        named.FindNode(child)->name="Accept";
        named.Select(child,false);named.Duplicate();
        const auto copy=named.selectedNodeId;
        assert(copy!=child&&named.FindNode(copy)->name=="Accept_2");
        named.Duplicate();assert(named.FindNode(named.selectedNodeId)->name=="Accept_3");
        named.Select(copy,false);named.StartInlineEdit("nodeName","",false);named.editBuffer="Accept";named.CommitInlineEdit();
        assert(named.FindNode(copy)->name=="Accept_2");
        named.AddWindow("Other");
        assert(named.UniqueName("Accept",0)=="Accept");
        named.SwitchPage(0);
        named.ComputeAllNodeRects();
        const FRect sr=named.DesignToScreenRect(named.FindNode(panel)->designRect);
        named.OpenContextMenu(sr.X+2,sr.Y+2);
        assert(!named.menuItems.empty() && named.menuItems.front().label=="Rename");
        assert(std::none_of(named.menuItems.begin(),named.menuItems.end(),[](const auto& item){return item.isAdd||item.isAddChildren||item.isProperties;}));
        named.CloseMenu();
        // A widget without an ID and a page is repaired while saving.
        EditorNode lost;lost.type=WidgetType::Image;lost.name="Repaired";
        named.nodes.push_back(lost);
        const std::string file="build/hud-names-test.hud";
        named.FindNode(panel)->data.bIsVariable=true;
        std::filesystem::remove(BPP::HudNamesPath(file));
        // Two files are written. The engine only gets the name that code uses.
        assert(named.SaveToFile(file)&&!named.IsModified()&&std::filesystem::exists(BPP::HudNamesPath(file)));

        BPP::FHudDocument document;
        assert(BPP::LoadHudDocument(file,document)==BPP::HResult::SUCES);
        std::unordered_set<uint32_t> seen;
        for(const auto& record:document.Records)assert(record.WidgetId>1&&seen.insert(record.WidgetId).second);
        assert(seen.count(panel)&&seen.count(child));
        assert(BPP::InitHud(file)==BPP::HResult::SUCES);
        auto live=BPP::CreateWidget(document.Classes[0].ClassName);
        assert(live&&live->GetWidgetFromName("Inventory list")&&!live->GetWidgetFromName("Accept"));
        live.reset();
        BPP::DestroyHud();
        EditorState reloaded;
        assert(reloaded.LoadFromFile(file)&&reloaded.FindNode(panel)->name=="Inventory list"&&reloaded.FindNode(child)->name=="Accept");
        reloaded.DeleteNodeRecursive(child);reloaded.Track();
        assert(reloaded.SaveToFile(file));
        EditorState after;assert(after.LoadFromFile(file)&&!after.FindNode(child));
        reloaded.History(false);
        assert(reloaded.FindNode(child)&&reloaded.FindNode(child)->name=="Accept");
    }
    // Names of old files were kept beside them.
    {
        std::vector<BPP::FHudSaveRecord> old(2);
        old[0].WidgetId=1;old[0].TypeMarker=1;old[1].WidgetId=77;old[1].ParentId=1;old[1].TypeMarker=5;
        assert(BPP::SaveHud("build/hud-old-names.hud",old));
        std::ofstream("build/hud-old-names.names")<<"# comment\n77=Start\nbroken\n99999999999=No\n";
        EditorState editor;assert(editor.LoadFromFile("build/hud-old-names.hud")&&editor.FindNode(77)->name=="Start");
    }

    // Any number of files: save as, single tabs, adding tabs and links between them.
    {
        namespace fs=std::filesystem;
        const std::string folder="build/hud-files/";
        fs::remove_all(folder);fs::create_directories(folder);
        EditorState editor;
        editor.NewDocument();
        const auto button=editor.CreateWidget(WidgetType::Button,0,100,100);
        editor.FindNode(button)->name="Open";
        editor.AddWindow("Bag");
        const auto inner=editor.CreateWidget(WidgetType::CanvasPanel,0,0,0);
        const auto next=editor.CreateWidget(WidgetType::Button,inner,40,40);
        editor.AddWindow("Map");
        editor.FindNode(button)->eventBindings[slot]=call("OpenWindow",{BppValue("Bag")});
        editor.FindNode(next)->eventBindings[slot]=call("OpenWindow",{BppValue("Map")});
        editor.Track();
        assert(editor.SaveAs(folder+"first")&&editor.filePath==folder+"first.hud"&&!editor.IsModified());
        assert(fs::exists(folder+"first.hud")&&fs::exists(folder+"first.names")&&editor.recentFiles.front()==folder+"first.hud");
        editor.SaveCopy(folder+"copy.hud");
        assert(editor.filePath==folder+"first.hud"&&fs::exists(folder+"copy.names"));
        assert(editor.ExportPage(editor.FindPage("Bag"),folder+"bag.hud"));
        EditorState one;assert(one.LoadFromFile(folder+"bag.hud")&&one.pages.size()==1&&one.Title(0)=="Bag"&&one.nodes.size()==3);
        // The same tabs again: classes get new names and the links follow them.
        const auto before=editor.nodes.size();
        assert(editor.ImportPages(folder+"copy.hud")==3&&editor.pages.size()==6&&editor.nodes.size()==before*2);
        assert(editor.pages[4].ClassName=="Bag_2"&&editor.pages[5].ClassName=="Map_2");
        std::unordered_set<uint32_t> ids;
        for(const auto& n:editor.nodes)assert(ids.insert(n.id).second);
        const auto copied=std::find_if(editor.nodes.begin()+before,editor.nodes.end(),[](const auto& n){return n.name=="Open";});
        assert(copied!=editor.nodes.end()&&copied->eventBindings.at(slot).Args[0].AsString()=="Bag_2");
        editor.History(false);assert(editor.pages.size()==3&&editor.nodes.size()==before);
        editor.History(true);assert(editor.pages.size()==6);
        assert(!editor.ImportPages(folder+"missing.hud")&&!editor.Open(folder+"missing.hud")&&editor.filePath==folder+"first.hud");
        // Without the second file the layout still works. Only the names are gone.
        fs::remove(folder+"first.names");
        EditorState bare;assert(bare.Open(folder+"first.hud")&&bare.pages.size()==3&&bare.Title(1)=="Bag"&&bare.FindNode(button)->name.empty());
        // Bound names stay in the engine file by themselves.
        bare.AddWindow("Options");bare.pages.back().ClassName="SettingsWindow";
        const auto title=bare.CreateWidget(WidgetType::TextBlock,0,0,0);
        bare.FindNode(title)->name="Title";
        assert(bare.IsBoundName(*bare.FindNode(title))&&bare.SaveAs(folder+"zażółć gęślą.hud"));
        BPP::FHudDocument engine;
        assert(BPP::LoadHudDocument(bare.filePath,engine)==BPP::HResult::SUCES&&engine.Records.back().Name=="Title");
        // The real file name has these letters, not their UTF-8 bytes.
        assert(fs::exists(fs::path(folder)/L"za\u017c\u00f3\u0142\u0107 g\u0119\u015bl\u0105.hud"));
        EditorState polish;assert(polish.Open(bare.filePath)&&polish.FindNode(title)->name=="Title"&&polish.FindNode(title)->data.bIsVariable);
        fs::remove_all(folder);
    }

    {
        namespace fs=std::filesystem;
        const auto dir=fs::absolute("build/hud-sync-test");
        fs::remove_all(dir);
        fs::create_directories(dir);
        std::string file,error;
        assert(FProject::Create({"HudTest",dir.generic_u8string(),"",false,false},file,error));
        assert(FProject::Get().Open(file,error));
        ScriptFiles::CreateHud("FirstPanel");
        { std::ofstream manual(fs::u8path(FProject::Get().Source("UI/FirstPanel.hpp")),std::ios::app);
          manual<<"\n// User code must stay in the file\n"; }
        EditorState edit;
        assert(edit.Open(EditorState::ProjectPath(fs::u8path(BPP::ProjectHudFile()))));
        assert(edit.FileMenu().size()==2);
        auto id=edit.CreateWidget(WidgetType::Button,0,20,20);
        edit.Track();
        ScriptFiles::CreateHud("SecondPanel");
        assert(edit.SyncProjectPages() && edit.pages.size()==2 && edit.FindNode(id));
        edit.History(false);
        assert(edit.pages.size()==2 && !edit.FindNode(id));
        edit.History(true);
        assert(edit.FindNode(id) && edit.SaveToFile(edit.filePath));
        const auto textId=edit.CreateWidget(WidgetType::TextBlock,0,180,90);
        auto* label=edit.FindNode(textId);
        label->text="Default";
        label->name="Caption";
        edit.Expose(*label,true);
        const auto meter=edit.CreateWidget(WidgetType::ProgressBar,0,100,150);
        edit.Expose(*edit.FindNode(meter),true);
        edit.SetPreviewSize(EditorState::SizeMode::Custom);
        assert(edit.FrameSize().X==640 && edit.FindNode(edit.DocumentId())->designRect.Width==640);
        edit.SetPreviewSize(EditorState::SizeMode::CustomScreen);
        assert(edit.FrameSize().X==1920 && edit.layoutSize.X==640);
        edit.SetPreviewSize(EditorState::SizeMode::Desired);
        assert(edit.layoutSize.X==340 && edit.FrameSize().Y==170);
        edit.SetPreviewSize(EditorState::SizeMode::DesiredScreen);
        assert(edit.FrameSize().X==1920 && edit.layoutSize.X==340);
        // Every tab has its own size. The other one still fills the screen.
        edit.SwitchPage(1);
        assert(edit.layoutSize.X==1920 && !edit.OnScreen());
        edit.SetPreviewSize(EditorState::SizeMode::Custom);
        edit.SwitchPage(0);
        assert(edit.layoutSize.X==340 && edit.OnScreen());
        edit.SetPreviewSize(EditorState::SizeMode::Fill);
        edit.SwitchPage(1);
        assert(edit.layoutSize.X==640);
        edit.SetPreviewSize(EditorState::SizeMode::Fill);
        edit.SwitchPage(0);
        const auto box=edit.CreateWidget(WidgetType::Border,0,40,300);
        edit.Expose(*edit.FindNode(box),true);
        assert(!edit.CanEmbed("FirstPanel"));
        edit.SwitchPage(1);
        assert(edit.CanEmbed("FirstPanel"));
        auto first=edit.CreateWidget(WidgetType::UserWidget,0,10,10,true,"FirstPanel");
        auto second=edit.CreateWidget(WidgetType::UserWidget,0,500,10,true,"FirstPanel");
        assert(first && second && !edit.CanAppend(first));
        edit.SetProperty(*edit.FindNode(first),BPP::HudOverridePrefix(textId)+"Text",BppValue("Override"));
        edit.SetProperty(*edit.FindNode(first),BPP::HudOverridePrefix(meter)+"Percent",BppValue(.25f));
        edit.ComputeAllNodeRects();
        auto caption=[](BPP::Widget* widget){
            auto* instance=dynamic_cast<BPP::UserWidget*>(widget);
            assert(instance);
            auto* title=dynamic_cast<BPP::TextBlock*>(instance->GetWidgetFromName("Caption"));
            assert(title);
            return title->Text;
        };
        assert(caption(edit.treeNodes.at(first))=="Override" && caption(edit.treeNodes.at(second))=="Default");
        edit.SwitchPage(0);
        assert(!edit.CanEmbed("SecondPanel"));
        assert(edit.SaveToFile(edit.filePath));
        std::ifstream input(fs::u8path(FProject::Get().Source("UI/FirstPanel.hpp")));
        std::string source((std::istreambuf_iterator<char>(input)),{});
        assert(source.find("BPP::TextBlock* Caption = nullptr;")!=std::string::npos);
        assert(source.find("// User code must stay in the file")!=std::string::npos);
        input.close();
        auto& library=BPP::FWidgetLibrary::Get();
        assert(library.Load(BPP::ProjectHudPackage())==BPP::HResult::SUCES);
        auto parent=BPP::CreateWidget(std::string("SecondPanel"));
        assert(parent && parent->Content.allWidgets.size()==3);
        assert(caption(parent->Content.allWidgets[1].get())=="Override");
        assert(caption(parent->Content.allWidgets[2].get())=="Default");
        auto* embedded=dynamic_cast<BPP::UserWidget*>(parent->Content.allWidgets[1].get());
        assert(dynamic_cast<BPP::ProgressBar*>(embedded->GetWidgetFromName("ProgressBar"))->Percent==.25f);
        parent.reset();
        library.Clear();
        EditorState read;
        assert(read.LoadFromFile(BPP::ProjectHudPackage()) && read.pages.size()==2 && read.FindNode(id));
        read.SwitchPage(read.FindPage("SecondPanel"));
        assert(read.page==1 && read.DocumentId());
        read.DeleteWindow();
        assert(read.pages.size()==2);
        read.splitter=1;read.HandleMouseMove(0,0);assert(read.TreeWidth()==164);
        read.splitter=2;read.HandleMouseMove(int(read.windowW),0);assert(read.GetPropertiesPanelWidth()==210);
        read.splitter=3;read.HandleMouseMove(0,0);assert(read.TreeTop()==kTitleBarHeight+152);
        GEditor=EditorState{};
        assert(GEditor.Open(edit.filePath));
        GEditor.SwitchPage(1);
        GEditor.Select(first,false);
        auto hud=BuildEditorHud();
        auto click=[&](int x,int y){
            auto* target=HitTestUiTree(x,y,EUiHitFlags::LeftClick);
            assert(target && DispatchUiHit(target,MouseDOWN,1,x,y));
            hud=BuildEditorHud();
        };
        auto mode=GEditor.SizeButton();
        click(int(mode.X+12),int(mode.Y+10));
        assert(GEditor.menuItems.size()==5 && GEditor.menuItems.back().label=="Desired on screen");
        auto custom=GEditor.menuItems[1].rect;
        click(int(custom.X+9),int(custom.Y+8));
        assert(GEditor.CustomMode() && !GEditor.OnScreen());
        click(int(GEditor.TreeWidth()-46),kTitleBarHeight+14);
        assert(GEditor.paletteTab=="UserWidgets");
        click(40,151);
        assert(GEditor.dragClass=="FirstPanel");
        GEditor.HandleMouseMove(550,360);
        GEditor.HandleLeftUp(550,360);
        assert(BPP::HudClassRef(GEditor.FindNode(GEditor.selectedNodeId)->data)=="FirstPanel");
        hud=BuildEditorHud();
        bool found=false;
        for(auto& widget:hud.allWidgets)if(auto* label=dynamic_cast<BPP::TextBlock*>(widget.get());label && label->Text=="Default"){
            auto* slot=dynamic_cast<BPP::CanvasPanelSlot*>(label->Slot);
            if(!slot || slot->LayoutData.Offsets.Left<GEditor.windowW-GEditor.GetPropertiesPanelWidth())continue;
            click(int(slot->LayoutData.Offsets.Left+8),int(slot->LayoutData.Offsets.Top+6));
            found=true;
            break;
        }
        assert(found && GEditor.activeEditKey=="prop:"+BPP::HudOverridePrefix(textId)+"Text");
        GEditor.editBuffer="Third";
        GEditor.CommitInlineEdit();
        GEditor.ComputeAllNodeRects();
        assert(caption(GEditor.treeNodes.at(GEditor.selectedNodeId))=="Third");
        assert(caption(GEditor.treeNodes.at(first))=="Override");
        {
            // A color that is set for a variable of an instance is visible on the canvas at once.
            auto painted=[&](BPP::FLinearColor wanted){
                hud=BuildEditorHud();
                BPP::Slate::BuildHudGeometry(hud,{float(GEditor.windowW),float(GEditor.windowH)},nullptr,nullptr);
                const auto* v=reinterpret_cast<const Vertex_hud*>(BPP::Slate::GetVertexData());
                size_t count=0;
                for(size_t i=0;i<BPP::Slate::GetVertexDataSizeBytes()/sizeof(Vertex_hud);++i)
                    count+=std::abs(v[i].color.r-wanted.R)<.01f&&std::abs(v[i].color.g-wanted.G)<.01f&&std::abs(v[i].color.b-wanted.B)<.01f&&v[i].color.a>.9f&&v[i].pos.x>GEditor.TreeWidth()&&v[i].pos.x<GEditor.windowW-GEditor.GetPropertiesPanelWidth();
                BPP::Slate::ClearCpuBuffers();
                return count;
            };
            const BPP::FLinearColor red{.8f,.1f,.2f,1};
            const auto variable=std::find_if(GEditor.nodes.begin(),GEditor.nodes.end(),[](const auto& n){return n.type==WidgetType::Border;});
            assert(variable!=GEditor.nodes.end());
            const auto source=variable->id;
            const size_t before=painted(red);
            GEditor.SetProperty(*GEditor.FindNode(first),BPP::HudOverridePrefix(source)+"BrushColor",BppValue(BPP::FormatColor(red)));
            assert(painted(red)>before);
            // The color of an outline without a width could not be seen. Choosing it gives the outline a width.
            const BPP::FLinearColor yellow{1,1,.1f,1};
            const auto outline=BPP::HudOverridePrefix(source)+"OutlineColor";
            assert(!painted(yellow));
            auto& instance=*GEditor.FindNode(first);
            GEditor.SetProperty(instance,outline,BppValue(BPP::FormatColor(yellow)));
            assert(!painted(yellow));
            GEditor.ShowColor(*GEditor.FindNode(first),outline);
            assert(painted(yellow)>=4);
            // A width that was chosen already stays.
            const auto width=BPP::HudOverridePrefix(source)+"OutlineThickness";
            GEditor.SetProperty(*GEditor.FindNode(first),width,BppValue(5.f));
            GEditor.ShowColor(*GEditor.FindNode(first),outline);
            for(const auto& [key,value]:GEditor.FindNode(first)->data.Props)assert(key!=width||value.AsFloat()==5);
            assert(Inspector::HexText(red)=="#CC1A33");
        }
        GEditor.CleanupBeforeExit();
        FProject::Get().Close();
        if(!std::getenv("BPP_KEEP_HUD_FIXTURE"))fs::remove_all(dir);
    }
    std::cout<<"Classes, names, old files, tab scrolling, preview, bindings, drag, save/load and history verified.\n";
    NwxDestroy();
}
