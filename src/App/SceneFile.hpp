#pragma once
#include "SceneEditor/SceneEditor.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <unordered_set>

namespace SceneFile {
using namespace BPP::SceneEditor;
inline void writeVec(std::ostream& f,glm::vec3 v){f<<v.x<<' '<<v.y<<' '<<v.z<<' ';}
inline bool readVec(std::istream& f,glm::vec3& v){
    return (f>>v.x>>v.y>>v.z)&&glm::all(glm::lessThanEqual(glm::abs(v),glm::vec3(1e6f)));
}
// Store filenames, never transient descriptor indices.
template<class Lookup> bool Save(const Scene& scene,const std::filesystem::path& path,Lookup lookup){
    auto temp=path;temp+=".tmp";
    std::ofstream f(temp);
    if(!f)return false;
    f<<std::setprecision(9)<<"BPP_SCENE_1 "<<scene.objects.size()<<' ';
    writeVec(f,scene.gravity);writeVec(f,scene.camera.target);
    f<<scene.camera.yaw<<' '<<scene.camera.pitch<<' '<<scene.camera.distance<<' '<<scene.camera.ortho<<'\n';
    for(size_t i=0;i<scene.objects.size();++i){
        auto& c=scene.components[i];auto& d=scene.objects[i].data;auto& b=c.body;
        f<<int(c.kind)<<' '<<std::quoted(scene.names[i])<<' '<<std::quoted(lookup(d.texturePair))<<' ';
        writeVec(f,d.position);writeVec(f,d.rotation);writeVec(f,d.scale);writeVec(f,c.half);
        writeVec(f,c.color);
        f<<c.power<<' '<<c.range<<' '<<c.fov<<' '<<c.hidden<<' '<<int(b.motion)<<' ';
        writeVec(f,b.velocity);writeVec(f,b.angularVelocity);
        f<<b.mass<<' '<<b.bounce<<' '<<b.friction<<' '<<b.gravityScale<<' '<<b.linearDamping<<' '
         <<b.angularDamping<<' '<<b.lockRotation<<' '<<b.trigger<<'\n';
    }
    // Older versions stop reading before this part.
    f<<"JOINTS "<<scene.world.JointCount()<<'\n';
    for(size_t i=0;i<scene.world.JointCount();++i){
        const auto& j=*scene.world.JointAt(i);
        f<<int(j.type)<<' '<<scene.IndexOf(j.a)<<' '<<(j.b==UINT32_MAX?-1:scene.IndexOf(j.b))<<' ';
        writeVec(f,j.anchorA);writeVec(f,j.anchorB);writeVec(f,j.axisA);writeVec(f,j.axisB);
        f<<j.reference.x<<' '<<j.reference.y<<' '<<j.reference.z<<' '<<j.reference.w<<' '<<j.minDistance<<' '<<j.maxDistance<<' '
         <<j.stiffness<<' '<<j.damping<<' '<<j.motorSpeed<<' '<<j.motorTorque<<' '<<j.breakImpulse<<' '<<j.collide<<'\n';
    }
    f.close();
    return f&&MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
template<class Resolve> bool Load(Scene& scene,const std::filesystem::path& path,Resolve resolve){
    std::error_code ec;
    if(std::filesystem::file_size(path,ec)>8*1024*1024||ec)return false;
    std::ifstream f(path);
    Scene next;
    auto& cam=next.camera;
    cam.sensitivity=scene.camera.sensitivity;
    std::string header;
    int count;
    if(!(f>>header>>count)||header!="BPP_SCENE_1"||count<1||count>int(MaxObjects)||
       !readVec(f,next.gravity)||!readVec(f,cam.target)||
       !(f>>cam.yaw>>cam.pitch>>cam.distance>>cam.ortho)||!(cam.distance>0&&cam.distance<1e6f))return false;
    std::unordered_set<std::string> names;
    std::vector<std::string> textures;
    for(int i=0;i<count;i++){
        int kind,motion;std::string name,tex;
        if(!(f>>kind>>std::quoted(name)>>std::quoted(tex))||kind<0||kind>int(Primitive::Capsule)||
           name.empty()||!names.insert(name).second||!next.Add(Primitive(kind)))return false;
        if(!tex.empty()&&tex!="@default"&&(tex.find_first_of("/\\:")!=std::string::npos||
            std::filesystem::path(tex).extension()!=".bc7"))return false;
        textures.push_back(tex);
        next.names.back()=name;
        auto& c=next.components.back();auto& d=next.objects.back().data;auto& b=c.body;
        if(!readVec(f,d.position)||!readVec(f,d.rotation)||!readVec(f,d.scale)||!readVec(f,c.half)||
           !readVec(f,c.color)||!(f>>c.power>>c.range>>c.fov>>c.hidden>>motion)||motion<0||motion>3||
           !readVec(f,b.velocity)||!readVec(f,b.angularVelocity)||
           !(f>>b.mass>>b.bounce>>b.friction>>b.gravityScale>>b.linearDamping>>b.angularDamping>>b.lockRotation>>b.trigger)||
           b.mass<=0||b.friction<0||glm::any(glm::lessThanEqual(d.scale,glm::vec3(0)))||
           glm::any(glm::lessThanEqual(c.half,glm::vec3(0))))return false;
        b.motion=BPP::Physics::Motion(motion);
        if(c.kind==Primitive::Cube&&c.half.x!=.5f){
            auto data=d;next.objects.back()=Object{};next.objects.back().AddCube(data.position,c.half.x);
            data.radius=d.radius;d=data;
        }
        next.SetHidden(i,c.hidden);
    }
    std::string section;
    int joints=0;
    if(f>>section){
        if(section!="JOINTS"||!(f>>joints)||joints<0||joints>int(MaxObjects)*4)return false;
        next.EnsureIds();
        for(int i=0;i<joints;++i){
            BPP::Physics::Joint j;
            int type,a,b;
            if(!(f>>type>>a>>b)||type<0||type>int(BPP::Physics::JointType::Distance)||a<0||a>=count||b<-1||b>=count||a==b||
               !readVec(f,j.anchorA)||!readVec(f,j.anchorB)||!readVec(f,j.axisA)||!readVec(f,j.axisB)||
               !(f>>j.reference.x>>j.reference.y>>j.reference.z>>j.reference.w>>j.minDistance>>j.maxDistance
                  >>j.stiffness>>j.damping>>j.motorSpeed>>j.motorTorque>>j.breakImpulse>>j.collide)||
               glm::length(j.axisA)<1e-5f||glm::length(j.axisB)<1e-5f||!(j.minDistance>=0&&j.maxDistance>=j.minDistance))return false;
            j.type=BPP::Physics::JointType(type);
            j.a=next.components[a].uid;j.b=b<0?UINT32_MAX:next.components[b].uid;
            next.world.AddJoint(j);
        }
    }
    next.Select(-1,false);
    for(int i=0;i<count;i++)if(!textures[i].empty()){
        auto id=resolve(textures[i]);
        if(id==UINT32_MAX)return false;
        next.objects[i].data.texturePair=id;
    }
    scene=std::move(next);
    return true;
}
}
