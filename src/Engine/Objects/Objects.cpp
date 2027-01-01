#include "Engine/Objects/Objects.hpp"
#include "Core/Core.h"
#include "PWidget/TextEngine.hpp"
#include "Engine/Engine.hpp"
#include "Engine/Renderer/GpuMemory.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Slate/Icons.hpp"
#include "Slate/Slate.hpp"
#include "PWidget/Pannels.hpp"
#include <iostream>
#include <glm/glm.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/gtc/packing.hpp>
#include <vector>
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <limits>
#include <stdexcept>
#include <cstring>
#include <algorithm>
#include <unordered_map>

#ifdef BPP_ENGINE_EXPORTS
BPP_ENGINE uint32_t worldVertexCount = 0;
BPP_ENGINE uint32_t worldIndexCount = 0;
BPP_ENGINE uint32_t hudIndexCount = 0;
#endif

// Bridges Slate.dll to TextEngine in Engine.dll.
static void EngineTextRenderBridge(
    const std::string& text,
    const BPP::FSlateFontInfo& font,
    glm::vec2 pos,
    glm::vec4 color,
    std::vector<Vertex_hud>& outVertices,
    std::vector<uint16_t>& outIndices,
    void* userData)
{
    BppEngine* engine = static_cast<BppEngine*>(userData);
    if (engine) {
        BPP::ProcessTextAndGenerateHUD(*engine, engine->hudFontAtlas, text, font, pos, color, outVertices, outIndices);
    }
}

VkVertexInputBindingDescription getBindingDescription() {
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return bindingDescription;
}

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions() {
    std::vector<VkVertexInputAttributeDescription> attributeDescriptions(3);

    // Position (location = 0).
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Vertex, pos);

    // Packed normal (location = 1).
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    attributeDescriptions[1].offset = offsetof(Vertex, Normal);

    // UV (location = 2).
    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R16G16_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Vertex, uv);

    return attributeDescriptions;
}

void destroyobjectsbuffers(VkDevice device, ObjectBuffers& objbuffers) {
    if(objbuffers.stagingMap)vkUnmapMemory(device,objbuffers.stagingMemory);
    if(objbuffers.staging)vkDestroyBuffer(device,objbuffers.staging,nullptr);
    if(objbuffers.stagingMemory)vkFreeMemory(device,objbuffers.stagingMemory,nullptr);
    for(uint32_t i=0;i<ObjectBuffers::FrameSlots;++i){
        if(objbuffers.hudVertices[i])vkUnmapMemory(device,objbuffers.vertexBuffersMemory[1+i]);
        if(objbuffers.hudIndices[i])vkUnmapMemory(device,objbuffers.indexBuffersMemory[1+i]);
    }
    if(objbuffers.objectMap)vkUnmapMemory(device,objbuffers.ObjectDataBufferMemory);
    if(objbuffers.statsMap)vkUnmapMemory(device,objbuffers.statsMemory);
    for(const auto buffer:{objbuffers.drawBuffer,objbuffers.statsBuffer})if(buffer)vkDestroyBuffer(device,buffer,nullptr);
    for(const auto memory:{objbuffers.drawMemory,objbuffers.statsMemory})if(memory)vkFreeMemory(device,memory,nullptr);
    for (size_t i = 0; i < objbuffers.vertexBuffers.size(); ++i) {
        if (objbuffers.vertexBuffers[i]) vkDestroyBuffer(device, objbuffers.vertexBuffers[i], nullptr);
        if (objbuffers.vertexBuffersMemory[i]) vkFreeMemory(device, objbuffers.vertexBuffersMemory[i], nullptr);
        if (objbuffers.indexBuffers[i]) vkDestroyBuffer(device, objbuffers.indexBuffers[i], nullptr);
        if (objbuffers.indexBuffersMemory[i]) vkFreeMemory(device, objbuffers.indexBuffersMemory[i], nullptr);
        objbuffers.vertexBuffers[i] = VK_NULL_HANDLE;
        objbuffers.vertexBuffersMemory[i] = VK_NULL_HANDLE;
        objbuffers.indexBuffers[i] = VK_NULL_HANDLE;
        objbuffers.indexBuffersMemory[i] = VK_NULL_HANDLE;
    }
    if (objbuffers.ObjectDataBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, objbuffers.ObjectDataBuffer, nullptr);
        objbuffers.ObjectDataBuffer = VK_NULL_HANDLE;
    }
    if (objbuffers.ObjectDataBufferMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, objbuffers.ObjectDataBufferMemory, nullptr);
        objbuffers.ObjectDataBufferMemory = VK_NULL_HANDLE;
    }
    objbuffers={};
}

