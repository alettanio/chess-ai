#pragma once

#include "Engine/Api.hpp"

#define VK_USE_PLATFORM_WIN32_KHR
#include "Engine/Objects/Objects.hpp"
#include "PWidget/TextEngine.hpp"
#include <optional> 
#include <unordered_map>
#include "Engine/AntiAliasing.hpp"
#include "Engine/Image.hpp"
#include "Engine/Renderer/FrameUploader.hpp"
#include "Engine/Renderer/GpuProfiler.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include "Engine/Renderer/OcclusionCuller.hpp"
#include "Engine/Renderer/TextureStreaming.hpp"
#include "Core/Core.h"

struct UniformBufferObject {
    glm::mat4 view;
    glm::mat4 proj;
    glm::vec4 lightPositionRange[8]{};
    glm::vec4 lightColorPower[8]{};
    glm::ivec4 sceneInfo{0, -1, 0, 0}; // light count, preview camera index, 1 + index of an object to hide, view mode
    glm::vec4 shading{0.18f, 1.0f, 0.24f, 0.0f}; // ambient light, exposure, strength of the selection color
};
/** How the picture waits for the monitor. */
enum class EPresentMode : uint8_t {
    Automatic,      ///< Newest picture without tearing when the driver allows it.
    VSync,          ///< One picture per refresh. Uses the least energy.
    Immediate       ///< Lowest delay, may tear.
};

/** Result codes returned by engine initialization. */
enum BppEngineout {
    ENGINE_SUCES_EXIT = 0 // Successful initialization.
};

namespace BPP{
    inline std::unordered_map<int, void*> functions;
}


/** Camera values used to skip hidden objects and to choose their level of detail. */
struct CullingView {
    std::array<glm::vec4, 6> planes{};  ///< Normalized frustum planes.
    uint32_t objects = 0;
    float pixelsPerUnit = 0;            ///< Height in pixels of one unit at distance 1.
    float lodPixels = 1;                ///< Largest visible error of a simplified mesh. 0 always draws the full mesh.
    float minPixels = .5f;              ///< Smaller objects are not drawn. 0 draws everything.
    glm::vec4 camera{0};                ///< Position; w is 1 for a perspective and 0 for a parallel projection.
};
static_assert(sizeof(CullingView) == 128, "Every Vulkan device accepts 128 bytes of push constants");

/** What culling left of the scene, a few frames ago. */
struct SceneStats {
    uint32_t objects = 0, visible = 0;
    uint64_t triangles = 0, fullTriangles = 0;
    std::array<uint32_t, MaxMeshLods> lods{};
    /** Objects inside the view that were skipped because others cover them. */
    uint32_t hidden = 0;
    uint64_t hiddenTriangles = 0;
};

/** Owns the Vulkan device, swapchain, pipelines, and HUD resources. */
class BPP_ENGINE BppEngine : public ITextEngine {
public:
    FEventFlags flags;
    ObjectBuffers objbuffers;
    /** Copies vertices and indices from the staging buffer to the given places. */
    void submitGeometry(VkDeviceSize vertices,VkDeviceSize indices,VkDeviceSize vertexTarget=0,VkDeviceSize indexTarget=0);
    /** Meshes in the vertex and index buffer. New ones are added at the end, so most changes copy little. */
    struct FUploadedMesh { BPP::Mesh::Library::FMesh mesh; uint32_t vertex = 0, index = 0; };
    struct { std::unordered_map<const BPP::Mesh::Cooked*, FUploadedMesh> meshes; uint32_t vertices = 0, indices = 0; } geometry;
    uint32_t objectscount;
    HWND window;

    uint64_t frameCounter = 0;
    uint64_t nextHudRefresh = UINT64_MAX;
    std::vector<uint32_t> retainedImages;
    uint32_t uploadHudTexture(const void*,uint32_t,uint32_t,uint32_t,bool rgba);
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
    VkDescriptorSetLayout computeDescriptorSetLayout = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> computeDescriptorSets; // one per frame
    VkPipelineLayout computePipelineLayout;
    VkPipeline computePipeline;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    BPP::Mesh::Library meshLibrary;
    FGpuProfiler gpuProfiler;
    /** Shapes on top of the scene, used by Edit Mode. */
    FSceneOverlay overlay;
    /** Counted by the culling pass itself, so it costs almost nothing. */
    bool collectSceneStats = true;
    SceneStats sceneStats;
    VkCommandPool commandPool;
    std::vector<VkCommandBuffer> commandBuffers;
    VkDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> descriptorSets;
    EAntiAliasingMode aaMode = EAntiAliasingMode::FXAA;
    /** Change it and set Event::WindowResize to build a new swapchain. */
    EPresentMode presentMode = EPresentMode::Automatic;
    glm::vec3 clearColor{0.012f, 0.016f, 0.023f};
    FxaaPass fxaa;
    MsaaPass msaa;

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
    ImageHeap imageHeap;
    /** Memory for copies that belong to a frame. */
    FFrameUploader uploader;
    /** Textures from files, with the levels that are visible. */
    FTextureStreamer textures;
    FOcclusionCuller occlusion;
    std::vector<VkDeviceMemory> textureImagesMemory;
    std::vector<VkImageView> textureImageViews;

    VkQueue presentQueue;
    VkQueue graphicsQueue;
    
