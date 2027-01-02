// The loop of the program: input, physics, interface and drawing. The editor and the finished game use the same one.
#define VK_USE_PLATFORM_WIN32_KHR
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Runtime/FrameLoop.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Core/Project.hpp"
#include "Gameplay/AI.hpp"
#include "Gameplay/WorldPartition.hpp"
#include "SceneEditor/Bodies.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/FileWatcher.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Core/Systems/Timers.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Engine/Assets/Assets.hpp"
#include "PWidget/Pannels.hpp"
#include "Slate/Notifications.hpp"
#include "Core/MessageBus.hpp"
#include "Engine/Renderer/VulkanErrors.hpp"
#include "Runtime/CrashReport.hpp"
#include <shellapi.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>
#include <thread>
#include <utility>
using namespace BPP::SceneEditor;

namespace {
constexpr uint32_t kFramesInFlight = 3;
TConsoleVariable<float> CVarLodPixels("r.LodPixels", 1.f, "Largest visible error of simplified meshes in pixels. 0 always draws the full mesh", ConsoleSave, 0, 64);
TConsoleVariable<float> CVarMinPixels("r.MinPixels", .5f, "Objects smaller than this are not drawn", ConsoleSave, 0, 64);
TConsoleVariable<float> CVarTimeScale("p.TimeScale", 1.f, "Speed of physics and scripts", ConsoleNone, 0, 8);
TConsoleVariable<bool> CVarHotReload("app.HotReload", true, "Reload the interface and shaders when their files change", ConsoleSave);
TConsoleVariable<int> CVarInactiveFps("app.InactiveFps", 0, "Frames per second while another program is in front. A running game keeps at least 10. 0 is no limit", ConsoleSave, 0, 240);
TConsoleVariable<bool> CVarDrawOnlyChanges("app.DrawOnlyChanges", false, "Draw a new frame only when something changed. Nothing is saved while the game runs", ConsoleSave);

/** @brief Optional pauses of the main loop. Input ends every pause at once. */
class FrameSaver {
public:
    /** @brief Wait before a frame while another program is in front. */
    void WaitInBackground(bool playing) {
        const auto now=std::chrono::steady_clock::now();
        const int limit=*CVarInactiveFps?std::max(*CVarInactiveFps,playing?10:1):0;
        const auto left=last+std::chrono::microseconds(limit?1000000/limit:0)-now;
        if(limit&&left>left.zero()&&!InFront())Pause(DWORD(std::chrono::duration_cast<std::chrono::milliseconds>(left).count()));
        last=std::chrono::steady_clock::now();
    }
    /** @brief True when nothing changed since the last frame. It has waited a moment then. */
    bool Rest(BppEngine& engine,const BPP::SceneEditor::Scene& scene,const FFrameHost& ui,bool pending) {
        if(!*CVarDrawOnlyChanges)return false;
        View view;
        // The bytes between the members must be equal as well.
        std::memset(static_cast<void*>(&view),0,sizeof view);
        view.camera=scene.Projection(float(engine.editorViewport.extent.width)/float(std::max(1u,engine.editorViewport.extent.height)))*scene.View();
        view.textures=engine.textures.Stats().ResidentBytes;
        view.mode=ui.ViewMode();
        view.preview=scene.preview;
        LASTINPUTINFO input{sizeof input,0};
        if(InFront()&&GetLastInputInfo(&input))view.input=input.dwTime;
        const bool changed=std::memcmp(&view,&seen,sizeof view)!=0;
        std::memcpy(static_cast<void*>(&seen),&view,sizeof view);
        // Pages with an own frame rate count frames. Textures, levels of detail and hidden objects need some frames to settle.
        const bool moving=scene.posesMoved||engine.isCompilingMaterials()||(engine.objbuffers.graphs||engine.preview.active)&&FMaterialLibrary::Get().IsAnimated();
        if(pending||changed||moving||scene.playing||ui.game.IsRunning()||engine.nextHudRefresh!=UINT64_MAX)left=16;
        if(left>0){--left;return false;}
        Pause(8);
        return true;
    }
private:
    struct View {glm::mat4 camera;uint64_t textures;int mode,preview;DWORD input;};
    View seen{};
    int left=16;
    std::chrono::steady_clock::time_point last{};
    static void Pause(DWORD milliseconds){MsgWaitForMultipleObjects(0,nullptr,FALSE,milliseconds,QS_ALLINPUT);}
    /** Windows of this program count, for example the console. */
    static bool InFront(){DWORD process=0;GetWindowThreadProcessId(GetForegroundWindow(),&process);return process==GetCurrentProcessId();}
};

void updateUniformBuffer(uint32_t frame, BppEngine& engine, const BPP::SceneEditor::Scene& scene, const FFrameHost& ui, CullingView& culling, float seconds) {
    auto& planes = culling.planes;
    UniformBufferObject ubo{};
    ubo.view = scene.View();
    ubo.sceneInfo.y=scene.preview;
    ubo.sceneInfo.w=ui.ViewMode();
    ubo.shading=ui.Shading();
    // A new camera appears at the point of view. From inside, its icon would cover everything.
    if(scene.preview<0)for(size_t i=0;i<scene.components.size();++i){
        const auto& data=scene.objects[i].data;
        if(scene.components[i].kind==BPP::SceneEditor::Primitive::Camera&&glm::length(data.position-scene.camera.Position())<data.radius*1.2f)ubo.sceneInfo.z=int(i)+1;
    }
    scene.CollectLights(glm::vec3(glm::inverse(ubo.view)[3]),engine.lamps,engine.probes,engine.post);
    const auto& e=scene.environment;
    engine.skyPicture=e.picture.empty()?UINT32_MAX:FAssets::Get().Texture(e.picture);
    engine.skyTurn=e.pictureTurn;
    engine.frameSeconds=seconds;
    ubo.sunDirection=glm::vec4(e.ToSun(),e.sunPower);
    ubo.sunColor=glm::vec4(e.sunColor,e.sunAlways?0.f:1.f);
    ubo.skyTop=glm::vec4(e.skyTop,e.sky||engine.skyPicture!=UINT32_MAX?1.f:0.f);
    ubo.skyHorizon=glm::vec4(e.horizon,e.sunSize);
    ubo.skyGround=glm::vec4(e.ground,0);
    ubo.fogColor=glm::vec4(e.fogColor,e.fog);
    ubo.fogShape={e.fogHeight,e.fogFalloff,e.sky&&e.fogFromSky?1.f:0.f,0};
    const auto viewport=engine.editorViewport.extent;
    ubo.proj=scene.Projection(float(viewport.width)/float(viewport.height));
    culling.lodPixels=*CVarLodPixels;culling.minPixels=*CVarMinPixels;
    culling.pixelsPerUnit=std::abs(ubo.proj[1][1])*float(viewport.height)*.5f;
    culling.camera=glm::vec4(glm::vec3(glm::inverse(ubo.view)[3]),ubo.proj[3][3]<.5f?1.f:0.f);
    engine.setFrameUniforms(frame, ubo);

    const glm::mat4 m = ubo.proj * ubo.view;

    // Extract the matrix rows used by the Vulkan frustum-plane equations.
    const glm::vec4 row0 = glm::row(m, 0);
    const glm::vec4 row1 = glm::row(m, 1);
    const glm::vec4 row2 = glm::row(m, 2);
    const glm::vec4 row3 = glm::row(m, 3);

    // Vulkan clip space uses a depth range of 0 to 1, so its near-plane
    // equation differs from the OpenGL-style -1 to 1 depth-range formula.
    planes[0] = row3 + row0; // Left
    planes[1] = row3 - row0; // Right
    planes[2] = row3 + row1; // Bottom
    planes[3] = row3 - row1; // Top
    planes[4] = row2;        // Near plane for Vulkan's 0-to-1 depth range.
    planes[5] = row3 - row2; // Far plane for Vulkan's 0-to-1 depth range.

    // Normalize each plane so distance tests use world-space distances.
    for (auto& p : planes) {
        p /= glm::length(glm::vec3(p));
    }
}

}

