#pragma once
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include "SceneEditor/Navigation.hpp"
#include "Engine/Assets/Assets.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_set>

namespace SceneFile {
using namespace BPP::SceneEditor;
/** Everything of a surface that MATERIAL does not contain: newer values, maps by name and the asset it follows. */
/** Everything about a body that older scenes did not know. */
inline FJson MatterToJson(const Component& c){
    auto json=FJson::Object();
    const auto vec=[](glm::vec3 v){auto a=FJson::Array();for(int i=0;i<3;++i)a.Add(double(v[i]));return a;};
    if(!c.physicsMaterial.empty())json.Set("Material",c.physicsMaterial);
    if(!c.profile.empty())json.Set("Profile",c.profile);
    if(c.body.staticFriction>=0)json.Set("StaticFriction",double(c.body.staticFriction));
    if(c.body.centerOfMass!=glm::vec3(0))json.Set("CenterOfMass",vec(c.body.centerOfMass));
    if(c.body.inertia!=glm::vec3(0))json.Set("Inertia",vec(c.body.inertia));
    if(c.body.ccd)json.Set("Ccd",true);
    if(auto nav=NavRoleToJson(c.navigation);nav.Size())json.Set("Navigation",std::move(nav));
    if(!c.landscapeAsset.empty())json.Set("Landscape",c.landscapeAsset);
    if(c.path)json.Set("Path",c.path->ToJson());
    if(!c.procedural.empty()){json.Set("Procedural",c.procedural);json.Set("ProceduralSeed",double(c.proceduralSeed));}
    if(c.proceduralMark)json.Set("ProceduralMark",double(c.proceduralMark));
    if(auto soft=SoftToJson(c.soft);soft.Size())json.Set("Soft",std::move(soft));
    if(auto broken=BreakToJson(c.breaking);broken.Size())json.Set("Break",std::move(broken));
    return json;
}
inline void MatterFromJson(const FJson& json,Component& c){
    const auto vec=[](const FJson& j,float low,float high){glm::vec3 v(0);for(int i=0;i<3;++i)if(const double n=j[size_t(i)].AsNumber();std::isfinite(n))v[i]=std::clamp(float(n),low,high);return v;};
    c.physicsMaterial=json["Material"].AsString();
    c.profile=json["Profile"].AsString();
    c.body.staticFriction=float(std::clamp(json["StaticFriction"].AsNumber(-1),-1.,10.));
    c.body.centerOfMass=vec(json["CenterOfMass"],-1000,1000);
    c.body.inertia=vec(json["Inertia"],0,1e6f);
    c.body.ccd=json["Ccd"].AsBool();
    NavRoleFromJson(json["Navigation"],c.navigation);
    if(json["Path"].IsObject())c.path=std::make_shared<FPath>(FPath::FromJson(json["Path"]));else c.path.reset();
    c.procedural=json["Procedural"].AsString();
    c.proceduralMark=uint32_t(std::clamp(json["ProceduralMark"].AsNumber(),0.,4294967295.));
    c.proceduralSeed=uint32_t(std::clamp(json["ProceduralSeed"].AsNumber(1),0.,4294967295.));
    if(const auto& land=json["Landscape"].AsString();land!=c.landscapeAsset){c.landscapeAsset=land;c.landscape.reset();c.foliage.reset();}
    SoftFromJson(json["Soft"],c.soft);
    BreakFromJson(json["Break"],c.breaking);
}
inline FJson SurfaceToJson(const ObjectMaterial& m,const std::string& asset,const FJson& parameters){
    auto more=m;
    const ObjectMaterial usual;
    more.color=usual.color;more.roughness=usual.roughness;more.metallic=usual.metallic;more.emission=usual.emission;more.flags=0;more.tiling=usual.tiling;more.offset=usual.offset;
    auto json=MaterialToJson(more);
    for(size_t i=0;i<MaterialMapCount;++i)if(const auto name=FAssets::Get().MapName(m,EMaterialMap(i));!name.empty())json.Set(std::string(MaterialMapName(EMaterialMap(i)))+"Map",name);
    if(!asset.empty())json.Set("Asset",asset);
    if(parameters.Size())json.Set("Parameters",parameters);
    return json;
}
inline void SurfaceFromJson(const FJson& json,ObjectMaterial& m,std::string& asset,FJson& parameters){
    if(json["Parameters"].IsObject())parameters=json["Parameters"];
    MaterialFromJson(json,m);
    for(size_t i=0;i<MaterialMapCount;++i)if(const auto key=std::string(MaterialMapName(EMaterialMap(i)))+"Map";json.Has(key))FAssets::Get().SetMap(m,EMaterialMap(i),json[key.c_str()].AsString());
    if(json.Has("Asset"))asset=json["Asset"].AsString();
}
inline void writeVec(std::ostream& f,glm::vec3 v){f<<v.x<<' '<<v.y<<' '<<v.z<<' ';}
inline bool readVec(std::istream& f,glm::vec3& v){
    return (f>>v.x>>v.y>>v.z)&&glm::all(glm::lessThanEqual(glm::abs(v),glm::vec3(1e6f)));
}
inline void WriteMesh(std::ostream& f,const EditMesh& mesh){
    size_t wires=0;
    for(const auto& e:mesh.edges)wires+=!e.count;
    f<<mesh.twoSided<<' '<<mesh.vertices.size()<<' '<<mesh.faces.size()<<' '<<wires<<'\n';
    for(const auto& v:mesh.vertices){writeVec(f,v.pos);f<<'\n';}
    for(const auto& face:mesh.faces){
        f<<face.count<<' '<<face.smooth;
        for(uint32_t c=face.first;c<face.first+face.count;++c)f<<' '<<mesh.corners[c].vertex<<' '<<mesh.corners[c].uv.x<<' '<<mesh.corners[c].uv.y;
        f<<'\n';
    }
    for(const auto& e:mesh.edges)if(!e.count)f<<e.a<<' '<<e.b<<'\n';
}
/** Null when the text is damaged. */
inline std::shared_ptr<EditMesh> ReadMesh(std::istream& f){
    size_t vertices=0,faces=0,wires=0;
    auto mesh=std::make_shared<EditMesh>();
    if(!(f>>mesh->twoSided>>vertices>>faces>>wires)||vertices>MaxMeshVertices||faces>MaxMeshVertices*4||wires>MaxMeshVertices*4)return nullptr;
    mesh->vertices.resize(vertices);
    for(auto& v:mesh->vertices)if(!readVec(f,v.pos))return nullptr;
    std::vector<EditCorner> corners;
    for(size_t i=0;i<faces;++i){
        size_t size=0;bool smooth=false;
        if(!(f>>size>>smooth)||size<3||size>MaxMeshVertices)return nullptr;
        corners.resize(size);
        for(auto& c:corners)if(!(f>>c.vertex>>c.uv.x>>c.uv.y))return nullptr;
        mesh->AddFace(corners,smooth);
    }
    for(size_t i=0;i<wires;++i){
        uint32_t a=0,b=0;
        if(!(f>>a>>b)||a==b)return nullptr;
        mesh->AddWire(a,b);
    }
    if(!mesh->Valid())return nullptr;
    mesh->Connect();
    return mesh;
}
inline void WriteLod(std::ostream& f,const FLodSettings& lod){
    f<<int(lod.method)<<' '<<std::quoted(lod.builder)<<' '<<int(lod.transition)<<' '<<lod.levels<<' '<<lod.areaWeighted<<' '<<lod.bias<<' '<<lod.forcedLevel<<' '<<lod.maxDrawDistance;
    for(const float share:lod.share)f<<' '<<share;
    for(const float distance:lod.distance)f<<' '<<distance;
}
inline bool ReadLod(std::istream& f,FLodSettings& lod){
    int method,transition;
    if(!(f>>method>>std::quoted(lod.builder)>>transition>>lod.levels>>lod.areaWeighted>>lod.bias>>lod.forcedLevel>>lod.maxDrawDistance))return false;
    // A newer version may know more methods. Those fall back to the usual one.
    lod.method=ELodMethod(std::clamp(method,0,255));lod.transition=ELodTransition(std::clamp(transition,0,255));
    for(float& share:lod.share)if(!(f>>share))return false;
    for(float& distance:lod.distance)if(!(f>>distance))return false;
    return true;
}
// Polygons of edited objects. Version 1 of the file does not have this part.
inline void SaveMeshes(std::ostream& f,const Scene& scene){
    size_t count=0;
    for(const auto& c:scene.components)count+=c.mesh!=nullptr;
    f<<"MESHES "<<count<<'\n';
    for(size_t i=0;i<scene.components.size();++i)if(const auto& mesh=scene.components[i].mesh){
        f<<i<<' ';
        WriteMesh(f,*mesh);
    }
}
inline bool LoadMeshes(std::istream& f,Scene& scene){
    int count=0;
    if(!(f>>count)||count<0||count>int(scene.objects.size()))return false;
    for(int n=0;n<count;++n){
        int object=-1;
        if(!(f>>object)||object<0||object>=int(scene.objects.size()))return false;
        const auto mesh=ReadMesh(f);
        if(!mesh||!scene.SetMesh(object,mesh))return false;
    }
    return true;
}
// Things that were added to objects, since version 3. Every line starts with a word, and unknown ones are skipped.
inline void writeValue(std::ostream& f,const BppValue& v){
    char number[40];
    std::snprintf(number,sizeof number,"%.17g",v.AsFloat());
    f<<' '<<int(v.Type())<<' '<<std::quoted(v.Type()==EBppType::Float?std::string(number):v.AsString());
}
inline bool readValue(std::istream& f,BppValue& v){
    int type;std::string text;
    if(!(f>>type>>std::quoted(text))||type<0||type>int(EBppType::String))return false;
    v=BppValue::Parse(EBppType(type),text);
    return true;
}
inline void SaveExtras(std::ostream& f,const Scene& scene){
    f<<"EXTRAS\n";
    const auto& e=scene.environment;
    f<<"SUN "<<e.sunHeight<<' '<<e.sunTurn<<' '<<e.sunPower<<' ';
    writeVec(f,e.sunColor);
    f<<e.sunAlways<<' '<<e.sunSize<<"\nSKY "<<e.sky<<' ';
    writeVec(f,e.skyTop);writeVec(f,e.horizon);writeVec(f,e.ground);
    f<<"\nFOG "<<e.fog<<' ';
    writeVec(f,e.fogColor);
    f<<e.fogHeight<<' '<<e.fogFalloff<<' '<<e.fogFromSky<<'\n';
    if(!(scene.partition==FPartition{}))f<<"PARTITION "<<std::quoted(scene.partition.ToJson().ToString(0))<<'\n';
    if(e.look!=FPostProcess{})f<<"LOOK "<<std::quoted(PostToJson(e.look).ToString(0))<<'\n';
    if(!e.picture.empty())f<<"SURROUNDINGS "<<std::quoted(e.picture)<<' '<<e.pictureTurn<<'\n';
    for(size_t i=0;i<scene.components.size();++i){
        const auto& c=scene.components[i];
        if(const auto& m=scene.objects[i].material;m!=ObjectMaterial{})
            f<<"MATERIAL "<<i<<' '<<m.color.r<<' '<<m.color.g<<' '<<m.color.b<<' '<<m.color.a<<' '<<m.roughness<<' '<<m.metallic<<' '<<m.emission<<' '<<m.flags<<' '
             <<m.tiling.x<<' '<<m.tiling.y<<' '<<m.offset.x<<' '<<m.offset.y<<'\n';
        if(const auto surface=SurfaceToJson(scene.objects[i].material,c.material,c.parameters);surface.Size())f<<"SURFACE "<<i<<' '<<std::quoted(surface.ToString(0))<<'\n';
        if(c.lamp!=FLampSettings{})f<<"LAMP "<<i<<' '<<std::quoted(LampToJson(c.lamp).ToString(0))<<'\n';
        if(c.shape!=EBodyShape::Automatic||c.body.lockMove||c.body.lockTurn)f<<"BODY "<<i<<' '<<int(c.shape)<<' '<<int(c.body.lockMove)<<' '<<int(c.body.lockTurn)<<'\n';
        if(c.body.layer!=1||c.body.mask!=0xFFFF)f<<"LAYER "<<i<<' '<<c.body.layer<<' '<<c.body.mask<<'\n';
        if(!c.asset.empty())f<<"ASSET "<<i<<' '<<std::quoted(c.asset)<<'\n';
        if(c.group)f<<"GROUP "<<i<<' '<<c.group<<'\n';
        if(c.parent)if(const int parent=scene.IndexOf(c.parent);parent>=0)f<<"PARENT "<<i<<' '<<parent<<'\n';
        if(!c.prefab.asset.empty())f<<"PREFAB "<<i<<' '<<std::quoted(c.prefab.asset)<<' '<<c.prefab.instance<<' '<<std::quoted(c.prefab.part)<<' '<<std::quoted(scene.PrefabOverrides(int(i)).ToString(0))<<'\n';
        if(!c.tags.empty()){
            f<<"TAGS "<<i<<' '<<c.tags.size();
            for(const auto& tag:c.tags)f<<' '<<std::quoted(tag);
            f<<'\n';
        }
        if(const auto& lod=scene.objects[i].lod;lod!=FLodSettings{}){
            f<<"LOD "<<i<<' ';
            WriteLod(f,lod);
            f<<'\n';
        }
        for(const auto& m:c.modifiers){
            f<<"MODIFIER "<<i<<' '<<std::quoted(m.type)<<' '<<m.enabled<<' '<<m.inEditMode<<' '<<m.expanded<<' '<<m.values.size();
            for(const auto& v:m.values)f<<' '<<std::quoted(v.first)<<' '<<v.second;
            f<<'\n';
        }
        if(c.locked||!c.folder.empty())f<<"FOLDER "<<i<<' '<<c.locked<<' '<<std::quoted(c.folder)<<'\n';
        if(const auto json=MatterToJson(c);json.Size())f<<"MATTER "<<i<<' '<<std::quoted(json.ToString(0))<<'\n';
        if(const auto json=AnimationToJson(c.animation);json.Size())f<<"ANIMATION "<<i<<' '<<std::quoted(json.ToString(0))<<'\n';
        if(!c.bone.empty()){
            f<<"BONE "<<i<<' '<<std::quoted(c.bone)<<' ';
            const auto& p=c.bonePlace;
            for(const float v:{p.Position.x,p.Position.y,p.Position.z,p.Rotation.w,p.Rotation.x,p.Rotation.y,p.Rotation.z,p.Scale.x,p.Scale.y,p.Scale.z})f<<v<<' ';
            f<<'\n';
        }
        for(const auto& s:c.scripts){
            f<<"SCRIPT "<<i<<' '<<std::quoted(s.className)<<' '<<s.enabled<<' '<<s.values.size();
            for(const auto& v:s.values){f<<' '<<std::quoted(v.first);writeValue(f,v.second);}
            f<<'\n';
        }
    }
    for(size_t i=0;i<scene.world.JointCount();++i)if(const auto& j=*scene.world.JointAt(i);j.limited)f<<"LIMIT "<<i<<' '<<j.minAngle<<' '<<j.maxAngle<<'\n';
    f<<"END\n";
}
inline bool LoadExtras(std::istream& f,Scene& scene){
    constexpr size_t most=4096;
    const auto object=[&](size_t& i){return bool(f>>i)&&i<scene.components.size();};
    std::string word;
    std::vector<std::pair<size_t,std::string>> linked;
    while(f>>word){
        size_t i=0,count=0;
        if(word=="END"){
            for(size_t k=0;k<scene.components.size();++k)scene.UpdateModifiers(int(k));
            scene.SyncPrefabs(linked);
            return true;
        }
        if(word=="BODY"){
            int shape,move,turn;
            if(!object(i)||!(f>>shape>>move>>turn)||shape<0||shape>=int(EBodyShape::Count)||move<0||move>7||turn<0||turn>7)return false;
            scene.components[i].shape=EBodyShape(shape);
            scene.components[i].body.lockMove=uint8_t(move);scene.components[i].body.lockTurn=uint8_t(turn);
        }else if(word=="LAYER"){
            if(!object(i)||!(f>>scene.components[i].body.layer>>scene.components[i].body.mask))return false;
        }else if(word=="MATERIAL"){
            ObjectMaterial m;
            if(!object(i)||!(f>>m.color.r>>m.color.g>>m.color.b>>m.color.a>>m.roughness>>m.metallic>>m.emission>>m.flags>>m.tiling.x>>m.tiling.y>>m.offset.x>>m.offset.y))return false;
            scene.objects[i].material=m;
        }else if(word=="SURFACE"||word=="LAMP"){
            std::string text;
            FJson json;
            if(!object(i)||!(f>>std::quoted(text))||!FJson::Parse(text,json))return false;
            if(word=="LAMP")LampFromJson(json,scene.components[i].lamp);
            else SurfaceFromJson(json,scene.objects[i].material,scene.components[i].material,scene.components[i].parameters);
        }else if(word=="PARTITION"){
            std::string text;
            FJson json;
            if(!(f>>std::quoted(text))||!FJson::Parse(text,json))return false;
            scene.partition=FPartition::FromJson(json);
        }else if(word=="LOOK"){
            std::string text;
            FJson json;
            if(!(f>>std::quoted(text))||!FJson::Parse(text,json))return false;
            PostFromJson(json,scene.environment.look);
        }else if(word=="SURROUNDINGS"){
            if(!(f>>std::quoted(scene.environment.picture)>>scene.environment.pictureTurn))return false;
        }else if(word=="SUN"){
            auto& e=scene.environment;
            if(!(f>>e.sunHeight>>e.sunTurn>>e.sunPower)||!readVec(f,e.sunColor)||!(f>>e.sunAlways>>e.sunSize))return false;
        }else if(word=="SKY"){
            auto& e=scene.environment;
            if(!(f>>e.sky)||!readVec(f,e.skyTop)||!readVec(f,e.horizon)||!readVec(f,e.ground))return false;
        }else if(word=="FOG"){
            auto& e=scene.environment;
            if(!(f>>e.fog)||!readVec(f,e.fogColor)||!(f>>e.fogHeight>>e.fogFalloff>>e.fogFromSky))return false;
        }else if(word=="ASSET"){
            std::string name;
            if(!object(i)||!(f>>std::quoted(name)))return false;
            // The name stays when the file is missing, so nothing is lost when the scene is saved again.
            if(IsMesh(scene.components[i].kind)&&!scene.SetMeshAsset(int(i),name))scene.components[i].asset=name;
        }else if(word=="GROUP"){
            if(!object(i)||!(f>>scene.components[i].group))return false;
        }else if(word=="PARENT"){
            size_t parent=0;
            if(!object(i)||!object(parent)||i==parent)return false;
            scene.EnsureIds();
            scene.components[i].parent=scene.components[parent].uid;
        }else if(word=="PREFAB"){
            FPrefabLink link;std::string changes;
            if(!object(i)||!(f>>std::quoted(link.asset)>>link.instance>>std::quoted(link.part)>>std::quoted(changes)))return false;
            scene.components[i].prefab=std::move(link);
            linked.emplace_back(i,std::move(changes));
        }else if(word=="TAGS"){
            if(!object(i)||!(f>>count)||count>most)return false;
            auto& tags=scene.components[i].tags;
            tags.resize(count);
            for(auto& tag:tags)if(!(f>>std::quoted(tag)))return false;
        }else if(word=="MODIFIER"){
            FModifier m;
            if(!object(i)||!(f>>std::quoted(m.type)>>m.enabled>>m.inEditMode>>m.expanded>>count)||count>most)return false;
            m.values.resize(count);
            for(auto& v:m.values)if(!(f>>std::quoted(v.first)>>v.second))return false;
            if(IsMesh(scene.components[i].kind))scene.components[i].modifiers.push_back(std::move(m));
        }else if(word=="SCRIPT"){
            FScriptSlot s;
            if(!object(i)||!(f>>std::quoted(s.className)>>s.enabled>>count)||count>most)return false;
            s.values.resize(count);
            for(auto& v:s.values)if(!(f>>std::quoted(v.first))||!readValue(f,v.second))return false;
            scene.components[i].scripts.push_back(std::move(s));
        }else if(word=="FOLDER"){
            bool locked=false;
            std::string folder;
            if(!object(i)||!(f>>locked>>std::quoted(folder)))return false;
            scene.components[i].locked=locked;scene.components[i].folder=folder;
        }else if(word=="MATTER"){
            std::string text;
            FJson json;
            if(!object(i)||!(f>>std::quoted(text)))return false;
            if(FJson::Parse(text,json))MatterFromJson(json,scene.components[i]);
        }else if(word=="ANIMATION"){
            std::string text;
            FJson json;
            if(!object(i)||!(f>>std::quoted(text)))return false;
            if(FJson::Parse(text,json))AnimationFromJson(json,scene.components[i].animation);
        }else if(word=="BONE"){
            float v[10];
            if(!object(i)||!(f>>std::quoted(scene.components[i].bone)))return false;
            for(auto& n:v)if(!(f>>n))return false;
            const glm::quat turn(v[3],v[4],v[5],v[6]);
            scene.components[i].bonePlace={{v[0],v[1],v[2]},glm::length(turn)>1e-6f?glm::normalize(turn):glm::quat(1,0,0,0),{v[7],v[8],v[9]}};
        }else if(word=="LOD"){
            FLodSettings lod;
            if(!object(i)||!ReadLod(f,lod))return false;
            scene.SetLodSettings(int(i),lod);
        }else if(word=="LIMIT"){
            float low,high;
            if(!(f>>i>>low>>high)||i>=scene.world.JointCount()||!(low<=high))return false;
            auto* joint=scene.world.FindJoint(scene.world.JointAt(i)->handle);
            joint->limited=true;joint->minAngle=low;joint->maxAngle=high;
        }else std::getline(f,word);
    }
    return false;
}
// Store filenames, never transient descriptor indices.
template<class Lookup> void Write(const Scene& scene,std::ostream& f,Lookup lookup){
    f<<std::setprecision(9)<<"BPP_SCENE_3 "<<scene.objects.size()<<' ';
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
    SaveMeshes(f,scene);
    SaveExtras(f,scene);
}
template<class Lookup> bool Save(const Scene& scene,const std::filesystem::path& path,Lookup lookup){
    auto temp=path;temp+=".tmp";
    std::ofstream f(temp);
    if(!f)return false;
    Write(scene,f,lookup);
    f.close();
    return f&&MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
template<class Resolve> bool Read(Scene& scene,std::istream& f,Resolve resolve){
    Scene next;
    auto& cam=next.camera;
    // Preferences belong to the user, not to the file.
    cam.CopyPreferences(scene.camera);
    next.snap=scene.snap;next.snapMove=scene.snapMove;next.snapRotate=scene.snapRotate;next.snapScale=scene.snapScale;
    next.snapMoves=scene.snapMoves;next.snapTurns=scene.snapTurns;next.snapSizes=scene.snapSizes;next.snapTo=scene.snapTo;next.snapAlign=scene.snapAlign;
    next.undoLimit=scene.undoLimit;next.physics=scene.physics;
    std::string header;
    int count;
    if(!(f>>header>>count)||(header!="BPP_SCENE_1"&&header!="BPP_SCENE_2"&&header!="BPP_SCENE_3")||count<0||count>int(MaxObjects)||
       !readVec(f,next.gravity)||!readVec(f,cam.target)||
       !(f>>cam.yaw>>cam.pitch>>cam.distance>>cam.ortho)||!(cam.distance>0&&cam.distance<1e6f))return false;
    std::unordered_set<std::string> names;
    std::vector<std::string> textures;
    for(int i=0;i<count;i++){
        int kind,motion;std::string name,tex;
        if(!(f>>kind>>std::quoted(name)>>std::quoted(tex))||kind<0||kind>=PrimitiveCount||
           name.empty()||!names.insert(name).second||!next.Add(Primitive(kind)))return false;
        if(!tex.empty()&&tex!="@default"&&(tex.find('\\')!=std::string::npos||tex.find("..")!=std::string::npos||tex[0]=='/'||(tex.size()>1&&tex[1]==':')))return false;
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
        // Joints are stored for the present shapes, so nothing may move them while the meshes are set.
        std::vector<BPP::Physics::Joint> anchors;
        for(size_t i=0;i<next.world.JointCount();++i)anchors.push_back(*next.world.JointAt(i));
        if(header!="BPP_SCENE_1"&&(!(f>>section)||section!="MESHES"||!LoadMeshes(f,next)))return false;
        if(header=="BPP_SCENE_3"&&(!(f>>section)||section!="EXTRAS"||!LoadExtras(f,next)))return false;
        for(const auto& joint:anchors)if(auto* j=next.world.FindJoint(joint.handle)){j->anchorA=joint.anchorA;j->anchorB=joint.anchorB;}
    }
    next.Select(-1,false);
    for(int i=0;i<count;i++)if(!textures[i].empty()){
        auto id=resolve(textures[i]);
        if(id==UINT32_MAX)return false;
        next.objects[i].data.texturePair=id;
    }
    // Empty levels never call Add(), but must still replace the previous GPU geometry.
    next.geometryDirty=true;
    scene=std::move(next);
    return true;
}
template<class Resolve> bool Load(Scene& scene,const std::filesystem::path& path,Resolve resolve){
    std::error_code ec;
    if(std::filesystem::file_size(path,ec)>256*1024*1024||ec)return false;
    std::ifstream f(path);
    return Read(scene,f,resolve);
}
}