    VkQueue transferQueue;
    VkCommandPool transferCommandPool;

    uint32_t maxTextureCount = 3000;
    BPP::FontAtlas hudFontAtlas;
    uint32_t windowIcons = UINT32_MAX;                  ///< Texture of BPP::Slate::FIconAtlas.
    /** GPU index of every file used by Image widgets. Failed files stay as UINT32_MAX. */
    std::unordered_map<std::string, uint32_t> hudTextures;

    /** Initializes Vulkan resources and uploads scene and HUD geometry. */
    uint32_t initEngine(std::vector<Object>& objects, const BPP::HudDraw& hud);
    /** Records scene, HUD, and FXAA commands for one swapchain image. */
    void recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t currentFrame);
    /** Records the compute pass that fills the indirect draw commands of a frame. Call it after recordCommandBuffer and submit it before the scene. */
    VkCommandBuffer recordCulling(uint32_t frame, const CullingView& view);
    /** Recreates swapchain-dependent resources after a resize. */
    void recswapchain();
    /** Loads a BC7 texture and returns its ID, or UINT32_MAX on failure. Larger levels follow when they are visible. A file is loaded once. */
    uint32_t loadCachedTextureFromGPU(const std::string& filepath);
    /** Releases a texture while preserving the IDs of other textures. */
    void unloadTextureFromGPU(uint32_t textureID);
    /** Uploads or replaces an R8 font texture and returns its texture ID. */
    uint32_t uploadFontTexture(const void* pixelData, uint32_t width,
                                   uint32_t height,
                                   uint32_t existingTextureID) override;
    /** Uploads object records and their indirect draw commands. */
    void updateObjects(const std::vector<Object>& objects);
    // Replace scene mesh buffers and rebind existing descriptors without losing textures.
    void rebuildScene(std::vector<Object>& objects, const BPP::HudDraw& hud);
    /**
     * Replaces the vertices of one object from the next frame on, without a pause and without a rebuild of the scene.
     * The object must have been uploaded with Object::editing, and the number of vertices must be the same.
     * Position, radius and texture are changed with updateObjects.
     * @return False if rebuildScene is needed.
     */
    bool updateMesh(uint32_t index, const std::vector<Vertex>& vertices);
    /** True once after levels of detail were prepared in the background. The next rebuildScene uses them. */
    bool meshesReady() { return meshLibrary.Poll(); }
    /** Marks objects with translucent textures for the culling pass. */
    void markTranslucent(std::vector<ObjectData>& objects);
    bool hasTranslucent = false;
    /** Tells the streamer how large textures appear in the interface. */
    void requestInterfaceTextures();
    VkRect2D editorViewport{}; // zero extent = entire swapchain
    /** Rebuilds and uploads HUD geometry for the current swapchain extent. */
    void updateHud(const BPP::HudDraw& hud);
    /** Compiles changed shaders and replaces the pipelines. The old ones stay when a shader has an error. */
    bool reloadShaders();
    /** Releases the engine's GPU resources in dependency order. */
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
    /** Groups of draw commands: solid objects, those that appeared after the occlusion test, translucent ones. */
    enum EDrawGroups : uint32_t { DrawSolid = 1, DrawAppeared = 2, DrawTranslucent = 4 };
    void recordScenePass(VkCommandBuffer commandBuffer, uint32_t currentFrame, uint32_t groups = DrawSolid | DrawTranslucent);
    void recordHudPass(VkCommandBuffer commandBuffer, uint32_t currentFrame);
    void createComputePipeline();
    void createCommandPool();
    void createDepthResources();
    void createTransferCommandPool(); 
    void createUniformBuffers();
    void createDescriptorPool();
    void createDescriptorSets();
    /** Points every frame at its region of the object buffer. */
    void bindSceneData();
    /** Takes over changes and results of a frame that the GPU has finished. */
    void beginFrame(VkCommandBuffer commands, uint32_t frame);
    /** Points the culling sets at the depth pyramid, which is replaced with the size of the window. */
    void bindDepthPyramid();
    void updateTextures(VkCommandBuffer commands, uint32_t frame);
    void writeTextures(uint32_t frame, const std::vector<uint32_t>& ids);
    void applyMeshChanges(VkCommandBuffer commands);
    void collectStats(uint32_t frame);
    void decideOcclusion();
    void addConsoleCommands();
    void removeConsoleCommands();
    CullingView lastView;
    int samplerAnisotropy = 0;
    float samplerBias = 0;
    std::vector<std::pair<uint32_t, std::vector<Vertex>>> meshChanges;
    void createFramebuffers();
    void createSwapChainSemaphores();
    void createSyncObjects();
    void createTextureSampler();
    VkCommandBuffer beginSingleTimeCommands();
    void endSingleTimeCommands(VkCommandBuffer commandBuffer);
    void transitionImageLayout(VkCommandBuffer commandBuffer,VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout);
    void copyBufferToImage(VkCommandBuffer commandBuffer,VkBuffer buffer, VkImage image, uint32_t width, uint32_t height);

    void cleanupSwapChain();
    /** Creates a Vulkan image and allocates its backing memory. */
    void createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VkDeviceMemory& imageMemory);
    VkImageView createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags);
    VkFormat findSupportedFormat(const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features);
    QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device);
    bool isDeviceSuitable(VkPhysicalDevice device);
    uint32_t createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory);

};