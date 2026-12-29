#define VK_USE_PLATFORM_WIN32_KHR
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Engine/Engine.hpp"
#include "Core/Core.h"
#include "Engine/Hud/hud.hpp"
#include "PWidget/Pannels.hpp"
#include "Engine/Objects/Objects.hpp"
#include "TextureEngine/TextureLoader.hpp" 
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_access.hpp>
#include "App/StudioUI.hpp"
#include "App/LegacyHud.hpp"
#include "Core/Script.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/FileWatcher.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Core/Systems/Timers.hpp"
#include "Slate/Notifications.hpp"
#include <array>
#include <utility>
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <chrono>
#include <cstring>



namespace {
constexpr uint32_t kWidth = 1920, kHeight = 1080, kFramesInFlight = 3;
constexpr const char* kConfig = "Engine/Config/Engine.ini";
constexpr const char* kHudFile = "Engine/assets/hud/hud.hud";

TConsoleVariable<float> CVarLodPixels("r.LodPixels", 1.f, "Largest visible error of simplified meshes in pixels. 0 always draws the full mesh", ConsoleSave, 0, 64);
TConsoleVariable<float> CVarMinPixels("r.MinPixels", .5f, "Objects smaller than this are not drawn", ConsoleSave, 0, 64);
TConsoleVariable<float> CVarTimeScale("p.TimeScale", 1.f, "Speed of physics and scripts", ConsoleNone, 0, 8);
TConsoleVariable<bool> CVarHotReload("app.HotReload", true, "Reload the interface and shaders when their files change", ConsoleSave);

uint32_t LoadCubeTexture(BppEngine& engine) {
    namespace fs = std::filesystem;
    const fs::path source = "huj.png", folder = "Engine/assets/texture", cache = folder / "huj.bc7";
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) { LOG_ERR("Cannot create texture cache directory"); return UINT32_MAX; }
    if (fs::exists(source)) {
        if (!fs::exists(cache) || fs::last_write_time(source) > fs::last_write_time(cache)) {
            if (!ConvertAndSaveTextureBC7(source.string(), folder.string())) return UINT32_MAX;
        }
    }
    uint32_t id = engine.loadCachedTextureFromGPU(cache.string());
    if (id == UINT32_MAX && fs::exists(source) && ConvertAndSaveTextureBC7(source.string(), folder.string()))
        id = engine.loadCachedTextureFromGPU(cache.string());
    return id;
}