void RunFrames(BppEngine& engine, BPP::HudDraw& hud, BPP::SceneEditor::Scene& scene, FFrameHost& ui, bool smokeTest) {
    const FScriptWatch watch;
    bool shadersChanged=false,hudChanged=false;
    const auto hudFile=[&](const std::string& path){hudChanged|=path.size()>4&&path.compare(path.size()-4,4,".hud")==0;};
    FFileWatcher hudFiles("Engine/assets/hud",hudFile,false),projectFiles(FProject::Get().Content(),hudFile);
    FFileWatcher shaderFiles("src/shaders",[&](const std::string&){shadersChanged=true;});
    int presented=0;
    uint64_t revision=0;
    uint32_t frame = 0;
    engine.flags.Bind(Event::WindowClose);
    engine.flags.Bind(Event::WindowResize);
    engine.flags.Bind(Event::WindowSize);
    engine.flags.Bind(Event::WindowExitResize);
    ui.Resize();
    std::vector<VkFence> imageFences(engine.swapChainImages.size(), VK_NULL_HANDLE);
    FrameSaver saver;
    float accumulator=0;
    auto previousTick=std::chrono::steady_clock::now();
    const auto ends = [&] {
        if (engine.flags != Event::WindowClose && !windowshuldclose) return false;
        if (smokeTest || ui.MayClose()) return true;
        engine.flags.Clear(Event::WindowClose);
        windowshuldclose = 0;
        return false;
    };
    while (!ends()) {
        FProfiler::Get().BeginFrame();
        NwxPollEvents();
        GlobalMessages().Flush();
        if (ends()) break;
        if (minimalized) { Sleep(16); continue; }
        if (engine.flags == Event::WindowResize || engine.flags == Event::WindowSize || engine.flags == Event::WindowExitResize) {
            uint32_t width{}, height{}; GetWindowSize(engine.window, &width, &height);
            if (!width || !height) { Sleep(16); continue; }
            vkDeviceWaitIdle(engine.device);
            engine.recswapchain();
            imageFences.assign(engine.swapChainImages.size(), VK_NULL_HANDLE);
            engine.flags.Clear(Event::WindowResize);
            engine.flags.Clear(Event::WindowSize);
            engine.flags.Clear(Event::WindowExitResize);
            ui.Resize();
            ui.dirty = true;
        }
        if(!smokeTest)saver.WaitInBackground(scene.playing);
        auto now=std::chrono::steady_clock::now();
        const float real=std::min(std::chrono::duration<float>(now-previousTick).count(),.1f);
        previousTick=now;
        if(ui.TickWidgets(real))ui.dirty=true;
        FTimerManager::Get().Tick(real);
        FTaskGraph::PumpMainThread();
        hudFiles.Poll();
        projectFiles.Poll();
        shaderFiles.Poll();
        if(shadersChanged){
            shadersChanged=false;
            if(*CVarHotReload){
                if(engine.reloadShaders())BPP::Slate::FNotificationManager::Get().Add("Shaders reloaded",BPP::Slate::ENotification::Success);
                else BPP::Slate::FNotificationManager::Get().Add("A shader has an error. See latest.log",BPP::Slate::ENotification::Error);
            }
        }
        if(hudChanged){
            hudChanged=false;
            // Saved in HudEditor: show the new interface and keep the scene. A damaged file changes nothing.
            if(*CVarHotReload&&!smokeTest){
                ui.ReloadInterface();
            }
        }
        ++engine.frameCounter;
        auto& viewport=BPP::Viewport::Get();
        if(revision!=viewport.Revision||engine.frameCounter>=engine.nextHudRefresh){
            revision=viewport.Revision;ui.dirty=true;
        }
        auto& game=ui.game;
        game.Tick(real**CVarTimeScale,ui.GameHasKeys());
        const float dt=real**CVarTimeScale*game.Dilation();
        if(scene.playing && scene.mode==BPP::SceneEditor::Transform::None){
            BPP_PROFILE_SCOPE("Physics");
            accumulator+=dt;
            const float step=UWorld::PhysicsStep();
            while(accumulator>=step){
                game.BeforeStep(step);
                scene.Step(step);
                game.AfterStep();
                accumulator-=step;
            }
        }else accumulator=0;
        // During a game the actors carry their children.
        if(!game.IsRunning())scene.UpdateHierarchy();
        {
            const float aspect=float(std::max(1u,engine.editorViewport.extent.width))/float(std::max(1u,engine.editorViewport.extent.height));
            BPP::SceneEditor::Scene::FAnimationView view;
            const auto toWorld=glm::inverse(scene.View());
            view.camera=glm::vec3(toWorld[3]);
            view.projection=scene.Projection(aspect)*scene.View();
            view.known=true;
            scene.UpdateAnimations(scene.playing?dt:real,view);
            if(game.IsRunning())game.AfterAnimations();
        }
        if(FProfiler::Get().IsEnabled()){
            auto& profiler=FProfiler::Get();
            profiler.SetCounter("Characters",scene.animationStats.characters);
            profiler.SetCounter("Characters moved in this frame",scene.animationStats.updated);
            const auto& drawn=engine.sceneStats;
            for(int pass=0;pass<FGpuProfiler::Count;++pass)profiler.SetCounter(FGpuProfiler::Name(FGpuProfiler::Pass(pass)),engine.gpuProfiler.Milliseconds(FGpuProfiler::Pass(pass)));
            profiler.SetCounter("Visible objects",drawn.visible);
            profiler.SetCounter("All objects",drawn.objects);
            profiler.SetCounter("Triangles",double(drawn.triangles));
            profiler.SetCounter("Triangles without LOD and culling",double(drawn.fullTriangles));
            profiler.SetCounter("Objects hidden by others",drawn.hidden);
            const auto& textures=engine.textures.Stats();
            profiler.SetCounter("Texture memory (MB)",double(textures.ResidentBytes)/(1<<20));
            profiler.SetCounter("Textures in all sizes (MB)",double(textures.FullBytes)/(1<<20));
            const auto& physics=scene.world.Stats();
            profiler.SetCounter("Awake bodies",physics.awake);
            profiler.SetCounter("Contacts",physics.contacts);
        }
        // Parts of landscapes and their plants.
        bool valuesChanged=false;
        switch(scene.UpdateExtras(engine.extras)){
            case BPP::SceneEditor::Scene::EExtras::Meshes:scene.geometryDirty=true;break;
            case BPP::SceneEditor::Scene::EExtras::Values:valuesChanged=true;break;
            default:break;
        }
        // Levels of detail of large meshes are prepared in the background and appear when they are ready.
        if(engine.meshesReady())scene.geometryDirty=true;
        if(scene.movedMesh>=0){
            const auto moved=size_t(std::exchange(scene.movedMesh,-1));
            if(!scene.geometryDirty&&(moved>=scene.objects.size()||!engine.updateMesh(uint32_t(moved),scene.objects[moved].vertices)))scene.geometryDirty=true;
        }
        for(const int moved:std::exchange(scene.softMeshes,{}))
            if(!scene.geometryDirty&&(size_t(moved)>=scene.objects.size()||!engine.updateMesh(uint32_t(moved),scene.objects[size_t(moved)].vertices)))scene.geometryDirty=true;
        // Other distances for levels of detail need no new meshes.
        const bool lodChanged=std::exchange(scene.lodDirty,false);
        if(lodChanged&&!scene.geometryDirty&&!engine.updateLodSettings(scene.objects))scene.geometryDirty=true;
        // Skipped frames are not counted, because the graphics card has not finished anything in them.
        if(valuesChanged&&!scene.geometryDirty)engine.updateExtras();
        if(!smokeTest&&saver.Rest(engine,scene,ui,lodChanged||valuesChanged||scene.LandscapesBusy()||scene.geometryDirty||scene.dataDirty||ui.dirty)){--engine.frameCounter;continue;}
        // Camera meshes are editor helpers. Cull them from both color and shadow passes,
        // including cameras spawned during play, without clearing the active view target.
        if (!game.EditorView && scene.HasPlayState() && (scene.geometryDirty || scene.dataDirty)) {
            for (size_t i = 0; i < scene.components.size(); ++i) {
                if (scene.components[i].kind != BPP::SceneEditor::Primitive::Camera) continue;
                auto& data = scene.objects[i].data;
                data.radius = -std::abs(data.radius);
                data.selected = 0;
            }
        }
        if (scene.geometryDirty) {
            BPP_PROFILE_SCOPE("Rebuild scene");
            ui.Refresh(); engine.rebuildScene(scene.objects,hud);
            scene.SendPoses(engine,true);
            scene.geometryDirty=scene.dataDirty=ui.dirty=false;
        } else {
            if(scene.dataDirty){engine.updateObjects(scene.objects);scene.dataDirty=false;ui.dirty=true;}
            if(ui.dirty){BPP_PROFILE_SCOPE("Build interface");ui.Refresh();engine.updateHud(hud);ui.dirty=false;}
        }
        scene.SendPoses(engine,false);
        {BPP_PROFILE_SCOPE("Wait for GPU");CheckVulkan(vkWaitForFences(engine.device, 1, &engine.inFlightFences[frame], VK_TRUE, UINT64_MAX),"The last frame could not be finished");}
        uint32_t imageIndex{};
        const VkResult acquired = vkAcquireNextImageKHR(engine.device, engine.swapChain, UINT64_MAX,
            engine.imageAvailableSemaphores[frame], VK_NULL_HANDLE, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {engine.flags.Set(Event::WindowResize); continue; }
        CheckVulkan(acquired, "The next frame could not begin");
        if (imageFences[imageIndex] != VK_NULL_HANDLE)
            CheckVulkan(vkWaitForFences(engine.device, 1, &imageFences[imageIndex], VK_TRUE, UINT64_MAX), "An earlier frame could not be finished");
        imageFences[imageIndex] = engine.inFlightFences[frame];
        vkResetFences(engine.device, 1, &engine.inFlightFences[frame]);
        
        ui.UpdateOverlay();
        BPP_PROFILE_SCOPE("Record and submit");
        CullingView culling;
        updateUniformBuffer(frame, engine, scene, ui, culling, real);

        // Record the graphics commands for the acquired swapchain image this frame.
        VkCommandBuffer gfxCmd = engine.commandBuffers[imageIndex];
        vkResetCommandBuffer(gfxCmd, 0);
        engine.recordCommandBuffer(gfxCmd, imageIndex, frame);

        const VkCommandBuffer commands[] = { engine.recordCulling(frame, culling), gfxCmd };
        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1; 
        submit.pWaitSemaphores = &engine.imageAvailableSemaphores[frame]; 
        submit.pWaitDstStageMask = &stage;
        submit.commandBufferCount = 2; 
        submit.pCommandBuffers = commands;
        submit.signalSemaphoreCount = 1; 
        submit.pSignalSemaphores = &engine.renderFinishedSemaphores[imageIndex];
        
        CheckVulkan(vkQueueSubmit(engine.graphicsQueue, 1, &submit, engine.inFlightFences[frame]), "The frame could not be drawn");

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1; 
        present.pWaitSemaphores = &engine.renderFinishedSemaphores[imageIndex];
        present.swapchainCount = 1; 
        present.pSwapchains = &engine.swapChain; 
        present.pImageIndices = &imageIndex;
        
        const VkResult shown = vkQueuePresentKHR(engine.presentQueue, &present);
        if (shown == VK_ERROR_OUT_OF_DATE_KHR || shown == VK_SUBOPTIMAL_KHR) engine.flags.Set(Event::WindowResize);
        else CheckVulkan(shown, "The frame could not be shown");
        
        if(shown==VK_SUCCESS||shown==VK_SUBOPTIMAL_KHR){
            ui.FramePresented();
            if(smokeTest&&!ui.TestFrame(++presented))break;
        }
        frame = (frame + 1) % kFramesInFlight;

    }
    vkDeviceWaitIdle(engine.device);
}

void FFrameHost::UpdateOverlay() {
    auto& overlay = engine.overlay;
    const auto* world = game.World();
    tools.clear();
    ToolShapes(tools);
    const bool moved = tools.size() != shownTools.size() || (!tools.empty() && std::memcmp(tools.data(), shownTools.data(), tools.size() * sizeof(OverlayShape)));
    if (moved) shownTools = tools;
    if (!world && !physicsView && tools.empty()) { overlay.Clear(); return; }
    // Lines and boxes drawn by scripts for tests.
    if (physicsView || moved || (!world && overlay.shapes.empty())) {
        overlay.shapes.clear();
        if (world) world->CollectShapes(overlay.shapes);
        if (physicsView & (ShowNavigation | ShowPaths | ShowSenses)) {
            if (auto* ai = world ? UAISystem::Get() : nullptr) { ai->GetMesh(); ai->DebugShapes(physicsView, overlay.shapes); }
            // Without a game nobody else keeps the mesh up to date.
            else if (physicsView & ShowNavigation) scene.UpdateNavigation(1.f / 60);
        }
        if (physicsView & ShowCells && world) if (const auto* cells = UWorldPartition::Get()) cells->DebugShapes(overlay.shapes);
        if (physicsView) scene.PhysicsShapes(physicsView, overlay.shapes);
        overlay.shapes.insert(overlay.shapes.end(), tools.begin(), tools.end());
        overlay.Changed();
        shapeRevision = world && !physicsView ? world->ShapeRevision() : 0;
    } else if (!world) {
        // Nothing has changed.
    } else if (shapeRevision != world->ShapeRevision()) {
        shapeRevision = world->ShapeRevision();
        overlay.shapes.clear();
        world->CollectShapes(overlay.shapes);
        overlay.shapes.insert(overlay.shapes.end(), tools.begin(), tools.end());
        overlay.Changed();
    }
    const auto size = engine.editorViewport.extent;
    auto closer = glm::mat4(1);
    closer[2][2] = 1 - 2e-4f;
    overlay.matrix = closer * scene.Projection(float(std::max(1u, size.width)) / float(std::max(1u, size.height))) * scene.View();
    overlay.hidden = .25f;
}
void FFrameHost::FramePresented() {
    if (look.FrameLimit > 0) std::this_thread::sleep_until(presented + std::chrono::microseconds(1000000 / look.FrameLimit));
    presented = std::chrono::steady_clock::now();
    ++frameCount;
    const float elapsed = std::chrono::duration<float>(presented - fpsStart).count();
    if (elapsed < .5f) return;
    fps = uint32_t(float(frameCount) / elapsed + .5f);
    frameCount = 0;
    fpsStart = presented;
    dirty = true;
}

// ---- Start ------------------------------------------------------------------
void LoadDefaultTexture(BppEngine& engine, BPP::SceneEditor::Scene& scene) {
    namespace fs = std::filesystem;
    auto& assets = FAssets::Get();
    const auto file = assets.Find("huj", EAssetType::Texture);
    std::error_code error;
    if (std::string message; fs::exists("huj.png", error) && (file.empty() || fs::last_write_time("huj.png", error) > fs::last_write_time(fs::u8path(file.substr(0, file.find(BPP::AssetExtension) == std::string::npos ? file.size() : file.find(BPP::AssetExtension) + std::strlen(BPP::AssetExtension))), error)))
        UAssetTools::Import("huj.png", "Textures", message);
    const auto id = assets.Texture("huj");
    if (id != UINT32_MAX) assets.SetTexture("@default", id);
    if (id != UINT32_MAX) { for (auto& object : scene.objects) object.data.texturePair = id; engine.updateObjects(scene.objects); }
    scene.geometryDirty = scene.dataDirty = false;
}
std::vector<std::string> ProgramArguments() {
    std::vector<std::string> arguments;
    int count = 0;
    if (wchar_t** list = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; ++i) arguments.push_back(std::filesystem::path(list[i]).u8string());
        LocalFree(list);
    }
    return arguments;
}
void EnterProgramFolder() {
    wchar_t path[32768]{};
    std::error_code ignored;
    if (GetModuleFileNameW(nullptr, path, 32768)) std::filesystem::current_path(std::filesystem::path(path).parent_path(), ignored);
}
