// Joints, shortcuts and developer tools of the editor.
#include "App/StudioUI.hpp"
#include "Core/Reflection.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Slate/Notifications.hpp"
using namespace BPP;
using namespace BPP::SceneEditor;
using Slate::ENotification;
using Slate::FNotificationManager;

void StudioUI::Connect(Physics::JointType type){
    Begin();
    const int a=scene.active;
    int b=-1;
    for(size_t i=0;i<scene.objects.size();++i)if(int(i)!=a&&scene.objects[i].data.selected){b=int(i);break;}
    if(a<0){FNotificationManager::Get().Add("Select one or two objects first",ENotification::Warning);return;}
    const auto movable=[&](int i){return i>=0&&scene.components[i].body.motion==Physics::Motion::Dynamic;};
    if(!movable(a)&&!movable(b)){FNotificationManager::Get().Add("A joint needs a dynamic object",ENotification::Warning);return;}
    scene.Finish(false);
    scene.Checkpoint();
    const auto position=[&](int i){return scene.objects[size_t(i)].data.position;};
    // Two objects meet in the middle. The world holds a single object from above.
    auto anchor=b<0?position(a):(position(a)+position(b))*.5f;
    if(b<0&&(type==Physics::JointType::Ball||type==Physics::JointType::Distance))anchor.y+=2;
    if(!scene.Connect(type,a,b,anchor)){FNotificationManager::Get().Add("These objects cannot be connected",ENotification::Error);return;}
    FNotificationManager::Get().Add(scene.names[size_t(a)]+" connected to "+(b<0?std::string("the world"):scene.names[size_t(b)]),ENotification::Success);
}
void StudioUI::ConnectBall(){Connect(Physics::JointType::Ball);}
void StudioUI::ConnectHinge(){Connect(Physics::JointType::Hinge);}
void StudioUI::ConnectFixed(){Connect(Physics::JointType::Fixed);}
void StudioUI::ConnectRope(){Connect(Physics::JointType::Distance);}
void StudioUI::Disconnect(){
    Begin();
    if(scene.active<0)return;
    const auto uid=scene.components[size_t(scene.active)].uid;
    std::vector<uint32_t> joints;
    for(size_t i=0;i<scene.world.JointCount();++i){const auto& j=*scene.world.JointAt(i);if(uid&&(j.a==uid||j.b==uid))joints.push_back(j.handle);}
    if(!joints.empty())scene.Checkpoint();
    for(const auto handle:joints)scene.world.RemoveJoint(handle);
    FNotificationManager::Get().Add(joints.empty()?"The object has no joints":"Joints removed: "+std::to_string(joints.size()));
}

void StudioUI::ToggleConsole(){console.Toggle();}
void StudioUI::ToggleProfiler(){
    profiler.SetVisible(!profiler.IsVisible());
    // Scopes cost almost nothing while nobody looks at them.
    FProfiler::Get().SetEnabled(profiler.IsVisible());
    engine.collectSceneStats=profiler.IsVisible();
}
void StudioUI::RunCommand(std::string Line){FConsole::Get().Execute(Line);}

void StudioUI::MapCommands(){
    const auto map=[this](const char* name,const char* label,const char* chord,void (StudioUI::*run)()){
        Slate::FUICommand command;
        command.Name=name;command.Label=label;command.Chord=Slate::FKeyChord::Parse(chord);
        command.Execute=[this,run]{(this->*run)();};
        commands.Map(std::move(command));
    };
    map("View.Profiler","Frame times","F3",&StudioUI::ToggleProfiler);
    map("View.Console","Console","",&StudioUI::ToggleConsole);
    map("Joint.Ball","Ball joint","Ctrl+Alt+B",&StudioUI::ConnectBall);
    map("Joint.Hinge","Hinge","Ctrl+Alt+H",&StudioUI::ConnectHinge);
    map("Joint.Fixed","Fixed joint","Ctrl+Alt+F",&StudioUI::ConnectFixed);
    map("Joint.Rope","Rope","Ctrl+Alt+R",&StudioUI::ConnectRope);
    map("Joint.Remove","Remove joints","Ctrl+Alt+X",&StudioUI::Disconnect);
    commands.AddToConsole();
    for(const auto& [name,command]:commands.All())consoleCommands.push_back(name);
    // An open tool window is modal, so shortcuts wait until it is closed.
    slate.OnUnhandledKey=[this](const FKeyEvent& event){return tool==Tool::None&&edit<0&&scene.mode==Transform::None&&(console.OnKey(event)||commands.ProcessKey(event));};

    // Every function that a button can call is a command as well.
    auto* type=BppClassRegistry::Get().FindClass("StudioUI");
    if(!type)return;
    for(const auto& entry:type->Functions){
        const std::string& key=entry.Key;
        const BppFunction& function=entry.Value;
        const auto name="Studio."+key;
        std::string help;
        if(const auto* tip=function.Meta.Find("Tooltip"))help=*tip;
        for(const auto& p:function.Params)help+=(help.empty()?"":"  ")+("<"+p.Name+">");
        FConsole::Get().Command(name,help,[this,&function,name](const FConsole::FArguments& arguments){
            if(arguments.size()<function.Params.size()){FConsole::Get().Print(name+" needs "+std::to_string(function.Params.size())+" value(s): "+FConsole::Get().HelpFor(name));return;}
            std::vector<BppValue> values;
            for(size_t i=0;i<function.Params.size();++i)values.push_back(BppValue::Parse(function.Params[i].Type,arguments[i]));
            function.Call(this,values.data(),values.size());
        });
        consoleCommands.push_back(name);
    }
}