/** @brief Grow only after the previous submission has completed. Keep the old allocation on failure. */
static void reserveBuffer(VkDevice device,VkPhysicalDevice physical,VkDeviceSize bytes,VkBufferUsageFlags usage,
                          VkBuffer& buffer,VkDeviceMemory& memory,VkDeviceSize& capacity,void** mapping=nullptr,VkMemoryPropertyFlags preferred=0){
    if(bytes<=capacity)return;
    const auto size=std::max<VkDeviceSize>(bytes,std::max<VkDeviceSize>(4096,capacity+capacity/2));
    VkBuffer next{};
    VkDeviceMemory allocation{};
    const auto flags=mapping?VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
                            :VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    if((!preferred||createBuffer(size,usage,flags|preferred,next,allocation,device,physical)!=BUFFOR_SUCES_PASS)&&
       createBuffer(size,usage,flags,next,allocation,device,physical)!=BUFFOR_SUCES_PASS)
        throw std::runtime_error("GPU buffer allocation failed");
    if(mapping){
        void* ptr=nullptr;
        if(vkMapMemory(device,allocation,0,size,0,&ptr)!=VK_SUCCESS){
            vkDestroyBuffer(device,next,nullptr);
            vkFreeMemory(device,allocation,nullptr);
            throw std::runtime_error("GPU buffer mapping failed");
        }
        if(*mapping)vkUnmapMemory(device,memory);
        *mapping=ptr;
    }
    if(buffer)vkDestroyBuffer(device,buffer,nullptr);
    if(memory)vkFreeMemory(device,memory,nullptr);
    buffer=next;memory=allocation;capacity=size;
}

void ObjectBuffers::reserveStaging(VkDevice device,VkPhysicalDevice physical,VkDeviceSize bytes){
    reserveBuffer(device,physical,bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,staging,stagingMemory,stagingCapacity,&stagingMap);
}

void ObjectBuffers::Flush(VkDevice device,VkPhysicalDevice physical,uint32_t frame,bool movement){
    if(frame>=FrameSlots)return;
    if(movement&&objectMap&&!objectData.empty()){
        if(previous.size()!=objectData.size())previous=objectData;
        std::memcpy(static_cast<char*>(objectMap)+objectStride*frame+previousOffset,previous.data(),sizeof(ObjectData)*previous.size());
        previous=objectData;
    }
    if(objectsPending[frame]&&objectMap&&!objectData.empty()){
        auto* region=static_cast<char*>(objectMap)+objectStride*frame;
        std::memcpy(region+objectDataOffset,objectData.data(),sizeof(ObjectData)*objectData.size());
        if(!bounds.empty())std::memcpy(region+boundsOffset,bounds.data(),sizeof(ObjectBounds)*bounds.size());
        if(!materials.empty())std::memcpy(region+materialOffset,materials.data(),sizeof(ObjectMaterial)*materials.size());
    }
    objectsPending[frame]=false;
    if(lodsPending[frame]&&objectMap&&!lods.empty())std::memcpy(static_cast<char*>(objectMap)+objectStride*frame+lodOffset,lods.data(),sizeof(MeshLod)*lods.size());
    lodsPending[frame]=false;
    if(!hudPending[frame])return;
    hudPending[frame]=false;
    hudIndexCounts[frame]=uint32_t(hudIndexData.size());
    if(hudIndexData.empty())return;
    reserveBuffer(device,physical,sizeof(Vertex_hud)*hudVertexData.size(),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        vertexBuffers[1+frame],vertexBuffersMemory[1+frame],hudVertexCapacity[frame],&hudVertices[frame]);
    reserveBuffer(device,physical,sizeof(uint16_t)*hudIndexData.size(),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        indexBuffers[1+frame],indexBuffersMemory[1+frame],hudIndexCapacity[frame],&hudIndices[frame]);
    std::memcpy(hudVertices[frame],hudVertexData.data(),sizeof(Vertex_hud)*hudVertexData.size());
    std::memcpy(hudIndices[frame],hudIndexData.data(),sizeof(uint16_t)*hudIndexData.size());
}