void updateUniformBuffer(uint32_t frame, BppEngine& engine, const BPP::SceneEditor::Scene& scene, const StudioUI& ui, CullingView& culling) {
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
    for(size_t i=0;i<scene.components.size() && ubo.sceneInfo.x<8;++i){
        const auto& c=scene.components[i];
        if(c.hidden||c.kind!=BPP::SceneEditor::Primitive::Light)continue;
        int n=ubo.sceneInfo.x++;
        ubo.lightPositionRange[n]={scene.objects[i].data.position,c.range};
        ubo.lightColorPower[n]={c.color,c.power};
    }
    const auto viewport=engine.editorViewport.extent;
    ubo.proj=scene.Projection(float(viewport.width)/float(viewport.height));
    culling.lodPixels=*CVarLodPixels;culling.minPixels=*CVarMinPixels;
    culling.pixelsPerUnit=std::abs(ubo.proj[1][1])*float(viewport.height)*.5f;
    culling.camera=glm::vec4(glm::vec3(glm::inverse(ubo.view)[3]),ubo.proj[3][3]<.5f?1.f:0.f);
    std::memcpy(engine.uniformBuffersMapped[frame], &ubo, sizeof ubo);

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

using FScripts=decltype(CreateScripts());
void mainLoop(BppEngine& engine, BPP::HudDraw& hud, BPP::SceneEditor::Scene& scene, StudioUI& ui, FScripts& scripts, bool smokeTest) {
    bool shadersChanged=false,hudChanged=false;
    FFileWatcher hudFiles("Engine/assets/hud",[&](const std::string& path){hudChanged|=path.size()>4&&path.compare(path.size()-4,4,".hud")==0;},false);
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
    constexpr float step=1.f/120.f;
    float accumulator=0;
    auto previousTick=std::chrono::steady_clock::now();
    while (engine.flags != Event::WindowClose && !windowshuldclose) {
        FProfiler::Get().BeginFrame();
        NwxPollEvents();
        if (engine.flags == Event::WindowClose || windowshuldclose) break;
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
        auto now=std::chrono::steady_clock::now();
        const float real=std::min(std::chrono::duration<float>(now-previousTick).count(),.1f);
        previousTick=now;
        if(ui.TickWidgets(real))ui.dirty=true;
        FTimerManager::Get().Tick(real);
        FTaskGraph::PumpMainThread();
        hudFiles.Poll();
        shaderFiles.Poll();
        if(shadersChanged){
            shadersChanged=false;
            if(*CVarHotReload){
                if(engine.reloadShaders())BPP::Slate::FNotificationManager::Get().Add("Shaders reloaded",BPP::Slate::ENotification::Success);
                else BPP::Slate::FNotificationManager::Get().Add("A shader has an error. See bpp-engine.log",BPP::Slate::ENotification::Error);
            }
        }
        if(hudChanged){
            hudChanged=false;
            // Saved in HudEditor: show the new interface and keep the scene. A damaged file changes nothing.
            if(*CVarHotReload&&!smokeTest){
                if(ui.ReloadInterface(kHudFile))ui.Notify("Interface reloaded",BPP::Slate::ENotification::Success);
                else ui.Notify("hud.hud is damaged or incomplete. The old interface stays",BPP::Slate::ENotification::Error);
            }
        }
        ++engine.frameCounter;
        auto& viewport=BPP::Viewport::Get();
        if(revision!=viewport.Revision||engine.frameCounter>=engine.nextHudRefresh){
            revision=viewport.Revision;ui.dirty=true;
        }
        const float dt=real**CVarTimeScale;
        {BPP_PROFILE_SCOPE("Scripts");for(auto& script:scripts)script->OnUpdate(dt);}
        if(scene.playing && scene.mode==BPP::SceneEditor::Transform::None){
            BPP_PROFILE_SCOPE("Physics");
            accumulator+=dt;
            while(accumulator>=step){
                for(auto& script:scripts)script->OnFixedUpdate(step);
                scene.Step(step);
                accumulator-=step;
            }
        }else accumulator=0;
        if(FProfiler::Get().IsEnabled()){
            auto& profiler=FProfiler::Get();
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
        // Levels of detail of large meshes are prepared in the background and appear when they are ready.
        if(engine.meshesReady())scene.geometryDirty=true;
        if(scene.movedMesh>=0){
            const auto moved=size_t(std::exchange(scene.movedMesh,-1));
            if(!scene.geometryDirty&&(moved>=scene.objects.size()||!engine.updateMesh(uint32_t(moved),scene.objects[moved].vertices)))scene.geometryDirty=true;
        }
        if (scene.geometryDirty) {
            BPP_PROFILE_SCOPE("Rebuild scene");
            ui.Refresh(); engine.rebuildScene(scene.objects,hud);
            scene.geometryDirty=scene.dataDirty=ui.dirty=false;
        } else {
            if(scene.dataDirty){engine.updateObjects(scene.objects);scene.dataDirty=false;ui.dirty=true;}
            if(ui.dirty){BPP_PROFILE_SCOPE("Build interface");ui.Refresh();engine.updateHud(hud);ui.dirty=false;}
        }
        {BPP_PROFILE_SCOPE("Wait for GPU");vkWaitForFences(engine.device, 1, &engine.inFlightFences[frame], VK_TRUE, UINT64_MAX);}
        uint32_t imageIndex{};
        const VkResult acquired = vkAcquireNextImageKHR(engine.device, engine.swapChain, UINT64_MAX,
            engine.imageAvailableSemaphores[frame], VK_NULL_HANDLE, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {engine.flags.Set(Event::WindowResize); continue; }
        if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) break;
        if (imageFences[imageIndex] != VK_NULL_HANDLE)
            vkWaitForFences(engine.device, 1, &imageFences[imageIndex], VK_TRUE, UINT64_MAX);
        imageFences[imageIndex] = engine.inFlightFences[frame];
        vkResetFences(engine.device, 1, &engine.inFlightFences[frame]);
        
        ui.UpdateOverlay();
        BPP_PROFILE_SCOPE("Record and submit");
        CullingView culling;
        updateUniformBuffer(frame, engine, scene, ui, culling);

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
        submit.pSignalSemaphores = &engine.renderFinishedSemaphores[frame];
        
        if (vkQueueSubmit(engine.graphicsQueue, 1, &submit, engine.inFlightFences[frame]) != VK_SUCCESS) {
            throw std::runtime_error("Could not submit frame");
        }

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1; 
        present.pWaitSemaphores = &engine.renderFinishedSemaphores[frame];
        present.swapchainCount = 1; 
        present.pSwapchains = &engine.swapChain; 
        present.pImageIndices = &imageIndex;
        
        const VkResult shown = vkQueuePresentKHR(engine.presentQueue, &present);
        if (shown == VK_ERROR_OUT_OF_DATE_KHR || shown == VK_SUBOPTIMAL_KHR) engine.flags.Set(Event::WindowResize);
        else if (shown != VK_SUCCESS) LOG_ERR("could not present frame file main.cpp");
        
        if(shown==VK_SUCCESS||shown==VK_SUBOPTIMAL_KHR){
            ui.FramePresented();
            if(smokeTest){
                ++presented;
                ui.CheckWorkspace(presented);
                if(presented==30)scene.preview=scene.Find("Camera");
                if(presented==90){LOG_OUT("Physics demo: 90 frames presented",true);break;}
            }
        }
        frame = (frame + 1) % kFramesInFlight;

    }
    vkDeviceWaitIdle(engine.device);
}
}

int main(int argc, char** argv) {
    const bool smokeTest=argc>1 && std::strcmp(argv[1],"--smoke-test")==0;
    const bool demo=smokeTest || (argc>1 && std::strcmp(argv[1],"--demo")==0);
    wchar_t exePath[32768]{};
    if(GetModuleFileNameW(nullptr,exePath,32768)) { std::error_code ec; std::filesystem::current_path(std::filesystem::path(exePath).parent_path(),ec); }
    Nwxinit();
    NwxSetWorkers(std::min(4u,NwxWorkerLimit()));
    LOG_INITLOGGER("bpp-engine.log");
    LOG_OUT("Logger file initialized", true);

    BppEngine engine{};
    engine.window = NwxCreateWindow(kWidth, kHeight, L"BPP Studio - Scene Editor");
    if (!engine.window) { NwxDestroy(); return 1; }
    NwxSetMinWindowSize(940, 520);
    BPP::SceneEditor::Scene scene;
    scene.Initialize(UINT32_MAX);
    engine.objectscount=static_cast<uint32_t>(scene.objects.size());
    // hud.hud and all other files of its folder are read once. From now on every page is created from memory.
    BPP::FWidgetLibrary::SetUpgrade(LegacyHud::Upgrade);
    if(BPP::InitHudFolder(kHudFile)!=BPP::HResult::SUCES){
        LOG_ERR("Could not load Engine/assets/hud/hud.hud. Run Binaries/build_hud.exe to create it");
        NwxDestroyWindow(engine.window);NwxDestroy();return 1;
    }
    bool initialized=false;
    try {
        FConsole::Get().LoadConfig(kConfig);
        auto& hud=BPP::Viewport::Get().Draw();
        engine.initEngine(scene.objects,hud);initialized=true;
        const uint32_t texId=LoadCubeTexture(engine);
        if(texId!=UINT32_MAX){for(auto& object:scene.objects)object.data.texturePair=texId;engine.updateObjects(scene.objects);}
        scene.geometryDirty=scene.dataDirty=false;
        if(demo)scene.Demo();
        auto scripts=CreateScripts();
        for(auto& script:scripts){
            script->scene=&scene;
            // Buttons may call functions of scripts as well.
            if(script->Class&&script->Self)BPP::FHudReflection::BindInstance(script->Class->Name,script->Self);
            script->OnStart();
        }
        {
            // The test must not depend on the settings of the user or change them.
            StudioUI ui(engine,scene,!smokeTest);
            if(ui.ShouldLoadOnStart()&&!demo&&std::filesystem::exists("Engine/Content/Studio.scene"))ui.LoadScene();
            mainLoop(engine,hud,scene,ui,scripts,smokeTest);
        }
        for(auto& script:scripts){
            script->OnStop();
            if(script->Class)BPP::FHudReflection::UnbindInstance(script->Class->Name);
        }
        FTaskGraph::Shutdown();
        FConsole::Get().SaveConfig(kConfig);
        BPP::DestroyHud();
        engine.cleanup();
    } catch(const std::exception& e){
        LOG_ERR("An error occurred: %s",e.what());
        if(initialized){vkDeviceWaitIdle(engine.device);engine.cleanup();}else NwxDestroyWindow(engine.window);
        NwxDestroy();return 1;
    }
    NwxDestroy();return 0;
}
