// ============================================================================
// HudEditor.cpp
// Minimal Vulkan HUD Editor window built on Core.dll (Win32 + ibox),
// PWidget.dll (title bar + close button), and Engine.dll (Vulkan rendering).
// ============================================================================

#define VK_USE_PLATFORM_WIN32_KHR
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE

#include "Core/Core.h"
#include "Core/Events/Events.hpp"
#include "Engine/Engine.hpp"
#include "PWidget/Pannels.hpp"

#include <windows.h>
#include <cstdint>
#include <exception>
#include <memory>
#include <vector>

namespace {
constexpr uint32_t kWidth = 1280;
constexpr uint32_t kHeight = 720;
constexpr uint32_t kFramesInFlight = 3;

constexpr int16_t kTitleBarHeight = 36;
constexpr int16_t kCloseButtonWidth = 48;

// Win32 WM_NCHITTEST return values used by iboxImpl in event.asm
constexpr int8_t kHitCaption = 2; // HTCAPTION (drag window)
constexpr int8_t kHitClose   = 20; // HTCLOSE (close window)

BPP::HudDraw BuildTitleBarHud(uint32_t width, uint32_t height) {
    (void)height;
    BPP::HudDraw hud;

    auto root = std::make_unique<BPP::CanvasPanel>();
    BPP::CanvasPanel* rootPtr = root.get();

    // 1. Pasek górny (spójny wymiarowo z ibox HTCAPTION)
    auto titleBar = std::make_unique<BPP::Image>();
    titleBar->Brush.TintColor = BPP::FLinearColor{0.13f, 0.14f, 0.18f, 1.0f};
    titleBar->ColorAndOpacity = BPP::FLinearColor{1.0f, 1.0f, 1.0f, 1.0f};
    if (BPP::CanvasPanelSlot* slot = rootPtr->AddChildToCanvas(titleBar.get())) {
        slot->SetAnchors(BPP::FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
        slot->SetPosition(FVector2D(0.0f, 0.0f));
        slot->SetSize(FVector2D(static_cast<float>(width), static_cast<float>(kTitleBarHeight)));
        slot->SetZOrder(0);
    }

    // 2. Przycisk zamknięcia (spójny wymiarowo z ibox HTCLOSE)
    auto closeBtn = std::make_unique<BPP::Button>();
    closeBtn->BackgroundColor = BPP::FLinearColor{0.78f, 0.18f, 0.22f, 1.0f};
    if (BPP::CanvasPanelSlot* slot = rootPtr->AddChildToCanvas(closeBtn.get())) {
        slot->SetAnchors(BPP::FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
        slot->SetPosition(FVector2D(static_cast<float>(width - kCloseButtonWidth), 0.0f));
        slot->SetSize(FVector2D(static_cast<float>(kCloseButtonWidth), static_cast<float>(kTitleBarHeight)));
        slot->SetZOrder(1);
    }

    // Etykieta "X" na przycisku zamknięcia
    auto closeLabel = std::make_unique<BPP::TextBlock>();
    closeLabel->SetText("X");
    closeLabel->ColorAndOpacity = BPP::FLinearColor{1.0f, 1.0f, 1.0f, 1.0f};
    closeLabel->Font.Size = 18.0f;
    if (BPP::CanvasPanelSlot* slot = rootPtr->AddChildToCanvas(closeLabel.get())) {
        slot->SetAnchors(BPP::FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
        slot->SetPosition(FVector2D(
            static_cast<float>(width - kCloseButtonWidth) + 18.0f,
            8.0f
        ));
        slot->SetSize(FVector2D(16.0f, 20.0f));
        slot->SetZOrder(2);
    }

    hud.rootWidgets.push_back(rootPtr);
    hud.allWidgets.push_back(std::move(root));
    hud.allWidgets.push_back(std::move(titleBar));
    hud.allWidgets.push_back(std::move(closeBtn));
    hud.allWidgets.push_back(std::move(closeLabel));
    return hud;
}

void RegisterTitleBarHitBoxes(uint32_t width) {
    // Pasek górny do przeciągania okna (HTCAPTION = 2)
    Rect titleBarRect{
        {0, 0},
        {0, 0},
        {static_cast<int16_t>(width - kCloseButtonWidth), 0},
        {0, kTitleBarHeight}
    };
    ibox(&titleBarRect, kHitCaption);

    // Przycisk zamknięcia okna (HTCLOSE = 20)
    Rect closeButtonRect{
        {static_cast<int16_t>(width - kCloseButtonWidth), 0},
        {0, 0},
        {static_cast<int16_t>(width), 0},
        {0, kTitleBarHeight}
    };
    ibox(&closeButtonRect, kHitClose);
}

void RunRenderLoop(BppEngine& engine) {
    // Obsługujemy tylko potrzebne komunikaty okna: zamknięcie i zmianę rozmiaru.
    engine.flags.Bind(Event::WindowClose);
    engine.flags.Bind(Event::WindowSize);
    engine.flags.Bind(Event::WindowExitResize);

    uint32_t frame = 0;

    while (engine.flags != Event::WindowClose && !windowshuldclose) {
        NwxPollEvents();

        if (minimalized) {
            Sleep(10);
            continue;
        }

        if (engine.flags == Event::WindowSize || engine.flags == Event::WindowExitResize) {
            uint32_t width = 0, height = 0;
            GetWindowSize(engine.window, &width, &height);
            if (width == 0 || height == 0) {
                Sleep(10);
                continue;
            }
            vkDeviceWaitIdle(engine.device);
            engine.recswapchain();
            engine.flags.Clear(Event::WindowSize);
            engine.flags.Clear(Event::WindowExitResize);
            continue;
        }

        vkWaitForFences(engine.device, 1, &engine.inFlightFences[frame], VK_TRUE, UINT64_MAX);

        uint32_t imageIndex = 0;
        const VkResult acquired = vkAcquireNextImageKHR(
            engine.device,
            engine.swapChain,
            UINT64_MAX,
            engine.imageAvailableSemaphores[frame],
            VK_NULL_HANDLE,
            &imageIndex
        );

        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            engine.flags.Set(Event::WindowSize);
            continue;
        }
        if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
            LOG_ERR("HudEditor: vkAcquireNextImageKHR failed");
            break;
        }

        vkResetFences(engine.device, 1, &engine.inFlightFences[frame]);

        VkCommandBuffer gfxCmd = engine.commandBuffers[imageIndex];
        vkResetCommandBuffer(gfxCmd, 0);
        engine.recordCommandBuffer(gfxCmd, imageIndex, frame);

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &engine.imageAvailableSemaphores[frame];
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &gfxCmd;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &engine.renderFinishedSemaphores[frame];

        if (vkQueueSubmit(engine.graphicsQueue, 1, &submit, engine.inFlightFences[frame]) != VK_SUCCESS) {
            LOG_ERR("HudEditor: vkQueueSubmit failed");
            break;
        }

        VkPresentInfoKHR present{};
        present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &engine.renderFinishedSemaphores[frame];
        present.swapchainCount = 1;
        present.pSwapchains = &engine.swapChain;
        present.pImageIndices = &imageIndex;

        const VkResult presented = vkQueuePresentKHR(engine.presentQueue, &present);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
            engine.flags.Set(Event::WindowSize);
        } else if (presented != VK_SUCCESS) {
            LOG_ERR("HudEditor: vkQueuePresentKHR failed");
            break;
        }

        frame = (frame + 1) % kFramesInFlight;
    }

    vkDeviceWaitIdle(engine.device);
}
} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    Nwxinit();
    LOG_INITLOGGER("hudeditorlogs.txt");
    LOG_OUT("HudEditor initialized", true);

    BppEngine engine{};
    engine.objectscount = 0;
    engine.window = NwxCreateWindow(kWidth, kHeight, L"BPP HUD Editor");
    if (!engine.window) {
        LOG_ERR("HudEditor: NwxCreateWindow failed");
        NwxDestroy();
        return 1;
    }

    // Tylko pasek górny (trzymanie) i przycisk zamknięcia przez ibox -> iboxImpl
    RegisterTitleBarHitBoxes(kWidth);

    // Bez żadnych obiektów 3D — rysujemy wyłącznie pasek górny i przycisk zamknięcia z PWidget.dll
    std::vector<Object> objects;
    BPP::HudDraw hud = BuildTitleBarHud(kWidth, kHeight);

    try {
        engine.initEngine(objects, hud);
        RunRenderLoop(engine);
        engine.cleanup();
    } catch (const std::exception& e) {
        LOG_ERR("HudEditor error: %s", e.what());
        NwxDestroyWindow(engine.window);
        NwxDestroy();
        return 1;
    }

    NwxDestroyWindow(engine.window);
    NwxDestroy();
    return 0;
}
