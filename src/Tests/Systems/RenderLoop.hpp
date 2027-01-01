#pragma once
#include "Engine/Engine.hpp"
#include "PWidget/Pannels.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <glm/gtc/matrix_access.hpp>
#include <chrono>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

/** Draws frames like the main loop of the editor, for tests that need a picture or timings. */
struct FRenderLoop {
    BppEngine engine{};
    BPP::HudDraw hud;
    BPP::SceneEditor::Camera camera;
    uint32_t frame = 0;
    float lodPixels = 1, minPixels = .5f;
    int lights = 0;     ///< Lamps above the scene, at most 8.
    UniformBufferObject look;   ///< Sun, sky and fog.
    double cpu = 0;     ///< Average milliseconds of recording and submitting in the last Run.
    double total = 0;   ///< Average milliseconds of whole frames in the last Run.

    void Start(std::vector<Object>& objects, uint32_t width, uint32_t height) {
        Nwxinit();
        engine.window = NwxCreateWindow(width, height, L"Renderer test");
        NwxSetWorkers(std::min(4u, NwxWorkerLimit()));
        engine.presentMode = EPresentMode::Immediate;
        engine.objectscount = uint32_t(objects.size());
        engine.initEngine(objects, hud);
        engine.editorViewport.extent = engine.swapChainExtent;
        engine.collectSceneStats = true;
    }
    void Stop() {
        vkDeviceWaitIdle(engine.device);
        engine.cleanup();
        NwxDestroy();
    }
    void Run(int frames, const std::function<void(int)>& before = {}) {
        using Clock = std::chrono::steady_clock;
        std::chrono::duration<double, std::milli> recording{0};
        const auto start = Clock::now();
        for (int i = 0; i < frames; ++i) {
            NwxPollEvents();
            if (before) before(i);
            ++engine.frameCounter;
            vkWaitForFences(engine.device, 1, &engine.inFlightFences[frame], VK_TRUE, UINT64_MAX);
            const auto recordStart = Clock::now();
            uint32_t image = 0;
            const auto acquired = vkAcquireNextImageKHR(engine.device, engine.swapChain, UINT64_MAX, engine.imageAvailableSemaphores[frame], VK_NULL_HANDLE, &image);
            if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) { Resize(); continue; }
            if (images.size() != engine.swapChainImages.size()) images.assign(engine.swapChainImages.size(), VK_NULL_HANDLE);
            if (images[image]) vkWaitForFences(engine.device, 1, &images[image], VK_TRUE, UINT64_MAX);
            images[image] = engine.inFlightFences[frame];
            vkResetFences(engine.device, 1, &engine.inFlightFences[frame]);
            const auto view = Prepare();
            const auto commands = engine.commandBuffers[image];
            vkResetCommandBuffer(commands, 0);
            engine.recordCommandBuffer(commands, image, frame);
            const VkCommandBuffer list[]{engine.recordCulling(frame, view), commands};
            const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            submit.waitSemaphoreCount = submit.signalSemaphoreCount = 1;
            submit.pWaitSemaphores = &engine.imageAvailableSemaphores[frame];
            submit.pWaitDstStageMask = &stage;
            submit.commandBufferCount = 2;
            submit.pCommandBuffers = list;
            submit.pSignalSemaphores = &engine.renderFinishedSemaphores[image];
            vkQueueSubmit(engine.graphicsQueue, 1, &submit, engine.inFlightFences[frame]);
            VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            present.waitSemaphoreCount = present.swapchainCount = 1;
            present.pWaitSemaphores = &engine.renderFinishedSemaphores[image];
            present.pSwapchains = &engine.swapChain;
            present.pImageIndices = &image;
            recording += Clock::now() - recordStart;
            const auto shown = vkQueuePresentKHR(engine.presentQueue, &present);
            frame = (frame + 1) % ObjectBuffers::FrameSlots;
            if (shown != VK_SUCCESS && shown != VK_SUBOPTIMAL_KHR) Resize();
        }
        vkDeviceWaitIdle(engine.device);
        cpu = recording.count() / frames;
        total = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / frames;
    }
    /** @brief Upload objects and wait until their levels of detail are ready. */
    void Rebuild(std::vector<Object>& objects) {
        engine.rebuildScene(objects, hud);
        while (engine.meshLibrary.NumPending()) { if (engine.meshesReady()) engine.rebuildScene(objects, hud); else Sleep(2); }
    }
    /** @brief Pixels of the window as BGRA, from the top left. */
    std::vector<uint32_t> Picture() const {
        RECT area{};
        GetClientRect(engine.window, &area);
        const int width = area.right, height = area.bottom;
        std::vector<uint32_t> pixels(size_t(width) * height);
        const HDC screen = GetDC(engine.window), memory = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
        const auto old = SelectObject(memory, bitmap);
        PrintWindow(engine.window, memory, 1 | 2);  // client area, including GPU content
        SelectObject(memory, old);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        GetDIBits(memory, bitmap, 0, UINT(height), pixels.data(), &info, DIB_RGB_COLORS);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(engine.window, screen);
        return pixels;
    }
    /** @brief Keep the picture as a file that every viewer can open. */
    void Save(const std::string& path) const {
        const auto pixels = Picture();
        RECT area{};
        GetClientRect(engine.window, &area);
        BITMAPINFOHEADER info{sizeof(BITMAPINFOHEADER), area.right, -area.bottom, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        BITMAPFILEHEADER header{0x4D42, DWORD(sizeof header + sizeof info + pixels.size() * 4), 0, 0, DWORD(sizeof header + sizeof info)};
        std::string data(reinterpret_cast<const char*>(&header), sizeof header);
        data.append(reinterpret_cast<const char*>(&info), sizeof info);
        data.append(reinterpret_cast<const char*>(pixels.data()), pixels.size() * 4);
        NwxWriteFile(path, data.data(), data.size());
    }
    void Resize() {
        vkDeviceWaitIdle(engine.device);
        engine.recswapchain();
        engine.editorViewport.extent = engine.swapChainExtent;
        images.clear();
    }
private:
    std::vector<VkFence> images;
    CullingView Prepare() {
        CullingView view;
        const float width = float(engine.editorViewport.extent.width), height = float(engine.editorViewport.extent.height);
        UniformBufferObject ubo = look;
        ubo.view = camera.View();
        ubo.proj = camera.Projection(width / height);
        ubo.sceneInfo = {lights, -1, 0, look.sceneInfo.w};
        for (int i = 0; i < lights; ++i) {
            ubo.lightPositionRange[i] = {i * 4 - 14, 8, -i * 6, 80};
            ubo.lightColorPower[i] = {1, 1 - i * .05f, .7f + i * .04f, .5f};
        }
        engine.setFrameUniforms(frame, ubo);
        view.lodPixels = lodPixels;
        view.minPixels = minPixels;
        view.pixelsPerUnit = std::abs(ubo.proj[1][1]) * height * .5f;
        view.camera = glm::vec4(camera.Position(), camera.ortho ? 0.f : 1.f);
        const glm::mat4 m = ubo.proj * ubo.view;
        const glm::vec4 x = glm::row(m, 0), y = glm::row(m, 1), z = glm::row(m, 2), w = glm::row(m, 3);
        view.planes = {w + x, w - x, w + y, w - y, z, w - z};
        for (auto& p : view.planes) p /= glm::length(glm::vec3(p));
        return view;
    }
};