// Interface geometry is kept in memory and copied to the buffers of a frame when it begins.
// Nothing waits for the GPU here, except when a texture has to be replaced.
void uploadHudBuffers(BppEngine& engine, const BPP::HudDraw& hud, FVector2D screenSize) {
    using namespace BPP::Slate;
    auto& buffers = engine.objbuffers;
    RenderTargets targets;
    targets.frame=engine.frameCounter;
    targets.alpha=[](float u,float v,void* context){
        auto& atlas=static_cast<BppEngine*>(context)->hudFontAtlas;
        if(atlas.pixels.empty())return 0.f;
        size_t x=size_t(std::clamp(u,0.f,1.f)*(atlas.width-1));
        size_t y=size_t(std::clamp(v,0.f,1.f)*(atlas.height-1));
        return std::pow(atlas.pixels[y*atlas.width+x]/255.f,.78f);
    };
    targets.upload=[](const uint32_t* data,uint32_t w,uint32_t h,uint32_t id,void* context){
        return static_cast<BppEngine*>(context)->uploadHudTexture(data,w,h,id,true);
    };
    BuildHudGeometry(hud,screenSize,EngineTextRenderBridge,&engine,&targets);
    if(auto& icons=FIconAtlas::Get();icons.ConsumeUpload())
        engine.windowIcons=engine.uploadHudTexture(icons.Pixels(),FIconAtlas::Size,FIconAtlas::Size,engine.windowIcons,true);
    engine.nextHudRefresh=UINT64_MAX;
    std::vector<uint32_t> images;
    for(auto* layer:hud.slateLayers)
        for(auto& child:layer->nodes)if(auto* box=child.As<BPP::RetainerBox>()){
            if(box->TextureId!=UINT32_MAX)images.push_back(box->TextureId);
            if(box->LastFrame==UINT64_MAX)continue;
            const auto deadline=box->LastFrame+std::max(1u,box->PhaseCount);
            if(deadline>engine.frameCounter)engine.nextHudRefresh=std::min(engine.nextHudRefresh,deadline);
        }
    for(auto id:engine.retainedImages)if(std::find(images.begin(),images.end(),id)==images.end())engine.unloadTextureFromGPU(id);
    engine.retainedImages=std::move(images);
    const auto* vertices=reinterpret_cast<const Vertex_hud*>(GetVertexData());
    const auto* indices=reinterpret_cast<const uint16_t*>(GetIndexData());
    buffers.hudVertexData.assign(vertices,vertices+GetVertexDataSizeBytes()/sizeof(Vertex_hud));
    buffers.hudIndexData.assign(indices,indices+GetIndexCount());
    buffers.hudPending.fill(true);
    hudIndexCount=uint32_t(buffers.hudIndexData.size());
    engine.requestInterfaceTextures();
    ClearCpuBuffers();
}

