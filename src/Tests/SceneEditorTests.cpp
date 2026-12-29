// Standalone regression test for SceneEditor.dll and the generated HUD data.
#include "SceneEditor/SceneEditor.hpp"
#include "Engine/Hud/hud.hpp"
#include "App/LegacyHudActions.hpp"
#include "App/SceneFile.hpp"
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
    for(int i=1;i<8;i++)assert(demo.Add(Primitive::Light));
    assert(!demo.Add(Primitive::Light));
    assert(demo.objects.size()==demo.components.size());
    std::vector<BPP::FHudSaveRecord> records;assert(BPP::LoadHudRecords("Engine/assets/hud/hud.hud",records));
    LegacyHudActions::Upgrade(records);
    std::unordered_set<uint32_t> ids;
    std::unordered_set<std::string> functions;
    for(const auto& r:records){
        assert(ids.insert(r.WidgetId).second);
        for(auto& event:r.Events){assert(event.IsBound());functions.insert(event.FunctionName);}
    }
    for(auto name:{"ToggleLightMenu","ToggleCameraMenu","AddCamera","AddPointLight","PhysicsDemo","EditField","ToggleFileMenu","ToggleAddMenu",
                   "ShowDetails","ShowTextures","OpenLibrary","OpenImport","StartSearch","CloseTool","ShowFirstTab","ShowSecondTab"})
        assert(functions.count(name));
    std::cout<<"SceneEditor operations and HUD IDs verified ("<<records.size()<<" widgets).\n";
    NwxDestroy();return 0;
}
