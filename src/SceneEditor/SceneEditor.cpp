#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "SceneEditor/SceneEditor.hpp"
#include "SceneEditor/Landscape.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <atomic>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <cstring>
#include <limits>

namespace BPP::SceneEditor {
namespace {
constexpr float pi = 3.14159265359f;
glm::mat4 model(const ObjectData& d) {
    return glm::translate(glm::mat4(1),d.position) * glm::mat4_cast(glm::quat(glm::radians(d.rotation))) * glm::scale(glm::mat4(1),d.scale);
}
glm::vec3 right(const Camera& c) { return {std::cos(c.yaw),0,-std::sin(c.yaw)}; }
glm::vec3 up(const Camera& c) { return glm::normalize(glm::cross(right(c),glm::normalize(c.target-c.Position()))); }

// Moller-Trumbore, two-sided: the nearest actual mesh triangle wins.
bool hit(glm::vec3 o,glm::vec3 d,glm::vec3 a,glm::vec3 b,glm::vec3 c,float& t) {
    glm::vec3 e1=b-a,e2=c-a,p=glm::cross(d,e2); float det=glm::dot(e1,p);
    if(std::abs(det)<1e-7f) return false;
    float inv=1.f/det; glm::vec3 s=o-a; float u=glm::dot(s,p)*inv;
    if(u<0||u>1) return false;
    glm::vec3 q=glm::cross(s,e1); float v=glm::dot(d,q)*inv;
    if(v<0||u+v>1) return false;
    t=glm::dot(e2,q)*inv; return t>0;
}
uint32_t normal(glm::vec3 n) {
    auto pack=[](float v){return uint32_t(std::clamp((v*.5f+.5f)*1023.f,0.f,1023.f));};
    return pack(n.x)|(pack(n.y)<<10)|(pack(n.z)<<20)|(3u<<30);
}
void sphere(Object& o) {
    constexpr int rings=16, seg=24; constexpr float radius=.5f;
    for(int y=0;y<=rings;++y) for(int x=0;x<=seg;++x) {
        float u=float(x)/seg,v=float(y)/rings, theta=v*pi, phi=u*2*pi;
        glm::vec3 n{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
        o.vertices.push_back({radius*n,normal(n),PackHalf2x16Bits({u,v})});
    }
    for(int y=0;y<rings;++y) for(int x=0;x<seg;++x) {
        uint32_t a=uint32_t(y*(seg+1)+x),b=uint32_t(a+seg+1);
        for(uint32_t i : {a,uint32_t(a+1),b,uint32_t(a+1),uint32_t(b+1),b}) o.indices.push_back(i);
    }
    o.data.radius=radius;
}
// The packed normal's two alpha bits encode 01 for camera-facing light icons.
void lightIcon(Object& o) {
    auto vertex=[&](glm::vec2 p){
        o.vertices.push_back({{p,0.f},1u<<30,PackHalf2x16Bits({0,0})});
    };
    auto triangle=[&](uint32_t a,uint32_t b,uint32_t c){
        o.indices.insert(o.indices.end(),{a,b,c,c,b,a});
    };
    vertex({0,0});
    for(int i=0;i<24;i++){
        float angle=i*pi/12;
        vertex(.26f*glm::vec2(std::cos(angle),std::sin(angle)));
        triangle(0,i+1,(i+1)%24+1);
    }
    for(int i=0;i<8;i++){
        float angle=i*pi/4;
        glm::vec2 v{std::cos(angle),std::sin(angle)}, t=.038f*glm::vec2(-v.y,v.x);
        uint32_t j=uint32_t(o.vertices.size());
        vertex(.33f*v-t); vertex(.5f*v-t); vertex(.5f*v+t); vertex(.33f*v+t);
        triangle(j,j+1,j+2); triangle(j,j+2,j+3);
    }
    o.data.radius=.51f;
}
void lathe(Object& o,Primitive kind){
    const bool torus=kind==Primitive::Torus,cone=kind==Primitive::Cone;
    const int steps=torus?16:1,segments=32;
    auto vertex=[&](glm::vec3 p,glm::vec3 n,float u,float v){
        o.vertices.push_back({p,normal(n),PackHalf2x16Bits({u,v})});
    };
    for(int j=0;j<=steps;++j)for(int i=0;i<=segments;++i){
        float u=float(i)/segments,v=float(j)/steps,a=2*pi*u,b=2*pi*v;
        glm::vec3 radial{std::cos(a),0,std::sin(a)},y{0,1,0};
        auto n=torus?radial*std::cos(b)+y*std::sin(b):glm::normalize(radial+y*(cone?.5f:0.f));
        vertex(torus?.36f*radial+.14f*n:radial*(cone?.5f*(1-v):.5f)+y*(v-.5f),n,u,v);
        if(i&&j){
            int d=int(o.vertices.size())-1,c=d-1,b0=d-segments-1,a0=b0-1;
            for(int k:{a0,c,b0,b0,c,d})o.indices.push_back(uint32_t(k));
        }
    }
    if(!torus)for(int side:{-1,1}){
        if(cone&&side==1)continue;
        glm::vec3 n{0,float(side),0};
        int center=int(o.vertices.size());
        vertex(.5f*n,n,.5f,.5f);
        for(int i=0;i<=segments;i++){
            float a=2*pi*i/segments,x=.5f*std::cos(a),z=.5f*std::sin(a);
            vertex({x,side*.5f,z},n,x+.5f,z+.5f);
            if(i)for(int k:{center,center+i+(side>0),center+i+(side<0)})o.indices.push_back(uint32_t(k));
        }
    }
    o.data.radius=torus?.5f:.71f;
}
void capsule(Object& o) {
    // A sphere whose halves are moved apart. The equator exists twice, so the side stays straight.
    constexpr int rings=8, seg=24;
    constexpr float radius=.25f, straight=.25f;
    for(int y=0;y<=rings*2+1;++y)for(int x=0;x<=seg;++x){
        const bool lower=y>rings;
        const float u=float(x)/seg,theta=float(lower?y-1:y)/(rings*2)*pi,phi=u*2*pi;
        glm::vec3 n{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
        auto p=radius*n;
        p.y+=lower?-straight:straight;
        o.vertices.push_back({p,normal(n),PackHalf2x16Bits({u,.5f-p.y})});
    }
    for(int y=0;y<=rings*2;++y)for(int x=0;x<seg;++x){
        uint32_t a=uint32_t(y*(seg+1)+x),b=uint32_t(a+seg+1);
        for(uint32_t i:{a,uint32_t(a+1),b,uint32_t(a+1),uint32_t(b+1),b})o.indices.push_back(i);
    }
    o.data.radius=.5f;
}
void plane(Object& o) {
    const uint32_t n=normal({0,1,0});
    o.vertices={{ {-.6f,0,-.6f},n,PackHalf2x16Bits({0,0})},{{-.6f,0,.6f},n,PackHalf2x16Bits({0,1})},{{.6f,0,.6f},n,PackHalf2x16Bits({1,1})},{{.6f,0,-.6f},n,PackHalf2x16Bits({1,0})}};
    o.indices={0,1,2,0,2,3,2,1,0,3,2,0}; o.data.radius=.85f;
}
}
glm::vec3 Camera::Position() const { return target+distance*glm::vec3(std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)); }
glm::vec3 Camera::Forward() const{return -glm::vec3(std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch));}
void Camera::Turn(float y,float p){yaw=std::remainder(yaw+y,2*pi);pitch=std::remainder(pitch+p,2*pi);}
// Without perspective the distance only changes the size of the picture. The eye stays far enough away to see everything in front of the target.
glm::mat4 Camera::View() const { return glm::lookAt(ortho&&distance<50?target-Forward()*50.f:Position(),target,up(*this)); }
glm::mat4 Camera::Projection(float aspect) const { const float angle=glm::radians(std::clamp(fov,10.f,150.f)); float v=distance*std::tan(angle*.5f); auto p=ortho?glm::ortho(-aspect*v,aspect*v,-v,v,NearPlane(),FarPlane()):glm::perspective(angle,std::max(.1f,aspect),NearPlane(),FarPlane());p[1][1]*=-1;return p; }
void Camera::Orbit(float dx,float dy) { if(invertX)dx=-dx; if(invertY)dy=-dy; yaw=std::remainder(yaw-dx*.006f*sensitivity,2*pi); pitch=std::remainder(pitch+dy*.006f*sensitivity,2*pi); }
void Camera::Pan(float dx,float dy,float height) { float s=distance*2.f*std::tan(glm::radians(std::clamp(fov,10.f,150.f))*.5f)/std::max(1.f,height)*sensitivity; target+=(-dx*right(*this)+dy*up(*this))*s; }
void Camera::Zoom(float steps) { distance=std::clamp(distance*std::exp(-steps*.16f*sensitivity*zoomSpeed),MinDistance,MaxDistance); }
// The depth of the picture is exact when near is not much smaller than what is looked at.
float Camera::NearPlane() const { return autoClip?std::clamp(distance*.006f,.00003f,100.f):std::clamp(nearPlane,.00001f,1e5f); }
float Camera::FarPlane() const { const float n=NearPlane(); return std::max(autoClip?std::max(farPlane,distance*20):farPlane,n*2); }
void Camera::CopyPreferences(const Camera& o) { sensitivity=o.sensitivity;fov=o.fov;nearPlane=o.nearPlane;farPlane=o.farPlane;autoClip=o.autoClip;zoomSpeed=o.zoomSpeed;invertX=o.invertX;invertY=o.invertY; }
void Camera::Align(int a) { if(a==1){yaw=0;pitch=0;} if(a==3){yaw=pi*.5f;pitch=0;} if(a==7){yaw=0;pitch=pi*.5f;} }
void Scene::Initialize(uint32_t texture) {
    undo.clear();redo.clear();hasPlayState=false;contacts.clear();beginContacts.clear();touching.clear();time=0;objects.clear();names.clear();components.clear();preview=-1;playing=false;active=-1;mode=Transform::None;world.Clear();synced.clear();
    for(int i=0;i<2;++i){Object o;o.AddCube({i==0?-.75f:.75f,0,0},.42f);o.data.texturePair=texture;objects.push_back(std::move(o));names.push_back(i==0?"Cube":"Cube.001");components.emplace_back();components.back().half=glm::vec3(.42f);}
    geometryDirty=true;dataDirty=false;
}
bool Scene::Add(Primitive p,uint32_t texture) {
    const int i=Create(p,{},texture);
    if(i>=0)Select(i,false);
    return i>=0;
}
int Scene::Create(Primitive p,const std::string& wanted,uint32_t texture) {
    if(objects.size()>=MaxObjects||mode!=Transform::None) return -1;
    Component c;
    c.kind=p;
    Object o; std::string name;
    if(p==Primitive::Cube){o.AddCube(camera.target,.5f);name="Cube";}
    else if(p==Primitive::Sphere){sphere(o);name="Sphere";o.data.position=camera.target;}
    else if(p==Primitive::Capsule){capsule(o);name="Capsule";o.data.position=camera.target;c.half={.25f,.25f,.25f};}
    else if(p==Primitive::Cylinder||p==Primitive::Cone||p==Primitive::Torus){
        lathe(o,p);o.data.position=camera.target;
        name=p==Primitive::Cylinder?"Cylinder":p==Primitive::Cone?"Cone":"Torus";
        if(p==Primitive::Torus)c.half.y=.14f;
    }
    else if(p==Primitive::Plane){
        plane(o);name="Plane";o.data.position=camera.target;
        c.half={.6f,.005f,.6f};
    } else if(p==Primitive::Light){
        if(std::count_if(components.begin(),components.end(),[](auto& item){return item.kind==Primitive::Light;})>=MaxSceneLights)return -1;
        lightIcon(o); name="Light";o.data.position=camera.target+glm::vec3(0,2,0);
        o.data.scale=glm::vec3(.38f);
    } else if(p==Primitive::Model){
        // A cube until SetMeshAsset, also when the asset is missing.
        o.AddCube(camera.target,.5f);name="Model";
    } else {
        name="Camera";o.AddCube(camera.Position(),.14f);
        o.data.rotation=glm::degrees(glm::vec3(-camera.pitch,camera.yaw,0));
        // A tapered lens points along local -Z.
        o.AddCube(camera.Position(),.09f);
        for(size_t i=24;i<o.vertices.size();++i){
            auto& v=o.vertices[i].pos;
            if(v.z<0){v.x*=1.6f;v.y*=1.6f;}
            v.z-=.21f;
        }
        o.data.radius=.4f;
    }
    components.push_back(c);
    names.push_back(Unique(wanted.empty()?name:wanted));
    o.data.texturePair=texture;objects.push_back(std::move(o));
    EnsureIds();
    geometryDirty=true;return int(objects.size())-1;
}
glm::mat4 Scene::View() const {
    if(preview<0)return camera.View();
    const auto& d=objects[preview].data;
    return glm::mat4_cast(glm::conjugate(glm::quat(glm::radians(d.rotation)))) *
           glm::translate(glm::mat4(1),-d.position);
}
glm::mat4 Scene::Projection(float aspect) const {
    if(preview<0)return camera.Projection(aspect);
    auto p=glm::perspective(glm::radians(std::clamp(components[preview].fov,10.f,150.f)),aspect,std::clamp(camera.nearPlane,.00001f,1e5f),std::max(camera.farPlane,camera.nearPlane*2));
    p[1][1]*=-1;
    return p;
}
int Scene::Find(const std::string& name) const {
    auto it=std::find(names.begin(),names.end(),name);
    return it==names.end()?-1:int(it-names.begin());
}
bool Scene::Impulse(int index,glm::vec3 impulse){
    if(index<0||index>=int(components.size()))return false;
    auto& b=components[index].body;
    if(b.motion!=Physics::Motion::Dynamic)return false;
    b.velocity+=impulse/std::max(.001f,b.mass);
    b.grounded=false;Wake(index);
    return true;
}
Physics::Collider Scene::Collider(unsigned i) const {
    // Queries only read through the physics API. Step receives a mutable scene.
    auto& d=const_cast<ObjectData&>(objects[i].data);
    auto& c=const_cast<Component&>(components[i]);
    auto scale=glm::abs(d.scale);
    const auto extent=c.ShapeHalf();
    const bool own=!c.mesh&&!c.modified;
    Physics::Collider result{&c.body,&d.position,&d.rotation,extent*scale};
    result.id=c.uid;
    if(c.landscape){
        // Ground is never turned or scaled, and its heights belong to the origin of the object.
        static glm::vec3 straight{0};
        result.rotation=&straight;
        result.data=GroundShape(*c.landscape);
        if(result.data)result.shape=Physics::Shape::Height;
        return result;
    }
    if(c.ShapeCenter()!=glm::vec3(0)&&i<centers.size()){centers[i]=Center(int(i));result.position=&centers[i];}
    auto shape=c.shape;
    if(shape==EBodyShape::Automatic){
        if(c.modified?c.modified->round:c.mesh?c.round:c.kind==Primitive::Sphere)shape=EBodyShape::Sphere;
        else if(own&&c.kind==Primitive::Capsule)shape=EBodyShape::Capsule;
    }
    if(shape==EBodyShape::Sphere){result.shape=Physics::Shape::Sphere;result.radius=std::max({extent.x,extent.y,extent.z})*std::max({scale.x,scale.y,scale.z});}
    if(shape==EBodyShape::Capsule){
        // The primitive stores half of its straight part, which is scaled without the round ends.
        result.shape=Physics::Shape::Capsule;
        result.radius=std::max(extent.x*scale.x,extent.z*scale.z);
        result.half.y=own&&c.kind==Primitive::Capsule&&c.shapeScale==glm::vec3(1)?c.half.y*scale.y:std::max(.001f,extent.y*scale.y-result.radius);
    }
    if(shape>EBodyShape::Capsule){
        // Triangles cannot fall. A body that moves gets the hull of its mesh instead.
        if((shape==EBodyShape::Mesh||shape==EBodyShape::Terrain)&&c.body.motion==Physics::Motion::Dynamic)shape=EBodyShape::Convex;
        result.data=SolidOf(i,shape);
        // Without a form, for example of a flat mesh, the box remains.
        if(result.data)result.shape=shape==EBodyShape::Cylinder?Physics::Shape::Cylinder:shape==EBodyShape::Cone?Physics::Shape::Cone:shape==EBodyShape::Convex?Physics::Shape::Convex:shape==EBodyShape::Mesh?Physics::Shape::Mesh:shape==EBodyShape::Terrain?Physics::Shape::Height:Physics::Shape::Compound;
        if(result.shape==Physics::Shape::Cylinder||result.shape==Physics::Shape::Cone)result.radius=std::max(result.half.x,result.half.z);
    }
    return result;
}
bool Scene::SetVelocity(int i,glm::vec3 velocity){
    if(i<0||i>=int(components.size()))return false;
    auto& b=components[i].body;
    if(b.motion!=Physics::Motion::Dynamic&&b.motion!=Physics::Motion::Kinematic)return false;
    b.velocity=velocity;Wake(i);
    return true;
}
void Scene::Step(float dt){
    if(!(dt>0))return;
    time+=dt;
    EnsureIds();
    static thread_local std::vector<unsigned> ids;
    static thread_local std::vector<Physics::Collider> boxes;
    ids.resize(components.size());boxes.resize(components.size());
    unsigned count=0;
    for(unsigned i=0;i<components.size();++i)
        if(components[i].body.motion!=Physics::Motion::Disabled)ids[count++]=i;
    centers.resize(components.size());
    // Worker threads must not see their own thread_local copies.
    auto* target=boxes.data();const auto* source=ids.data();
    auto prepare=[&](unsigned n){target[n]=Collider(source[n]);};
    if(count>=64)NwxFor(count,prepare);
    else for(unsigned n=0;n<count;++n)prepare(n);
    // Bones of ragdolls come behind the objects.
    const unsigned own=count;
    if(bodyData){boxes.resize(count);ids.resize(count);AddExtras(boxes,ids);count=unsigned(boxes.size());}
    static thread_local std::vector<Physics::Contact> hits(4096);
    size_t written=0;
    static thread_local std::vector<glm::vec3> before;
    before=centers;
    world.Step(boxes.data(),count,gravity,dt,hits.data(),hits.size(),&written,&physics);
    for(unsigned n=0;n<own;++n){
        // The body turned around its middle, so the origin of the object follows.
        const auto i=ids[n];auto& d=objects[i].data;
        if(boxes[n].position==&d.position||components[i].body.sleeping)continue;
        const auto offset=glm::quat(glm::radians(d.rotation))*(components[i].ShapeCenter()*d.scale);
        if(centers[i]!=before[i]||components[i].body.angularVelocity!=glm::vec3(0))d.position=centers[i]-offset;
    }
    synced.clear();
    contacts.clear();beginContacts.clear();
    std::vector<uint64_t> next;
    for(size_t n=0;n<written;n++){
        auto& h=hits[n];
        int a=int(ids[h.a]),b=int(ids[h.b]);
        // Object indices change when something is removed, ids do not.
        auto ua=components[a].uid,ub=components[b].uid;
        auto key=uint64_t(std::min(ua,ub))<<32|std::max(ua,ub);
        contacts.push_back({a,b,h.point,h.normal,h.impulse,h.trigger});
        if(!std::binary_search(touching.begin(),touching.end(),key))beginContacts.push_back(contacts.back());
        next.push_back(key);
    }
    std::sort(next.begin(),next.end());touching.swap(next);
    if(count)dataDirty=true;
    StepSoft(dt);
    StepBreaking(dt);
}
void Scene::EnsureIds(){
    static std::atomic<uint32_t> next{1};
    static thread_local std::vector<uint32_t> seen;
    seen.clear();
    for(auto& c:components)if(!c.uid)c.uid=next++;
    for(auto& c:components)seen.push_back(c.uid);
    std::sort(seen.begin(),seen.end());
    if(std::adjacent_find(seen.begin(),seen.end())==seen.end())return;
    // Copied components keep the first id and the copies receive new ones.
    std::unordered_set<uint32_t> used;
    for(auto& c:components)if(!used.insert(c.uid).second){c.uid=next++;used.insert(c.uid);}
}
int Scene::IndexOf(uint32_t uid) const {
    for(size_t i=0;i<components.size();++i)if(components[i].uid==uid)return int(i);
    return -1;
}
void Scene::SyncQueries() const {
    auto& self=const_cast<Scene&>(*this);
    self.EnsureIds();
    const size_t n=components.size();
    bool same=synced.size()==n&&colliders.size()==n&&(!n||colliders[0].body==&components[0].body);
    synced.resize(n);
    if(centers.size()!=n){centers.resize(n);same=false;}
    for(size_t i=0;i<n;++i){
        const auto& d=objects[i].data;const auto& c=components[i];
        const Pose pose{d.position,d.rotation,d.scale,c.ShapeHalf(),c.ShapeCenter(),c.uid,c.body.motion,c.kind,uint32_t(c.shape)<<4|uint32_t(c.modified!=nullptr)<<3|uint32_t(c.modified&&c.modified->round)<<2|uint32_t(c.mesh!=nullptr)<<1|uint32_t(c.round)};
        if(std::memcmp(&pose,&synced[i],sizeof pose)){synced[i]=pose;same=false;}
    }
    if(same&&!bodyData)return;
    colliders.resize(n);
    for(size_t i=0;i<n;++i)colliders[i]=Collider(unsigned(i));
    extraIds.clear();
    AddExtras(colliders,extraIds);
    self.world.Sync(colliders.data(),colliders.size());
}
bool Scene::Raycast(glm::vec3 o,glm::vec3 d,float distance,RayHit& out,int ignore,uint16_t mask) const {
    out={};Physics::RayHit h;
    SyncQueries();
    if(!world.Raycast(colliders.data(),o,d,distance,h,true,ignore,ignore>=0&&ignore<int(components.size())?components[size_t(ignore)].body.owner:0,mask))return false;
    // A bone of a ragdoll counts as its character.
    if(size_t(h.index)>=components.size())h.index=int(extraIds[size_t(h.index)-components.size()]);
    out={h.index,h.point,h.normal,h.distance};
    return true;
}
std::vector<RayHit> Scene::RaycastAll(glm::vec3 o,glm::vec3 d,float distance,int ignore,uint16_t mask) const {
    SyncQueries();
    std::vector<Physics::RayHit> hits(64);
    hits.resize(world.RaycastAll(colliders.data(),o,d,distance,hits.data(),hits.size(),true,ignore,ignore>=0&&ignore<int(components.size())?components[size_t(ignore)].body.owner:0,mask));
    std::vector<RayHit> out;
    for(const auto& h:hits)out.push_back({size_t(h.index)<components.size()?h.index:int(extraIds[size_t(h.index)-components.size()]),h.point,h.normal,h.distance});
    return out;
}
Physics::Collider Scene::Probe(const FQueryShape& s,Physics::Body& body,glm::vec3& position,glm::vec3& rotation) const {
    position=s.position;rotation=s.rotation;
    Physics::Collider c;
    c.body=&body;c.position=&position;c.rotation=&rotation;c.half=s.half;c.radius=s.radius;
    c.shape=s.shape==EBodyShape::Sphere?Physics::Shape::Sphere:s.shape==EBodyShape::Capsule?Physics::Shape::Capsule:Physics::Shape::Box;
    if(c.shape==Physics::Shape::Capsule)c.half.y=std::max(.001f,s.half.y-s.radius);
    return c;
}
bool Scene::Sweep(const FQueryShape& s,glm::vec3 d,float distance,RayHit& out,int ignore,uint16_t mask) const {
    out={};
    SyncQueries();
    Physics::Body body;glm::vec3 position,rotation;
    const auto c=Probe(s,body,position,rotation);
    Physics::RayHit h;
    if(!world.Sweep(colliders.data(),c,d,distance,h,true,ignore,ignore>=0&&ignore<int(components.size())?components[size_t(ignore)].body.owner:0,mask))return false;
    if(size_t(h.index)>=components.size())h.index=int(extraIds[size_t(h.index)-components.size()]);
    out={h.index,h.point,h.normal,h.distance};
    return true;
}
std::vector<RayHit> Scene::OverlapShape(const FQueryShape& s,int ignore,uint16_t mask,bool solidOnly) const {
    SyncQueries();
    Physics::Body body;glm::vec3 position,rotation;
    const auto c=Probe(s,body,position,rotation);
    std::vector<uint32_t> list(256);
    std::vector<Physics::Contact> found(256);
    const auto n=world.Overlap(colliders.data(),c,list.data(),list.size(),found.data(),solidOnly,ignore,ignore>=0&&ignore<int(components.size())?components[size_t(ignore)].body.owner:0,mask);
    std::vector<RayHit> out;
    for(size_t i=0;i<n;++i)out.push_back({list[i]<components.size()?int(list[i]):int(extraIds[list[i]-components.size()]),found[i].point,found[i].normal,found[i].depth});
    return out;
}
std::vector<int> Scene::Overlap(glm::vec3 p,float r) const {
    SyncQueries();
    std::vector<uint32_t> found(components.size());
    found.resize(world.OverlapSphere(colliders.data(),p,r,found.data(),found.size()));
    for(auto& i:found)if(i>=components.size())i=extraIds[i-components.size()];
    std::sort(found.begin(),found.end());found.erase(std::unique(found.begin(),found.end()),found.end());
    return {found.begin(),found.end()};
}
uint32_t Scene::Connect(Physics::JointType type,int a,int b,glm::vec3 anchor,glm::vec3 axis){
    const int n=int(components.size());
    if(a<0||a>=n||b>=n||a==b||glm::length(axis)<1e-5f)return 0;
    EnsureIds();
    axis=glm::normalize(axis);
    auto frame=[&](int i,glm::vec3& point,glm::vec3& direction){
        if(i<0){point=anchor;direction=axis;return glm::quat(1,0,0,0);}
        const auto& d=objects[i].data;
        const auto q=glm::quat(glm::radians(d.rotation)),inverse=glm::conjugate(q);
        point=inverse*(anchor-Center(i));direction=inverse*axis;
        return q;
    };
    Physics::Joint joint;
    joint.type=type;joint.a=components[a].uid;joint.b=b<0?UINT32_MAX:components[b].uid;
    const auto qa=frame(a,joint.anchorA,joint.axisA),qb=frame(b,joint.anchorB,joint.axisB);
    if(type==Physics::JointType::Distance){
        // A rod or rope runs between the centers.
        joint.anchorA=glm::vec3(0);
        if(b>=0)joint.anchorB=glm::vec3(0);
        const auto target=b<0?anchor:Center(b);
        joint.minDistance=joint.maxDistance=glm::length(Center(a)-target);
    }
    const auto r=glm::conjugate(qb)*qa;
    joint.reference={r.x,r.y,r.z,r.w};
    for(int i:{a,b})if(i>=0)components[i].body.sleeping=false;
    return world.AddJoint(joint);
}
bool Scene::Demo(){
    if(objects.size()+4>MaxObjects||mode!=Transform::None||Find("JumpBall")>=0)return false;
    if(!Add(Primitive::Light))return false;
    preview=-1;
    camera=Camera{};
    camera.distance=7;
    objects.back().data.position={1,2.6f,1};
    components.back().color={.36f,.8f,1};
    Add(Primitive::Camera);
    Add(Primitive::Plane);
    objects.back().data.position.y=-1;
    objects.back().data.scale={6,1,6};
    components.back().body.motion=Physics::Motion::Static;
    components.back().body.bounce=.8f;
    Add(Primitive::Sphere);
    names.back()="JumpBall";
    objects.back().data.position={0,1.8f,1};
    components.back().body.motion=Physics::Motion::Dynamic;
    components.back().body.bounce=.7f;
    BeginPlay();
    return true;
}
void Scene::Select(int i,bool extend) {
    if(mode!=Transform::None) return;
    if(!extend){for(auto& o:objects)o.data.selected=0;active=-1;}
    if(i>=0&&i<int(objects.size())&&!components[i].hidden){auto& selected=objects[i].data.selected;selected=extend?!selected:1;active=selected?i:-1;}
    if(active<0)for(int j=int(objects.size())-1;j>=0;--j)if(objects[j].data.selected){active=j;break;}
    dataDirty=true;
}
void Scene::Ray(float x,float y,float w,float h,glm::vec3& o,glm::vec3& d) const {
    const auto inv=glm::inverse(Projection(std::max(1.f,w)/std::max(1.f,h))*View()); const glm::vec2 ndc=glm::vec2(x/std::max(1.f,w),y/std::max(1.f,h))*2.f-1.f;
    const glm::vec4 f=inv*glm::vec4(ndc,1,1);
    o=preview<0?camera.Position():objects[size_t(preview)].data.position;d=glm::normalize(glm::vec3(f)/f.w-o);
    if(preview<0&&camera.ortho){const auto nearPoint=inv*glm::vec4(ndc,0,1);o=glm::vec3(nearPoint)/nearPoint.w;d=camera.Forward();}
}
int Scene::Pick(float x,float y,float w,float h) const {
    if(w<=0||h<=0||x<0||y<0||x>w||y>h)return -1;
    glm::vec3 o,d;
    Ray(x,y,w,h,o,d);
    float closest=std::numeric_limits<float>::max(); int index=-1;
    std::vector<float> distances(objects.size());
    auto trace=[&](unsigned i){
        distances[i]=std::numeric_limits<float>::max();
        if(int(i)==preview||components[i].hidden||components[i].locked)return;
        const auto& ob=objects[i];auto transform=model(ob.data);
        if(components[i].landscape){float t;glm::vec3 n;if(components[i].landscape->Ray(o-ob.data.position,d,100000,t,n))distances[i]=t;return;}
        if(components[i].kind==Primitive::Light){
            if(preview>=0)return;
            transform=glm::translate(glm::mat4(1),ob.data.position) *
                      glm::mat4(glm::transpose(glm::mat3(View()))) *
                      glm::scale(glm::mat4(1),ob.data.scale);
        }
        auto im=glm::inverse(transform);glm::vec3 lo=glm::vec3(im*glm::vec4(o,1)),ld=glm::vec3(im*glm::vec4(d,0));
        for(size_t j=0;j+2<ob.indices.size();j+=3){float t; if(hit(lo,ld,ob.vertices[ob.indices[j]].pos,ob.vertices[ob.indices[j+1]].pos,ob.vertices[ob.indices[j+2]].pos,t)&&t<distances[i])distances[i]=t;}
    };
    if(objects.size()>12)NwxFor(unsigned(objects.size()),trace);
    else for(unsigned i=0;i<objects.size();++i)trace(i);
    for(int i=0;i<int(objects.size());++i)if(distances[i]<closest){closest=distances[i];index=i;}
    return index;
}
void Scene::Focus(){if(active>=0){camera.target=Center(active);camera.distance=std::max(.02f,objects[active].data.radius*std::max({objects[active].data.scale.x,objects[active].data.scale.y,objects[active].data.scale.z})*3.f);}}
void Scene::Translate(glm::vec3 d){for(auto& o:objects)if(o.data.selected)o.data.position+=d;dataDirty=true;}
void Scene::Rotate(glm::vec3 d){for(auto& o:objects)if(o.data.selected)o.data.rotation+=d;dataDirty=true;}
void Scene::Scale(glm::vec3 d){for(auto& o:objects)if(o.data.selected)o.data.scale=glm::clamp(o.data.scale*d,glm::vec3(.01f),glm::vec3(100.f));dataDirty=true;}
void Scene::SetComponent(Transform kind,int a,float value){if(active<0||a<0||a>2||!std::isfinite(value))return;auto& d=objects[active].data; if(kind==Transform::Move)d.position[a]=std::clamp(value,-1000.f,1000.f); if(kind==Transform::Rotate)d.rotation[a]=std::clamp(value,-36000.f,36000.f); if(kind==Transform::Scale)d.scale[a]=std::clamp(value,.01f,100.f);dataDirty=true;}
bool Scene::Begin(Transform kind,glm::vec2 mouse){if(active<0||SelectionLocked())return false;if(mode!=Transform::None)Finish(false); mode=kind;axis=-1;typed={};start=mouse;original.clear();pivot={0,0,0};float n=0;for(auto& o:objects){original.push_back(o.data);if(o.data.selected){pivot+=o.data.position;n++;}}if(n>0)pivot/=n;
    gizmoPoint=TransformPoint();gizmoAxes=TransformAxes();grabbedCorner=exactDrag=false;grabPoint=original[active].position;
    if(pivotMode!=EPivot::Middle)pivot=gizmoPoint;
    return true;}
void Scene::Constrain(int a){if(mode!=Transform::None&&a>=0&&a<6)axis=axis==a?-1:a;}
bool Scene::Drag(glm::vec2 mouse,float w,float h){if(mode==Transform::None||original.size()!=objects.size()||w<=0||h<=0)return false;
    for(size_t i=0;i<objects.size();++i) if(original[i].selected)objects[i].data=original[i];
    glm::vec2 delta=mouse-start;
    bool planeLock=axis>=3;
    int index=axis%3;
    DragInput input{camera,start,mouse,{w,h},axis,mode==Transform::Move?grabPoint:pivot};
    input.typed=&typed;
    input.axes=gizmoAxes;
    input.exact=exactDrag;
    snapped.reset();
    const bool snaps=Snaps(mode),things=snaps&&SnapsToThings()&&!typed.Has();
    if(mode==Transform::Move){
        glm::vec3 offset;
        // Without something to snap to, the selection follows the mouse freely.
        const bool found=snaps&&snapTo!=ESnapTo::Steps&&!arrayCount&&!typed.Has()&&SnapOffset(mouse,{w,h},offset);
        if(!found&&!DragMove(input,snaps&&(snapTo==ESnapTo::Steps||typed.Has())?snapMove:0.f,offset))return false;
        if(arrayCount)for(size_t i=0;i<objects.size();++i)objects[i].data.position=original[i].position+offset*arraySteps[i];
        else Translate(offset);
        dataDirty=true;
    }
    if(mode==Transform::Rotate){
        glm::vec3 from,to;
        glm::quat q(1,0,0,0);
        // A turn without a target nearby follows the mouse freely, like a movement.
        if(!(things&&!planeLock&&SnapPair(mouse,{w,h},from,to)&&BPP::SceneEditor::SnapRotate(input,from,to,q)))q=DragRotate(input,snaps&&!SnapsToThings()?snapRotate:0.f);
        glm::vec3 turn{};
        if(typed.Has())planeLock=false;
        if(planeLock){
            turn=(up(camera)*delta.x+right(camera)*delta.y)*.01f;
            turn[index]=0;
            if(snaps&&!SnapsToThings())turn=glm::radians(glm::round(glm::degrees(turn)/snapRotate)*snapRotate);
            q=glm::quat(turn);
        }
        for(auto& o:objects)if(o.data.selected){
            if(planeLock)o.data.rotation+=glm::degrees(turn);
            else o.data.rotation=glm::degrees(glm::eulerAngles(q*glm::quat(glm::radians(o.data.rotation))));
            if(pivotMode!=EPivot::Each)o.data.position=pivot+q*(o.data.position-pivot);
        }
        dataDirty=true;
    }
    if(mode==Transform::Scale){
        glm::vec3 from,to,factors;
        if(!(things&&SnapPair(mouse,{w,h},from,to)&&BPP::SceneEditor::SnapScale(input,from,to,factors)))factors=DragScale(input,snaps&&!SnapsToThings()?snapScale:0.f);
        factors=glm::clamp(factors,glm::vec3(.01f),glm::vec3(100.f));Scale(factors);if(pivotMode!=EPivot::Each)for(auto& o:objects)if(o.data.selected)o.data.position=pivot+gizmoAxes*(factors*(glm::transpose(gizmoAxes)*(o.data.position-pivot)));}
    return true;}
void Scene::Finish(bool cancel){if(mode==Transform::None)return;
    snapped.reset();
    if(arrayCount){
        // The copies and their movement are one undo step.
        arrayCount=0;arraySteps.clear();original.clear();mode=Transform::None;axis=-1;typed={};dataDirty=true;
        if(cancel&&Undo())redo.pop_back();
        return;
    }
    if(!cancel&&original.size()==objects.size()){
        Checkpoint();
        for(size_t i=0;i<objects.size();i++)undo.back().objects[i].data=original[i];
        for(auto& c:components){c.body.sleeping=false;c.body.sleepTimer=0;}
    }
    if(cancel&&original.size()==objects.size())for(size_t i=0;i<objects.size();++i)objects[i].data=original[i];original.clear();mode=Transform::None;axis=-1;typed={};dataDirty=true;}
}