void Object::AddCube(glm::vec3 position, float size) {
    if (size <= 0.0f) {
        throw std::invalid_argument("Cube size must be positive");
    }

    // Each face needs independent UVs: sharing 8 corners makes several faces
    // sample only a line of the texture. Keep the existing winding order.
    const std::array<glm::vec3, 8> corners{{
        {size,size,size}, {-size,size,size}, {-size,-size,size}, {size,-size,size},
        {size,size,-size}, {-size,size,-size}, {-size,-size,-size}, {size,-size,-size}
    }};
    const std::array<std::array<uint16_t,4>,6> faces{{
        {{0,1,2,3}}, {{4,7,6,5}}, {{1,5,6,2}}, {{0,3,7,4}}, {{0,4,5,1}}, {{3,2,6,7}}
    }};
    const std::array<glm::vec2,4> uv{{{1,0},{0,0},{0,1},{1,1}}};
    vertices.reserve(vertices.size()+24);
    indices.reserve(indices.size()+36);
    for (const auto& face : faces) {
        const auto start = static_cast<uint32_t>(vertices.size());
        const glm::vec3 normal = glm::normalize(glm::cross(corners[face[1]]-corners[face[0]],corners[face[2]]-corners[face[0]]));
        const auto pack=[](float v){return uint32_t(std::clamp((v*.5f+.5f)*1023.f,0.f,1023.f));};
        const uint32_t packed = pack(normal.x)|(pack(normal.y)<<10)|(pack(normal.z)<<20)|(3u<<30);
        for (size_t i=0; i<4; ++i) vertices.push_back({corners[face[i]], packed, PackHalf2x16Bits(uv[i])});
        for (const uint32_t i : {0u,1u,2u,0u,2u,3u}) indices.push_back(start+i);
    }
    // Keep the CPU-side offsets in sync with the actual vectors. createbuffers()
    // uses these values when it packs multiple objects into one GPU buffer.
    offsetofverites = static_cast<uint32_t>(vertices.size());
    offsetofindices = static_cast<uint32_t>(indices.size());
    infocommand.indexCount = offsetofindices;
    infocommand.instanceCount = 1;
    infocommand.firstIndex = 0;
    infocommand.vertexOffset = 0;
    infocommand.firstInstance = 0;

    data.position = position;
    data.scale = glm::vec3(1.0f);
    data.radius = size * 1.73205080757f;
}

std::shared_ptr<const FSharedMesh> MakeSharedMesh(std::vector<Vertex> vertices, std::vector<uint32_t> indices) {
    auto mesh = std::make_shared<FSharedMesh>();
    uint64_t hash = 0xCBF29CE484222325ull;
    const auto mix = [&](const void* data, size_t bytes) { const auto* p = static_cast<const uint8_t*>(data); for (size_t i = 0; i + 8 <= bytes; i += 8) { uint64_t v; std::memcpy(&v, p + i, 8); hash = (hash ^ v) * 0x9E3779B97F4A7C15ull; hash ^= hash >> 29; } for (size_t i = bytes & ~size_t(7); i < bytes; ++i) hash = (hash ^ p[i]) * 1099511628211ull; };
    const uint64_t sizes[2]{vertices.size(), indices.size()};
    mix(sizes, sizeof sizes);
    mix(vertices.data(), vertices.size() * sizeof(Vertex));
    mix(indices.data(), indices.size() * sizeof(uint32_t));
    mesh->vertices = std::move(vertices);
    mesh->indices = std::move(indices);
    mesh->key = hash;
    return mesh;
}
void FInstance::SetTurn(const glm::quat& q) {
    const auto n = glm::normalize(q);
    const auto pack = [](float v) { return uint32_t(uint16_t(int16_t(std::lround(glm::clamp(v, -1.f, 1.f) * 32767)))); };
    turn[0] = pack(n.x) | pack(n.y) << 16;
    turn[1] = pack(n.z) | pack(n.w) << 16;
}

