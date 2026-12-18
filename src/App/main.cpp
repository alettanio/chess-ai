#define VK_USE_PLATFORM_WIN32_KHR
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Engine/Engine.hpp"
#include "Core/Logger.hpp"
#include "Core/winApi32.hpp"
#include "Engine/Hud/hud.hpp"
#include "PWidget/Pannels.hpp"
#include "Engine/Objects/Objects.hpp"
#include "TextureEngine/TextureLoader.hpp" 
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <array>
#include <chrono>
#include <cstring>

auto lastTime = std::chrono::steady_clock::now();

namespace {
constexpr uint32_t kWidth = 1920, kHeight = 1080, kFramesInFlight = 3;
bool g_framebufferResized = false;
uint32_t v_fps = 0;

void updateUniformBuffer(uint32_t frame, BppEngine& engine, std::array<glm::vec4, 6>& planes) {
    static const auto start = std::chrono::steady_clock::now();
    const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    UniformBufferObject ubo{};
    ubo.view = glm::lookAt(glm::vec3(std::sin(time * .5f) * 2.f, 2.f, std::cos(time * .5f) * 2.f),
                           glm::vec3(0), glm::vec3(0, 1, 0));
    ubo.proj = glm::perspective(glm::radians(45.f), engine.swapChainExtent.width /
                                static_cast<float>(engine.swapChainExtent.height), .1f, 100.f);
    ubo.proj[1][1] *= -1.f; // Vulkan Y-flip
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

VkCommandBuffer recordComputeCulling(uint32_t frame, BppEngine& engine, const std::array<glm::vec4, 6>& planes) {
    const VkCommandBuffer cmd = engine.computeCmdBuffers[frame];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS) LOG_ERR("could not begin compute command buffer file main.cpp line 57");
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, engine.computePipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, engine.computePipelineLayout,
                            0, 1, &engine.computeDescriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, engine.computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof planes, planes.data());
    vkCmdPushConstants(cmd, engine.computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT,
                       sizeof planes, sizeof engine.objectscount, &engine.objectscount);
    vkCmdDispatch(cmd, (engine.objectscount + 255) / 256, 1, 1);
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = engine.objbuffers.ObjectDataBuffer; barrier.offset = 0;
    barrier.size = sizeof(DrawIndexedIndirectCommand) * engine.objectscount;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                         0, 0, nullptr, 1, &barrier, 0, nullptr);
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) LOG_ERR("could not end compute command buffer file main.cpp line 74");
    return cmd;
}

void FpsC(){
    v_fps++;
    auto now = std::chrono::steady_clock::now();
    std::chrono::duration<double> dif = now - lastTime;

    if(dif.count() >= 1.0){
        LOG_OUT("FPS: %i32", false, v_fps);

        v_fps = 0;
        lastTime = now;
    }
}

void mainLoop(BppEngine& engine, std::vector<Object>& objects) {
    uint32_t frame = 0;
    while (!nwx::windowshuldclose) {
        nwx::PollEvents();
        if (nwx::minimalized) { Sleep(10); continue; }
        if (g_framebufferResized) {
            uint32_t width{}, height{}; nwx::GetWindowSize(engine.window, &width, &height);
            if (!width || !height) continue;
            vkDeviceWaitIdle(engine.device); engine.recswapchain(); g_framebufferResized = false;
            continue;
        }
        FpsC();
        vkWaitForFences(engine.device, 1, &engine.inFlightFences[frame], VK_TRUE, UINT64_MAX);
        uint32_t imageIndex{};
        const VkResult acquired = vkAcquireNextImageKHR(engine.device, engine.swapChain, UINT64_MAX,
            engine.imageAvailableSemaphores[frame], VK_NULL_HANDLE, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) { g_framebufferResized = true; continue; }
        if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) LOG_ERR("could not acquire swapchain image file main.cpp line 94");
        vkResetFences(engine.device, 1, &engine.inFlightFences[frame]);
        
        std::array<glm::vec4, 6> planes{}; 
        updateUniformBuffer(frame, engine, planes);

        // Record the graphics commands for the acquired swapchain image this frame.
        VkCommandBuffer gfxCmd = engine.commandBuffers[imageIndex];
        vkResetCommandBuffer(gfxCmd, 0);
        engine.recordCommandBuffer(gfxCmd, imageIndex, frame);

        const VkCommandBuffer commands[] = { recordComputeCulling(frame, engine, planes), gfxCmd };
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
            LOG_ERR("could not submit frame file main.cpp");
        }

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1; 
        present.pWaitSemaphores = &engine.renderFinishedSemaphores[frame];
        present.swapchainCount = 1; 
        present.pSwapchains = &engine.swapChain; 
        present.pImageIndices = &imageIndex;
        
        const VkResult result = vkQueuePresentKHR(engine.presentQueue, &present);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) g_framebufferResized = true;
        else if (result != VK_SUCCESS) LOG_ERR("could not present frame file main.cpp");
        
        frame = (frame + 1) % kFramesInFlight;
    }
    vkDeviceWaitIdle(engine.device);
}
}

int main() {
    LOG_INITLOGGER("bpp-engine.log");
    LOG_OUT("Logger file initialized", true);

    const char* kBc7Path = "Engine/assets/texture/huj.bc7";

    BppEngine engine{};
    engine.window = nwx::NwxCreateWindow(kWidth, kHeight, L"BPP Engine");
    if (!engine.window) return 1;
    WindowResizedCallback(&g_framebufferResized);

    std::vector<Object> objects(2); engine.objectscount = 2;
    Rect boxRect{{0, 0}, {0, 0}, {static_cast<int16_t>(kWidth), 0}, {0, 40}};
    ibox(&boxRect, 2);

    objects[0].AddCube(glm::vec3(-0.0f, -0.0f, -0.0f), 0.3f);
    objects[1].AddCube(glm::vec3(-0.0f, -0.3f, -1.5f), 0.3f);

    BPP::HResult hresult;
    const BPP::HudDraw& hud = BPP::InitHud("Engine/assets/hud/hud.hud", hresult);

    try {
        engine.initEngine(objects, hud);

        const uint32_t texId = engine.loadCachedTextureFromGPU(kBc7Path);
        if (texId != UINT32_MAX) {
            objects[0].data.texturePair = texId;
            objects[1].data.texturePair = texId;

            // Upload the updated object records containing the newly assigned texture ID.
            engine.updateObjects(objects);
        } else {
            LOG_ERR("Nie zaladowano tekstury BC7: %s", kBc7Path);
        }

        mainLoop(engine, objects);
        engine.cleanup();
    } catch (const std::exception& e) {
        LOG_ERR("An error occurred: %s", e.what());
        return 1;
    }
    return 0;
}