namespace BPP::SceneEditor {
Scene::Snapshot Scene::Capture() const {
    Snapshot state{{},{},names,components,active,world,environment,partition};
    // Most meshes are the same as in the last snapshot. Those are shared instead of copied.
    const Snapshot* last=!undo.empty()?&undo.back():!redo.empty()?&redo.back():nullptr;
    state.objects.reserve(objects.size());state.geometry.reserve(objects.size());
    auto& self=const_cast<Scene&>(*this);
    for(size_t i=0;i<objects.size();++i){
        auto& o=self.objects[i];
        const auto equal=[&](const std::shared_ptr<const Geometry>& g){
            return g->vertices.size()==o.vertices.size()&&g->indices==o.indices&&
                   (o.vertices.empty()||!std::memcmp(g->vertices.data(),o.vertices.data(),o.vertices.size()*sizeof(Vertex)));
        };
        std::shared_ptr<const Geometry> shared;
        if(last){
            size_t j=i;
            if(j>=last->components.size()||last->components[j].uid!=components[i].uid)
                for(j=0;j<last->components.size()&&last->components[j].uid!=components[i].uid;)++j;
            if(j<last->geometry.size()&&equal(last->geometry[j]))shared=last->geometry[j];
        }
        // Copies of an object usually follow each other.
        if(!shared&&i&&equal(state.geometry.back()))shared=state.geometry.back();
        if(!shared)shared=std::make_shared<const Geometry>(Geometry{o.vertices,o.indices});
        std::vector<Vertex> vertices;std::vector<uint32_t> indices;
        vertices.swap(o.vertices);indices.swap(o.indices);
        state.objects.push_back(o);
        state.objects.back().editing=false;
        vertices.swap(o.vertices);indices.swap(o.indices);
        state.geometry.push_back(std::move(shared));
    }
    return state;
}
void Scene::Restore(Snapshot& state){
    for(size_t i=0;i<state.objects.size();++i){state.objects[i].vertices=state.geometry[i]->vertices;state.objects[i].indices=state.geometry[i]->indices;}
    objects.swap(state.objects);names.swap(state.names);components.swap(state.components);
    std::swap(world,state.world);std::swap(environment,state.environment);std::swap(partition,state.partition);synced.clear();
    active=state.active;preview=-1;
    contacts.clear();beginContacts.clear();touching.clear();
    ClearBodies();softMeshes.clear();
    geometryDirty=dataDirty=true;
}
void Scene::Checkpoint(){
    if(beforeCheckpoint){auto notify=std::move(beforeCheckpoint);beforeCheckpoint=nullptr;notify();}
    PushUndo(Capture());
}
void Scene::PushUndo(Snapshot&& state){
    while(undo.size()>=std::max<size_t>(1,undoLimit))undo.erase(undo.begin());
    undo.push_back(std::move(state));redo.clear();++changes;
}
bool Scene::Undo(){
    if(mode!=Transform::None||undo.empty())return false;
    redo.push_back(Capture());Restore(undo.back());undo.pop_back();++changes;return true;
}
bool Scene::Redo(){
    if(mode!=Transform::None||redo.empty())return false;
    undo.push_back(Capture());Restore(redo.back());redo.pop_back();++changes;return true;
}
void Scene::BeginPlay(){
    if(!hasPlayState){playState=Capture();time=0;hasPlayState=true;dataDirty=true;}
    playing=true;
}
bool Scene::StopPlay(){
    if(!hasPlayState)return false;
    Finish(true);Restore(playState);playState={};playing=hasPlayState=false;
    time=0;undo.clear();redo.clear();return true;
}
std::shared_ptr<void> Scene::TakePlayState(){
    if(!hasPlayState)return nullptr;
    hasPlayState=false;
    return std::make_shared<Snapshot>(std::exchange(playState,{}));
}
void Scene::GivePlayState(std::shared_ptr<void> state){
    if(!state)return;
    playState=std::move(*std::static_pointer_cast<Snapshot>(state));
    hasPlayState=playing=true;
}
std::string Scene::Unique(const std::string& base) const {
    if(Find(base)<0)return base;
    // One look at every name is enough. Trying one number after the other is slow for many copies.
    std::vector<char> taken(names.size()+2);
    const auto start=base.size()+1;
    for(const auto& name:names){
        if(name.size()<=start||name.size()>start+9||name[start-1]!='.'||name[start]=='0'||name.compare(0,start-1,base)!=0)continue;
        size_t number=0;
        for(size_t i=start;i<name.size();++i){if(name[i]<'0'||name[i]>'9'){number=0;break;}number=number*10+size_t(name[i]-'0');}
        if(number<taken.size())taken[number]=1;
    }
    size_t free=1;
    while(taken[free])++free;
    return base+"."+std::to_string(free);
}
bool Scene::Rename(int i,const std::string& name){
    if(i<0||i>=int(names.size())||name.empty()||Find(name)>=0)return false;
    names[i]=name;dataDirty=true;return true;
}
bool Scene::Remove(int i){
    if(i<0||i>=int(objects.size())||mode!=Transform::None)return false;
    const auto uid=components[i].uid;
    // Children move up to the next object.
    for(auto& c:components)if(c.parent==uid)c.parent=components[i].parent;
    objects.erase(objects.begin()+i);names.erase(names.begin()+i);components.erase(components.begin()+i);
    // Joints of a removed object would connect to nothing.
    for(size_t j=world.JointCount();j-->0;){const auto* joint=world.JointAt(j);if(joint->a==uid||joint->b==uid)world.RemoveJoint(joint->handle);}
    synced.clear();
    if(preview==i)preview=-1;else if(preview>i)--preview;
    active=-1;
    for(int j=0;j<int(objects.size());j++){
        if(objects[j].data.selected)active=j;
        components[j].body.sleeping=false;
    }
    contacts.clear();beginContacts.clear();touching.clear();geometryDirty=true;return true;
}
int Scene::DeleteSelected(){
    if(active<0||mode!=Transform::None)return 0;
    int n=0;
    for(auto& o:objects)n+=o.data.selected!=0;
    if(!n)return 0;
    Checkpoint();
    for(int i=int(objects.size())-1;i>=0;i--)if(objects[i].data.selected)Remove(i);
    return n;
}
int Scene::DuplicateSelected(){
    if(active<0||mode!=Transform::None)return 0;
    std::vector<int> ids;
    int lights=0;
    for(int i=0;i<int(objects.size());i++){
        if(objects[i].data.selected)ids.push_back(i);
        if(components[i].kind==Primitive::Light)lights+=1+int(objects[i].data.selected!=0);
    }
    if(objects.size()+ids.size()>MaxObjects||lights>8)return 0;
    Checkpoint();Select(-1,false);
    std::unordered_map<uint32_t,uint32_t> groups,copies,instances;
    for(int i:ids){
        const int copy=Copy(i);
        copies[components[size_t(i)].uid]=components[size_t(copy)].uid;
        // A whole instance of a prefab stays one.
        if(auto& link=components[size_t(copy)].prefab;!link.asset.empty()){uint32_t last=0;for(const auto& c:components)last=std::max(last,c.prefab.instance);link.instance=instances.try_emplace(link.instance,last+1).first->second;}
        // The copies of a group are a group of their own.
        if(auto& group=components[size_t(copy)].group)group=groups.try_emplace(group,NewGroup()+uint32_t(groups.size())).first->second;
        objects[size_t(copy)].data.selected=1;active=copy;
    }
    // Copies of children belong to the copies of their parents.
    for(const auto& pair:copies)if(const int i=IndexOf(pair.second);i>=0)if(const auto parent=copies.find(components[size_t(i)].parent);parent!=copies.end())components[size_t(i)].parent=parent->second;
    geometryDirty=true;return int(ids.size());
}
int Scene::Copy(int i){
    if(i<0||i>=int(objects.size())||objects.size()>=MaxObjects)return -1;
    auto object=objects[size_t(i)];auto component=components[size_t(i)];
    object.data.selected=0;object.data.radius=std::abs(object.data.radius);
    component.hidden=false;component.uid=0;component.body.sleeping=false;component.body.sleepTimer=0;
    objects.push_back(std::move(object));components.push_back(std::move(component));names.push_back(Unique(names[size_t(i)]));
    EnsureIds();geometryDirty=true;
    return int(objects.size())-1;
}
uint32_t Scene::NewGroup() const{uint32_t last=0;for(const auto& c:components)last=std::max(last,c.group);return last+1;}
void Scene::SelectGroup(int i,bool extend){
    Select(i,extend);
    if(i<0||i>=int(components.size())||!components[size_t(i)].group)return;
    const auto selected=objects[size_t(i)].data.selected;
    for(size_t j=0;j<objects.size();++j)if(components[j].group==components[size_t(i)].group&&!components[j].hidden)objects[j].data.selected=selected;
    if(selected)active=i;else if(active>=0&&!objects[size_t(active)].data.selected){active=-1;for(int j=int(objects.size())-1;j>=0&&active<0;--j)if(objects[size_t(j)].data.selected)active=j;}
}
int Scene::GroupSelected(bool group){
    if(active<0||mode!=Transform::None)return 0;
    Checkpoint();
    const auto number=group?NewGroup():0u;
    int n=0;
    for(size_t i=0;i<objects.size();++i)if(objects[i].data.selected){components[i].group=number;++n;}
    return n;
}
void Scene::Wake(int i){
    if(i<0||i>=int(components.size()))return;
    components[size_t(i)].body.sleeping=false;components[size_t(i)].body.sleepTimer=0;dataDirty=true;
}
bool Scene::SetHidden(int i,bool hide){
    if(i<0||i>=int(objects.size())||mode!=Transform::None)return false;
    components[i].hidden=hide;
    auto& d=objects[i].data;
    d.radius=std::abs(d.radius)*(hide?-1.f:1.f);
    if(hide){d.selected=0;if(active==i)active=-1;if(preview==i)preview=-1;}
    dataDirty=true;return true;
}
int Scene::HideSelected(bool inverse){
    if(active<0)return 0;
    Checkpoint();int n=0;
    for(int i=0;i<int(objects.size());i++)if(bool(objects[i].data.selected)!=inverse)n+=SetHidden(i,true);
    return n;
}
int Scene::UnhideAll(){
    int n=0;
    for(int i=0;i<int(objects.size());i++)if(components[i].hidden){if(!n)Checkpoint();n+=SetHidden(i,false);}
    return n;
}
void Scene::ClearTransform(Transform kind){
    if(active<0)return;
    Checkpoint();
    for(auto& o:objects)if(o.data.selected){
        if(kind==Transform::Move)o.data.position={};
        if(kind==Transform::Rotate)o.data.rotation={};
        if(kind==Transform::Scale)o.data.scale=glm::vec3(1);
    }
    dataDirty=true;
}
size_t Scene::Triangles() const{
    size_t n=0;for(auto& o:objects)if(o.data.radius>=0)n+=o.indices.size()/3;return n;
}
void Scene::FrameAll(){
    glm::vec3 lo(1e8f),hi(-1e8f);
    for(auto& o:objects)if(o.data.radius>=0){
        auto& d=o.data;float r=d.radius*std::max({d.scale.x,d.scale.y,d.scale.z});
        lo=glm::min(lo,d.position-r);hi=glm::max(hi,d.position+r);
    }
    if(lo.x>hi.x)return;
    camera.target=(lo+hi)*.5f;camera.distance=std::max(1.f,glm::length(hi-lo)*1.5f);
}
}
