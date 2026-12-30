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
#include "Engine/Renderer/LodVertices.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include "Engine/Renderer/Particles.hpp"
#include "Engine/Renderer/OcclusionCuller.hpp"
#include "Engine/Renderer/SceneTargets.hpp"
#include "Engine/Renderer/ShadowMaps.hpp"
#include "Engine/Renderer/TextureStreaming.hpp"
#include "Core/Core.h"

struct UniformBufferObject {
    glm::mat4 view;
    glm::mat4 proj;
    glm::vec4 lightPositionRange[8]{};
    glm::vec4 lightColorPower[8]{};
    glm::ivec4 sceneInfo{0, -1, 0, 0}; // light count, preview camera index, 1 + index of an object to hide, view mode
    glm::vec4 shading{0.18f, 1.0f, 0.24f, 0.0f}; // ambient light, exposure, strength of the selection color, 1 for soft highlights
    glm::vec4 sunDirection{.5f, 1.f, .3f, 1.f};  // towards the sun, w strength
    glm::vec4 sunColor{1.f};                     // w: 1 only shines while there are no lamps
    glm::vec4 skyTop{.12f, .28f, .62f, 0.f};     // w: 1 when the sky is visible
    glm::vec4 skyHorizon{.62f, .74f, .85f, 1.2f}; // w: size of the sun in degrees
    glm::vec4 skyGround{.16f, .15f, .14f, 0.f};
    glm::vec4 fogColor{.6f, .7f, .8f, 0.f};      // w density
    glm::vec4 fogShape{0.f};                     // height where it begins to thin out, how fast, 1 to use the color of the horizon
    // Filled by BppEngine::setFrameUniforms.
    glm::vec4 eye{0.f};
    glm::mat4 shadowMatrix[4]{};
    glm::vec4 shadowEnd{0.f};
    glm::vec4 shadowInfo{0.f};                   // cascades, softness, strength, 1 / size
};
static_assert(sizeof(UniformBufferObject) == 832, "UniformBufferObject must match scene.glsl");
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
    std::vector<VkImageView> swapChainImageViews;
    std::vector<VkImage> swapChainImages;
    VkFormat swapChainImageFormat;
    VkExtent2D swapChainExtent;
    VkDescriptorSetLayout descriptorSetLayout;
    VkPipelineLayout graphicspipelineLayout = VK_NULL_HANDLE;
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
    /** Vertices for smooth levels of detail. */
    FLodVertices lodVertices;
    /** Shapes on top of the scene, used by Edit Mode. */
    FSceneOverlay overlay;
    /** Fire, smoke and sparks. UWorld fills the list during Play. */
    FParticleRenderer particles;
    /** Counted by the culling pass itself, so it costs almost nothing. */
    bool collectSceneStats = true;
    SceneStats sceneStats;
    VkCommandPool commandPool;
    std::vector<VkCommandBuffer> commandBuffers;
    VkDescriptorPool descriptorPool;
    std::vector<VkDescriptorSet> descriptorSets;
    EAntiAliasingMode aaMode = EAntiAliasingMode::Scene;
    /** Change it and set Event::WindowResize to build a new swapchain. */
    EPresentMode presentMode = EPresentMode::Automatic;
    glm::vec3 clearColor{0.012f, 0.016f, 0.023f};
    /** Images of the scene with anti-aliasing and render scale, see r.MSAA, r.FXAA, r.RenderScale and r.DynamicResolution. */
    FSceneTargets targets;
    FShadowMaps shadows;
    MsaaPass msaa;

    std::vector<VkBuffer> uniformBuffers;
    std::vector<VkDeviceMemory> uniformBuffersMemory;
    std::vector<void*> uniformBuffersMapped;

    std::vector<VkSemaphore> imageAvailableSemaphores;
    std::vector<VkFence> inFlightFences;
    std::vector<VkSemaphore> renderFinishedSemaphores;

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
    /** Records the scene, the pass that shows it, and the interface for one swapchain image. */
    void recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t currentFrame);
    /** Writes camera, light and sky of a frame, and decides which shadow maps are drawn. Call it before recordCommandBuffer. */
    void setFrameUniforms(uint32_t frame, UniformBufferObject ubo);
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
    /**
     * Takes over changed Object::lod values: distances, bias, forced level and largest distance.
     * @return False if other levels are needed, or if objects were added or removed. rebuildScene is needed then.
     */
    bool updateLodSettings(const std::vector<Object>& objects);
    /**
     * Level of an object for the camera of the last frame, or -1 if it is hidden, too small or too far away. It does not
     * look for objects outside of the view or behind others. Close to a limit the GPU may still draw the neighbouring level.
     */
    int currentLod(uint32_t index) const;
    /** The levels that are drawn for an object. Null for an unknown one. Large meshes have only one until the others are ready. */
    const BPP::Mesh::Cooked* drawnMesh(uint32_t index) const { return index < objbuffers.meshes.size() ? objbuffers.meshes[index].get() : nullptr; }
    /** True after levels of detail were prepared in the background, or when the console or a game changed how they are made. The next rebuildScene uses them. */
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
    void createDescriptorSetLayout();
    void createGraphicsPipeline();
    void createHudPipeline();
    /** Groups of draw commands: solid objects, those that appeared after the occlusion test, translucent ones. */
    enum EDrawGroups : uint32_t { DrawSolid = 1, DrawAppeared = 2, DrawTranslucent = 4 };
    void recordScenePass(VkCommandBuffer commandBuffer, uint32_t currentFrame, uint32_t groups = DrawSolid | DrawTranslucent);
    void createLightLayout();
    void createLightSets();
    void bindShadowMap();
    void recordShadows(VkCommandBuffer commandBuffer, uint32_t currentFrame);
    VkDescriptorSetLayout lightSetLayout = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> lightSets, shadowSets;
    FShadowCascades cascades;
    glm::uvec2 shadowRequest{0};
    glm::vec3 shadowSun{0};
    uint32_t shadowMask = 0;
    bool skyVisible = false;
    glm::vec3 frameEye{0}, frameForward{0, 0, -1};
    std::vector<std::pair<float, uint32_t>> translucent;
    /** Only depth, the scene after it, and the sky behind everything. */
    VkPipeline depthPipeline = VK_NULL_HANDLE, equalPipeline = VK_NULL_HANDLE, skyPipeline = VK_NULL_HANDLE;
    void destroyScenePipelines();
    void drawSceneOutput(VkCommandBuffer commandBuffer, VkRect2D area);
    void recordHudPass(VkCommandBuffer commandBuffer, uint32_t currentFrame);
    void createComputePipeline();
    void createCommandPool();
    /** Creates the images of the scene again, for a new window size, other anti-aliasing or render scale. */
    void resizeTargets();
    /** Takes over changed console variables of the image quality and chooses the scale of dynamic resolution. */
    void updateQuality();
    /** The area of the scene in the window. */
    VkRect2D sceneArea() const;
    VkFormat depthFormat() { return findSupportedFormat({VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT); }
    uint32_t scaleFrames = 0;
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
    /** Follows the console variables for levels of detail. */
    void refreshLods();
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