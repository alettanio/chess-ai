// Standalone regression test for SceneEditor.dll and the generated HUD data.
#include "SceneEditor/SceneEditor.hpp"
#include "Engine/Hud/hud.hpp"
#include "SceneEditor/SceneFile.hpp"
#include "SceneEditor/Drag.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include <cassert>
#include <iostream>
#include <unordered_set>
#include <cmath>
using namespace BPP::SceneEditor;
int main(){
    Nwxinit();
    NwxSetWorkers(std::min(3u,NwxWorkerLimit()));
    std::vector<unsigned> results(512);
    NwxFor(512,[&](unsigned i){results[i]=i+1;});
    for(unsigned i=0;i<512;i++)assert(results[i]==i+1);
    std::cout<<"Workers: "<<NwxWorkers()<<" / "<<NwxWorkerLimit()<<std::endl;
    Scene many;many.Initialize(UINT32_MAX);
    for(int i=0;i<64;i++){
        assert(many.Add(Primitive::Cube));
        many.objects.back().data.position={float(i*2),0,0};
        many.components.back().body.motion=BPP::Physics::Motion::Dynamic;
    }
    assert(many.Pick(600,400,1200,800)==2);
    many.Step(1.f/120);
    for(int i=2;i<66;i++)assert(many.objects[i].data.position.y<0);
    NwxSetWorkers(0);
    Scene locked;locked.Initialize(1);locked.Select(0,false);
    locked.Rotate({20,30,40});
    for(auto kind:{Transform::Move,Transform::Rotate,Transform::Scale})for(int axis=0;axis<3;++axis){
        auto before=locked.objects[0].data;
        assert(locked.Begin(kind,{340,290}));
        locked.Constrain(3+axis);
        assert(locked.Drag({390,310},1200,800));
        auto after=locked.objects[0].data;
        assert(after.position[axis]==before.position[axis]);
        assert(after.rotation[axis]==before.rotation[axis]);
        assert(after.scale[axis]==before.scale[axis]);
        assert(after.position!=before.position||after.rotation!=before.rotation||after.scale!=before.scale);
        locked.Finish(true);
    }
    Scene s;s.Initialize(1);assert(s.objects.size()==2);
    constexpr float w=1200,h=800;
    {
        Scene test;test.Initialize(1);test.Select(0,false);
        test.components[1].hidden=true;
        auto& data=test.objects[0].data;
        data.position={0,0,0};data.rotation={0,0,0};data.scale={1,1,1};
        auto mesh=*test.Mesh(0);
        for(auto& v:mesh.vertices)v.selected=false;
        const auto edge=mesh.edges.front();
        auto a=mesh.vertices[edge.a].pos,b=mesh.vertices[edge.b].pos;
        const auto check=[&](ESnapTo mode,glm::vec3 expected){
            test.snapTo=mode;
            glm::vec2 pixel;
            glm::vec3 result;
            assert(ProjectPoint(test.camera,{w,h},expected,pixel));
            assert(test.SnapTarget(pixel,{w,h},result,&mesh));
            assert(glm::distance(result,expected)<.001f);
        };
        check(ESnapTo::Corner,a);
        check(ESnapTo::Edge,glm::mix(a,b,.3f));
        check(ESnapTo::Midpoint,(a+b)*.5f);
        check(ESnapTo::FaceCenter,mesh.Center(0));
        mesh.vertices[edge.a].selected=true;
        test.snapTo=ESnapTo::Corner;
        glm::vec2 pixel;glm::vec3 result;
        assert(ProjectPoint(test.camera,{w,h},a,pixel));
        assert(!test.SnapTarget(pixel,{w,h},result,&mesh)||glm::distance(result,a)>.001f);
    }
    {
        // Snapping while an object turns and grows: its corner goes to the corner under the mouse.
        Scene test;test.Initialize(1);test.Select(0,false);
        test.objects[0].data.position={0,0,0};test.objects[1].data.position={2,0,0};
        test.camera.Align(1);
        test.snap=true;test.snapTo=ESnapTo::Corner;
        const auto pixel=[&](glm::vec3 p){glm::vec2 q;assert(ProjectPoint(test.camera,{w,h},p,q));return q;};
        const glm::vec3 from{.42f,.42f,.42f},to{1.58f,.42f,.42f};
        assert(test.Begin(Transform::Rotate,pixel(from)));
        test.Constrain(2);
        assert(test.Drag(pixel(to),w,h)&&test.snapped&&glm::distance(*test.snapped,to)<.001f);
        const float wanted=glm::degrees(std::atan2(.42f,1.58f))-45.f;
        assert(std::abs(test.objects[0].data.rotation.z-wanted)<.05f);
        test.Finish(true);
        assert(!test.snapped&&test.Begin(Transform::Scale,pixel(from)));
        test.Constrain(0);
        assert(test.Drag(pixel(to),w,h));
        assert(std::abs(test.objects[0].data.scale.x-1.58f/.42f)<.01f&&test.objects[0].data.scale.y==1);
        // Ctrl ignores the corner for a moment, and every tool has a switch of its own.
        test.snapHeld=true;
        assert(test.Drag(pixel(to)+glm::vec2(3,0),w,h)&&!test.snapped);
        test.snapHeld=false;test.snapSizes=false;
        assert(test.Drag(pixel(to)+glm::vec2(3,0),w,h)&&!test.snapped);
        test.Finish(true);
        // Steps, also for a turn around two axes.
        test.snapTo=ESnapTo::Steps;test.snapSizes=true;
        assert(test.Begin(Transform::Rotate,{300,300}));
        test.Constrain(3);
        assert(test.Drag({377,341},w,h));
        for(int k=1;k<3;++k)assert(std::abs(std::remainder(test.objects[0].data.rotation[k],15.f))<.01f);
        test.Finish(true);
    }
    {
        // The view reaches from a screw to a country. Automatic planes follow it.
        Camera c;c.autoClip=true;
        for(int i=0;i<400;++i)c.Zoom(1);
        assert(c.distance==Camera::MinDistance&&c.NearPlane()<c.distance*.1f&&c.FarPlane()>=500);
        for(int i=0;i<400;++i)c.Zoom(-1);
        assert(c.distance==Camera::MaxDistance&&c.FarPlane()>c.distance&&c.NearPlane()<c.distance*.01f);
        c.autoClip=false;c.nearPlane=.5f;c.farPlane=200000;
        assert(c.NearPlane()==.5f&&c.FarPlane()==200000);
        Camera copy;copy.CopyPreferences(c);
        assert(copy.farPlane==200000&&copy.nearPlane==.5f&&copy.distance!=c.distance);
        // Without perspective a close view does not cut off what is in front of the target.
        c={};c.ortho=true;c.distance=.05f;
        const auto p=c.Projection(1.5f)*c.View()*glm::vec4(c.target-c.Forward()*3.f,1);
        assert(p.z>0&&p.z<1&&std::abs(p.x)<.001f&&std::abs(p.y)<.001f);
    }
    Scene drag;drag.Initialize(1);drag.Select(0,false);
    drag.camera.Align(7);
    drag.camera.Orbit(0,100);
    assert(drag.camera.pitch>1.57f);
    for(float pitch:{0.f,1.57079633f,-1.57079633f,2.4f,-2.8f}){
        drag.camera.pitch=pitch;
        drag.camera.yaw=.73f;
        auto view=drag.View();
        auto pixelOf=[&](glm::vec3 pos){
            auto clip=drag.Projection(w/h)*view*glm::vec4(pos,1);
            return (glm::vec2(clip)/clip.w+1.f)*glm::vec2(w,h)*.5f;
        };
        for(float depth:{.8f,4.8f,25.f}){
            auto& pos=drag.objects[0].data.position;
            pos=glm::vec3(glm::inverse(view)*glm::vec4(.1f,.15f,-depth,1));
            auto before=pixelOf(pos);
            glm::vec2 grab=before+glm::vec2(11,7),delta(123,-74);
            assert(drag.Begin(Transform::Move,grab));
            assert(drag.Drag(grab+delta,w,h));
            assert(glm::length(pixelOf(pos)-before-delta)<.003f);
            assert(std::abs((view*glm::vec4(pos,1)).z+depth)<.00001f);
            drag.Finish(true);
        }
    }
    assert(drag.Add(Primitive::Light));
    drag.objects.back().data.position=drag.camera.target;
    for(auto& v:drag.objects.back().vertices)assert(v.pos.z==0);
    assert(drag.Pick(w/2,h/2,w,h)==drag.active);
    glm::vec4 p=s.camera.Projection(w/h)*s.camera.View()*glm::vec4(s.objects[0].data.position,1);
    glm::vec2 pixel=(glm::vec2(p)/p.w+1.f)*glm::vec2(w,h)*.5f;
    assert(s.Pick(pixel.x,pixel.y,w,h)==0);
    s.Select(0,false);s.Select(1,true);assert(s.objects[0].data.selected&&s.objects[1].data.selected);
    const auto original=s.objects[0].data.position;
    assert(s.Begin(Transform::Move,pixel));s.Constrain(0);assert(s.Drag(pixel+glm::vec2(80,0),w,h));
    assert(std::abs(s.objects[0].data.position.x-original.x)>.01f);s.Finish(true);assert(s.objects[0].data.position==original);
    s.Translate({1,0,0});s.Rotate({10,20,30});s.Scale({2,1,1});
    assert(std::abs(s.objects[0].data.position.x-original.x-1)<.01f);
    assert(s.objects[0].data.rotation.y==20&&s.objects[0].data.scale.x==2);
    for(auto primitive:{Primitive::Cube,Primitive::Sphere,Primitive::Plane})assert(s.Add(primitive));
    assert(s.objects.size()==5&&s.active==4);
    for(auto& o:s.objects){assert(!o.vertices.empty()&&!o.indices.empty());for(auto index:o.indices)assert(index<o.vertices.size());}
    Scene tools;tools.Initialize(2);
    for(auto kind:{Primitive::Cone,Primitive::Torus,Primitive::Cylinder}){
        assert(tools.Add(kind));
        for(auto idx:tools.objects.back().indices)assert(idx<tools.objects.back().vertices.size());
    }
    assert(tools.DuplicateSelected()==1&&tools.objects.size()==6);
    assert(tools.Undo()&&tools.objects.size()==5);
    assert(tools.Redo()&&tools.objects.size()==6);
    assert(tools.HideSelected()==1&&tools.UnhideAll()==1);
    assert(tools.DeleteSelected()==0);
    tools.Select(5,false);assert(tools.DeleteSelected()==1);
    tools.camera.ortho=true;
    tools.components[3].body.friction=.77f;
    std::filesystem::create_directories("build");
    Scene cubes;
    assert(cubes.Add(Primitive::Cube));
    assert(cubes.DeleteSelected()==1 && cubes.objects.empty() && cubes.active==-1);
    assert(cubes.names.empty() && cubes.components.empty() && cubes.DeleteSelected()==0);
    assert(cubes.Undo() && cubes.objects.size()==1 && cubes.active==0);
    assert(cubes.Redo() && cubes.objects.empty());
    assert(SceneFile::Save(cubes,"build/test-empty.scene",[](uint32_t){return std::string();}));
    assert(cubes.Add(Primitive::Cube));
    assert(SceneFile::Load(cubes,"build/test-empty.scene",[](auto){return UINT32_MAX;}));
    assert(cubes.objects.empty() && cubes.active==-1 && cubes.geometryDirty);
    assert(cubes.Add(Primitive::Cube) && cubes.Add(Primitive::Cube));
    cubes.Select(0,true);
    assert(cubes.DeleteSelected()==2 && cubes.objects.empty());
    assert(cubes.Undo() && cubes.objects.size()==2);
    assert(SceneFile::Save(tools,"build/test-roundtrip.scene",[](uint32_t t){return std::string(t==2?"@default":"");}));
    Scene copy;
    assert(SceneFile::Load(copy,"build/test-roundtrip.scene",[](auto){return 9u;}));
    assert(copy.names==tools.names&&copy.camera.ortho&&copy.objects[0].data.texturePair==9);
    assert(copy.components[3].body.friction==.77f&&copy.Triangles()==tools.Triangles());
    std::ofstream("build/test-roundtrip.scene")<<"BPP_SCENE_1 100000";
    assert(!SceneFile::Load(copy,"build/test-roundtrip.scene",[](auto){return 9u;}));
    assert(copy.names==tools.names);
    Scene probe;probe.Initialize(UINT32_MAX);
    assert(probe.Add(Primitive::Sphere));
    probe.components.back().body.motion=BPP::Physics::Motion::Static;
    RayHit hit;
    assert(probe.Raycast({0,0,3},{0,0,-1},4,hit)&&hit.object==2&&std::abs(hit.distance-2.5f)<.001f);
    assert(probe.Overlap({.49f,.49f,0},.01f).empty());
    assert(probe.Add(Primitive::Cube));
    probe.components.back().body.motion=BPP::Physics::Motion::Kinematic;
    probe.components.back().body.trigger=true;
    probe.Step(.01f);assert(probe.beginContacts.size()==1&&probe.contacts[0].trigger);
    probe.Step(.01f);assert(probe.beginContacts.empty());
    probe.BeginPlay();assert(probe.SetVelocity(3,{4,0,0}));
    probe.Step(.01f);assert(probe.objects[3].data.position.x>0);
    assert(probe.StopPlay()&&probe.objects[3].data.position.x==0);
    Scene demo; demo.Initialize(UINT32_MAX);
    assert(demo.Demo() && !demo.Demo());
    int ball=demo.Find("JumpBall");
    assert(ball>=0 && demo.Find("Missing")==-1);
    demo.preview=demo.Find("Camera");
    assert(demo.preview>=0);
    for(int col=0;col<4;++col)
        assert(glm::length(demo.View()[col]-demo.camera.View()[col])<.0001f);
    demo.components[demo.preview].fov=90;
    assert(demo.Projection(1)[0][0]<demo.camera.Projection(1)[0][0]);
    demo.preview=-1;
    for(int i=0;i<1200;++i)demo.Step(1.f/120);
    assert(demo.components[ball].body.grounded);
    assert(std::abs(demo.objects[ball].data.position.y+.495f)<.001f);
    assert(demo.Impulse(ball,{0,6,0}) && !demo.Impulse(demo.Find("Plane"),{0,6,0}));
    demo.Step(1.f/120);
    assert(!demo.components[ball].body.grounded && demo.objects[ball].data.position.y>-.46f);
    for(int i=1;i<256;i++)assert(demo.Add(Primitive::Light));
    assert(!demo.Add(Primitive::Light));
    assert(demo.objects.size()==demo.components.size());
    std::vector<BPP::FHudSaveRecord> records;assert(BPP::LoadHudRecords("Engine/assets/hud/hud.hud",records));
    std::unordered_set<uint32_t> ids;
    std::unordered_set<std::string> functions;
    for(const auto& r:records){
        assert(ids.insert(r.WidgetId).second);
        for(auto& event:r.Events){assert(event.IsBound());functions.insert(event.FunctionName);}
        // Instances of a template carry the function, or the menu that they open, as text.
        for(const auto& [key,value]:r.Props)if(key.rfind("@var/",0)==0&&key.find("/Text")!=key.npos){
            const auto text=value.AsString();const auto dot=text.find('.');
            functions.insert(dot==text.npos?text:text.substr(dot+1,text.find('(')-dot-1));
        }
    }
    for(auto name:{"LightMenu","CameraMenu","DeleteOnlyFaces","ChooseEditor","AddCamera","AddPointLight","PhysicsDemo","ToggleFileMenu","ToggleAddMenu","OpenLibrary","OpenImport",
                   "OpenSettings","OpenKeyBindings","SetPosition","SelectionChanged","ChoiceChanged","KeyChosen","Close","Exit"})
        assert(functions.count(name));
    std::cout<<"SceneEditor operations and HUD IDs verified ("<<records.size()<<" widgets).\n";
    NwxDestroy();return 0;
}