void createbuffers(
    VkDevice device,
    VkPhysicalDevice pshydevice,
    std::vector<Object>& objects,
    const BPP::HudDraw& hud,
    ObjectBuffers& objbuffers,
    uint32_t objectscount,
    FVector2D screenSize,
    VkCommandPool transferCommandPool,
    VkQueue transferQueue,
    BppEngine& engine)
{


    std::vector<ObjectData> dataToUpload;

    if (objectscount > objects.size()) {
        LOG_ERR("objectscount exceeds the CPU object array; clamping it");
        objectscount = static_cast<uint32_t>(objects.size());
        engine.objectscount = objectscount;
    }

    dataToUpload.reserve(objectscount);
    // Equal meshes are uploaded once. Each one brings its levels of detail.
    const auto meshes=engine.meshLibrary.Prepare(objects,objectscount,false);
    auto& arena=engine.geometry;
    auto& b=objbuffers;
    using FPlaces=std::unordered_map<const BPP::Mesh::Cooked*,BppEngine::FUploadedMesh>;
    FPlaces next;
    std::vector<const BPP::Mesh::Cooked*> uploads;
    // Meshes that are in the buffer already stay there. New ones are added at the end as long as there is room.
    const auto place=[&](bool everything){
        next.clear();uploads.clear();
        worldVertexCount=worldIndexCount=0;
        if(everything)arena={};
        uint32_t vertex=arena.vertices,index=arena.indices;
        for(uint32_t i=0;i<objectscount;++i){
            const auto* mesh=meshes[i].get();
            const auto [entry,isNew]=next.try_emplace(mesh);
            if(!isNew)continue;
            const auto known=arena.meshes.find(mesh);
            if(known!=arena.meshes.end())entry->second=known->second;
            else{
                auto packed=std::make_shared<BPP::Mesh::FPackedIndices>(BPP::Mesh::PackIndices(*mesh));
                const auto words=uint32_t(packed->words.size());
                entry->second={meshes[i],vertex,index,std::move(packed),words};
                uploads.push_back(mesh);
                vertex+=uint32_t(mesh->vertices.size());
                index+=words;
            }
            worldVertexCount+=uint32_t(mesh->vertices.size());
            worldIndexCount+=uint32_t(mesh->indices.size());
        }
        return std::make_pair(vertex,index);
    };
    // Objects with bones have vertices of their own behind all meshes. A compute shader fills them for every picture.
    uint32_t skinned=0;
    for(uint32_t i=0;i<objectscount;++i)if(objects[i].skin)skinned+=uint32_t(meshes[i]->vertices.size());
    // Instances follow them. Each one is as large as two vertices and begins at an even one.
    uint32_t copies=0;
    for(uint32_t i=0;i<objectscount;++i)if(objects[i].instances)copies+=uint32_t(objects[i].instances->instances.size());
    const uint32_t bones=skinned;
    if(copies)skinned+=copies*2+1;
    engine.skinning.Begin();
    auto end=place(false);
    const bool fits=sizeof(Vertex)*VkDeviceSize(end.first+skinned)<=b.vertexCapacity&&sizeof(uint16_t)*VkDeviceSize(end.second)<=b.indexCapacity;
    // Too many holes: everything is packed again.
    if(!fits||end.first>2*worldVertexCount+65536)end=place(true);
    const auto start=std::make_pair(arena.vertices,arena.indices);
    arena.meshes.swap(next);
    arena.vertices=end.first;arena.indices=end.second;
    auto& lods=b.lods;
    lods.clear();b.lodSettings.clear();b.meshes=meshes;
    b.lodGlobals=BPP::Mesh::LodGlobals();
    lods.reserve(size_t(objectscount)*MaxMeshLods);
    b.places.clear();b.materials.clear();b.textureDensity.clear();b.bounds.clear();b.fullTriangles=0;b.wideIndices=false;
    uint32_t region=end.first;
    const uint32_t firstCopy=(end.first+bones+1)/2;
    uint32_t nextCopy=firstCopy;
    b.groups.assign(objectscount,{0,0});
    for (uint32_t i = 0; i < objectscount; ++i) {
        Object& object = objects[i];
        const auto* mesh=meshes[i].get();
        const auto& at=arena.meshes[mesh];
        const uint32_t vertices=object.skin?region:at.vertex;
        if(object.skin){
            engine.skinning.Add(device,pshydevice,{i,at.vertex,region,uint32_t(mesh->vertices.size()),0,UINT32_MAX,object.skin,{}},meshes[i],object.vertices);
            region+=uint32_t(mesh->vertices.size());
        }
        object.infocommand.indexCount = mesh->lods[0].indexCount;
        object.infocommand.instanceCount = 1;
        object.infocommand.vertexOffset = vertices;
        object.infocommand.firstIndex = at.index;
        for(auto lod:at.packed->lods){
            const bool wide=lod.indexCount&WideIndices;
            b.wideIndices|=wide;
            lod.firstIndex+=wide?at.index/2:at.index;lod.vertexOffset+=vertices;lods.push_back(lod);
        }
        b.places.push_back({vertices,at.index,uint32_t(mesh->vertices.size()),at.words,object.editing});
        b.textureDensity.push_back(mesh->textureDensity);
        b.lodSettings.push_back(object.lod);
        const auto rule=BPP::Mesh::MakeLodTable(*mesh,BPP::Mesh::ResolveLodSettings(object.lod),&lods[size_t(i)*MaxMeshLods]);
        // Own distances of the person stay as they are.
        if(object.skin&&object.lod.distance[0]<=0)SkinLevels(&lods[size_t(i)*MaxMeshLods],mesh->lodCount,mesh->low,mesh->high);
        b.bounds.push_back({mesh->low,mesh->turnsToCamera?1u:0u,mesh->high,rule});
        uint32_t number=1;
        if(object.instances){
            number=uint32_t(object.instances->instances.size());
            b.groups[i]={nextCopy,number};
            nextCopy+=number;
            b.bounds.back()={object.instances->low,number<<1,object.instances->high,rule};
        }
        b.fullTriangles+=uint64_t(mesh->lods[0].indexCount/3)*number;
        dataToUpload.push_back(object.data);
        b.materials.push_back(object.material);
    }

    const VkDeviceSize vb=sizeof(Vertex)*VkDeviceSize(end.first-start.first);
    const VkDeviceSize ib=sizeof(uint16_t)*VkDeviceSize(end.second-start.second);
    if(vb||ib||skinned){
        if(vb||ib)b.reserveStaging(device,pshydevice,vb+ib);
        reserveBuffer(device,pshydevice,sizeof(Vertex)*VkDeviceSize(end.first+skinned),VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
            b.vertexBuffers[0],b.vertexBuffersMemory[0],b.vertexCapacity);
        reserveBuffer(device,pshydevice,sizeof(uint16_t)*VkDeviceSize(end.second),VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            b.indexBuffers[0],b.indexBuffersMemory[0],b.indexCapacity);
        auto* dst=static_cast<char*>(b.stagingMap);
        for(const auto* mesh:uploads){
            auto& at=arena.meshes[mesh];
            if(!mesh->vertices.empty())std::memcpy(dst+sizeof(Vertex)*(at.vertex-start.first),mesh->vertices.data(),sizeof(Vertex)*mesh->vertices.size());
            if(at.words)std::memcpy(dst+vb+sizeof(uint16_t)*(at.index-start.second),at.packed->words.data(),sizeof(uint16_t)*at.words);
            at.packed->words={};
        }
        if(vb||ib)engine.submitGeometry(vb,ib,sizeof(Vertex)*VkDeviceSize(start.first),sizeof(uint16_t)*VkDeviceSize(start.second));
        if(copies){
            b.reserveStaging(device,pshydevice,sizeof(FInstance)*VkDeviceSize(copies));
            auto* to=static_cast<FInstance*>(b.stagingMap);
            for(uint32_t i=0;i<objectscount;++i)if(objects[i].instances){const auto& all=objects[i].instances->instances;std::memcpy(static_cast<void*>(to),all.data(),sizeof(FInstance)*all.size());to+=all.size();}
            engine.submitGeometry(sizeof(FInstance)*VkDeviceSize(copies),0,sizeof(FInstance)*VkDeviceSize(firstCopy),0);
        }
    }
    engine.skinning.Upload(device,pshydevice);
    uploadHudBuffers(engine, hud, screenSize);

    engine.markTranslucent(dataToUpload);
    objbuffers.objectData=dataToUpload;
    for(size_t i=0;i<objectscount;++i)objbuffers.MarkInstances(i);
    objbuffers.objectsPending.fill(false);
    objbuffers.lodsPending.fill(false);
    if (objectscount == 0) {
        objbuffers.objectDataOffset = objbuffers.objectStride = objbuffers.lodOffset = 0;
        return;
    }

    // The editor updates object transforms frequently. Keep this small shared
    // SSBO allocation host-visible so edits do not stage or submit copies.
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(pshydevice, &props);
    const VkDeviceSize alignment = (std::max)(VkDeviceSize(16), props.limits.minStorageBufferOffsetAlignment);
    const auto align=[&](VkDeviceSize bytes){return (bytes+alignment-1)&~(alignment-1);};
    objbuffers.objectDataOffset = 0;
    VkDeviceSize dataSize = sizeof(ObjectData) * objectscount;
    objbuffers.boundsOffset = align(dataSize);
    objbuffers.materialOffset = align(objbuffers.boundsOffset + sizeof(ObjectBounds) * objectscount);
    objbuffers.lodOffset = align(objbuffers.materialOffset + sizeof(ObjectMaterial) * objectscount);
    objbuffers.previousOffset = align(objbuffers.lodOffset + sizeof(MeshLod) * lods.size());
    objbuffers.objectStride = align(objbuffers.previousOffset + sizeof(ObjectData) * objectscount);
    objbuffers.previous.clear();
    VkDeviceSize bufferSize = objbuffers.objectStride * ObjectBuffers::FrameSlots;
    // Most cards have some memory that is fast for the GPU and visible to the CPU.
    reserveBuffer(device,pshydevice,bufferSize,VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        b.ObjectDataBuffer,b.ObjectDataBufferMemory,b.objectCapacity,&b.objectMap,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    auto* data=static_cast<char*>(b.objectMap);
    for(uint32_t frame=0;frame<ObjectBuffers::FrameSlots;++frame){
        std::memcpy(data+b.objectStride*frame,b.objectData.data(),static_cast<size_t>(dataSize));
        std::memcpy(data+b.objectStride*frame+b.boundsOffset,b.bounds.data(),sizeof(ObjectBounds)*b.bounds.size());
        std::memcpy(data+b.objectStride*frame+b.materialOffset,b.materials.data(),sizeof(ObjectMaterial)*b.materials.size());
        std::memcpy(data+b.objectStride*frame+b.lodOffset,lods.data(),sizeof(MeshLod)*lods.size());
    }

    b.stateOffset=align(sizeof(DrawIndexedIndirectCommand)*ObjectBuffers::Groups*VkDeviceSize(objectscount));
    reserveBuffer(device,pshydevice,b.stateOffset+sizeof(uint32_t)*VkDeviceSize(objectscount),
        VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        b.drawBuffer,b.drawMemory,b.drawCapacity);
    b.stateChanged=true;
    if(!b.statsMap){
        reserveBuffer(device,pshydevice,ObjectBuffers::StatsStride*ObjectBuffers::FrameSlots,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            b.statsBuffer,b.statsMemory,b.statsCapacity,&b.statsMap,VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        std::memset(b.statsMap,0,size_t(ObjectBuffers::StatsStride*ObjectBuffers::FrameSlots));
    }
}
