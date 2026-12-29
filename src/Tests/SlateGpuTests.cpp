#include "Engine/Engine.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <cassert>
#include <iostream>

/** @brief Exercise mapped storage reuse, growth and empty scenes on a Vulkan device. */
int main(){
    Nwxinit();
    BppEngine engine{};
    engine.window=NwxCreateWindow(960,600,L"Slate buffer test");
    assert(engine.window);
    BPP::SceneEditor::Scene scene;
    scene.Initialize(UINT32_MAX);
    engine.objectscount=uint32_t(scene.objects.size());
    assert(BPP::InitHud("Engine/assets/hud/hud.hud")==BPP::HResult::SUCES);
    auto source=BPP::CreateWidget("MainHud");
    assert(source&&source->IsA("UserWidget"));
    source->AddToViewport();
    auto& hud=BPP::Viewport::Get().Draw();
    engine.initEngine(scene.objects,hud);
    auto& b=engine.objbuffers;
    const auto flush=[&]{for(uint32_t i=0;i<ObjectBuffers::FrameSlots;++i)b.Flush(engine.device,engine.phyDevice,i);};
    flush();
    // Scroll bars appear after the first layout, so buffers are compared from the second one on.
    engine.updateHud(hud);
    flush();
    assert(b.stagingMap&&b.objectMap);
    for(uint32_t i=0;i<ObjectBuffers::FrameSlots;++i)assert(b.hudVertices[i]&&b.hudIndices[i]&&b.hudIndexCounts[i]);
    const auto upload=b.staging;
    const auto vertex=b.vertexBuffers[0],index=b.indexBuffers[0],objects=b.ObjectDataBuffer;
    const auto mapped=b.hudVertices;
    engine.updateHud(hud);
    engine.updateObjects(scene.objects);
    // A change reaches every frame, but only when that frame begins.
    scene.objects[0].data.position.x+=5;
    engine.updateObjects(scene.objects);
    const auto position=[&](uint32_t frame){return reinterpret_cast<const ObjectData*>(static_cast<const char*>(b.objectMap)+b.objectStride*frame+b.objectDataOffset)->position.x;};
    b.Flush(engine.device,engine.phyDevice,1);
    assert(position(1)==scene.objects[0].data.position.x&&position(0)!=position(1));
    flush();
    assert(position(0)==position(1)&&position(2)==position(1));
    // Equal meshes share vertices.
    const auto vertices=worldVertexCount;
    auto copies=scene.objects;
    copies.push_back(copies.front());
    engine.rebuildScene(copies,hud);
    assert(worldVertexCount==vertices);
    std::vector<Object> empty;
    engine.rebuildScene(empty,hud);
    engine.rebuildScene(scene.objects,hud);
    flush();
    assert(upload==b.staging&&mapped==b.hudVertices);
    assert(vertex==b.vertexBuffers[0]&&index==b.indexBuffers[0]&&objects==b.ObjectDataBuffer);
    const auto larger=b.stagingCapacity+4;
    b.reserveStaging(engine.device,engine.phyDevice,larger);
    assert(b.stagingCapacity>=larger&&b.stagingMap&&b.staging!=upload);
    engine.rebuildScene(scene.objects,hud);
    source->RemoveFromParent();
    vkDeviceWaitIdle(engine.device);
    engine.cleanup();
    assert(!b.stagingMap&&!b.objectMap&&!b.hudVertices[0]&&!b.hudIndices[0]);
    NwxDestroy();
    std::cout<<"Slate and mesh buffer reuse, growth and shutdown verified.\n";
}