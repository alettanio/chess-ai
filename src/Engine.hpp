#pragma once

#ifndef BPP_ENGINE
    #ifdef BPP_ENGINE_EXPORTS
        #define BPP_ENGINE __declspec(dllexport)
    #else
        #define BPP_ENGINE __declspec(dllimport)
    #endif
#endif

#define VK_USE_PLATFORM_WIN32_KHR
#include "objectsfiles/createobj.hpp"
#include "TextEngine.hpp"
#include <optional> 
#include <unordered_map>
#include "fxaa.hpp"

struct UniformBufferObject {
    glm::mat4 view;
    glm::mat4 proj;
};

enum BppEngineout {
    // errors -
    ENGINE_SUCES_EXIT = 0
    // warnings +
    // TODO: do it warings and errors
};

namespace BPP{
    inline std::unordered_map<int, void*> functions;
}


// TODO: Deleate unused things
class BPP_ENGINE BppEngine : public ITextEngine {
public:
    ObjectBuffers objbuffers;
    uint32_t objectscount;
    HWND window;

    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice phyDevice;
    VkDevice device;
    VkSwapchainKHR swapChain;
    std::vector<VkFramebuffer> swapChainFramebuffers;
    std::vector<VkImageView> swapChainImageViews;
    std::vector<VkImage> swapChainImages;
    VkFormat swapChainImageFormat;
    VkExtent2D swapChainExtent;
    VkRenderPass renderPass;
    VkDescriptorSetLayout descriptorSetLayout;
    VkPipelineLayout graphicspipelineLayout;
    VkPipeline graphicsPipeline = VK_NULL_HANDLE;
    // HUD is a second graphics pipeline in the same render pass. It deliberately
    // disables depth so diagnostic text/rectangles always render on top.
    VkPipelineLayout hudPipelineLayout = VK_NULL_HANDLE;
    VkPipeline hudPipeline = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> computeCmdBuffers;
    VkDescriptorSetLayout computeDescriptorSetLayout;
    VkDescriptorSet computeDescriptorSet;
    VkPipelineLayout computePipelineLayout;
    VkPipeline computePipeline;
    VkCommandPool commandPool;
    std::vector<VkCommandBuffer> commandBuffers;
    VkDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> descriptorSets;
    FxaaPass fxaa;

    std::vector<VkBuffer> uniformBuffers;
    std::vector<VkDeviceMemory> uniformBuffersMemory;
    std::vector<void*> uniformBuffersMapped;

    std::vector<VkSemaphore> imageAvailableSemaphores;
    std::vector<VkFence> inFlightFences;
    std::vector<VkSemaphore> renderFinishedSemaphores;

    VkImageView depthImageView;
    VkImage depthImage;
    VkDeviceMemory depthImageMemory;

    VkSampler textureSampler;
    std::vector<VkImage> textureImages;
    std::vector<VkDeviceMemory> textureImagesMemory;
    std::vector<VkImageView> textureImageViews;

    VkQueue presentQueue;
    VkQueue graphicsQueue;
    
    VkQueue transferQueue;
    VkCommandPool transferCommandPool;

    uint32_t maxTextureCount = 3000;
    BPP::FontAtlas hudFontAtlas;

    uint32_t initEngine(std::vector<Object>& objects, const BPP::HudDraw& hud);
    void recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t currentFrame, std::vector<Object>& objects);
    void recswapchain(std::vector<Object>& objects);
    uint32_t loadCachedTextureFromGPU(const std::string& filepath);
    void unloadTextureFromGPU(uint32_t textureID);
    uint32_t uploadFontTexture(const void* pixelData, uint32_t width,
                                   uint32_t height,
                                   uint32_t existingTextureID) override;
    // Records a full-screen HUD primitive. hud.vert/hud.frag generate the
    // geometry from gl_VertexIndex and consume vec4 RGBA push constants.
    void updateObjects(const std::vector<Object>& objects);
    void cleanup();
private:

    struct QueueFamilyIndices {
        std::optional<uint32_t> graphicsFamily;
        std::optional<uint32_t> presentFamily;
        std::optional<uint32_t> transferFamily;

        bool isComplete() {
            return graphicsFamily.has_value() && presentFamily.has_value() && transferFamily.has_value();
        }
    };

    void createInstance();
    void createSurface();
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createSwapChain();
    void createImageViews();
    void createRenderPass();
    void createDescriptorSetLayout();
    void createGraphicsPipeline();
    void createHudPipeline();
    void createComputePipeline();
    void createCommandPool();
    void createDepthResources();
    void createTransferCommandPool(); 
    void createUniformBuffers();
    void createDescriptorPool();
    void createDescriptorSets();
    void createFramebuffers(std::vector<Object>& objects);
    void createSwapChainSemaphores();
    void createSyncObjects();
    void createTextureSampler();
    VkCommandBuffer beginSingleTimeCommands();
    void endSingleTimeCommands(VkCommandBuffer commandBuffer);
    void transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout);
    void copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height);

    void cleanupSwapChain();
    //
    void createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VkDeviceMemory& imageMemory);
    VkImageView createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags);
    VkFormat findSupportedFormat(const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features);
    QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device);
    bool isDeviceSuitable(VkPhysicalDevice device);
    uint32_t createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory);

};