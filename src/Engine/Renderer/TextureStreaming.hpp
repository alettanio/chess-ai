#pragma once
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Api.hpp"
#include "Engine/Image.hpp"
#include "TextureEngine/TextureChain.hpp"
#include <vulkan/vulkan.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class FFrameUploader;

/** Limits of texture memory. The engine fills them from the console variables. */
struct FTextureSettings {
    double BudgetBytes = 512. * 1024 * 1024;
    float Bias = 0;             ///< Added to every wanted level. 1 halves the size of all textures.
    uint32_t MaxSize = 0;       ///< Largest side in pixels, 0 for no limit.
    bool bStreaming = true;     ///< False loads all levels of every texture.
    bool operator==(const FTextureSettings& o) const { return BudgetBytes == o.BudgetBytes && Bias == o.Bias && MaxSize == o.MaxSize && bStreaming == o.bStreaming; }
};
/** What textures from files need at the moment. */
struct FTextureStats {
    uint32_t Textures = 0;
    uint32_t Loading = 0;           ///< Files that are read or prepared in the background.
    uint64_t ResidentBytes = 0;     ///< Memory of the images on the GPU.
    uint64_t FullBytes = 0;         ///< Memory with all levels.
    uint64_t UploadedBytes = 0;     ///< Everything copied to the GPU since the start.
    float BudgetBias = 0;           ///< Levels given up because the budget is too small.
};

/**
 * Keeps only those levels of a texture on the GPU that its size on the screen needs.
 *
 * Every texture has one image that begins with the largest resident level. A change creates another image, copies the
 * common levels on the GPU and the new ones from a file that was read in the background, and replaces the descriptor of
 * a frame slot when that slot begins. Therefore neither the CPU nor the GPU waits for a texture.
 * Files without smaller levels are shown at once. Their levels are created in the background and kept in
 * build/Cache/textures.
 */
class BPP_ENGINE FTextureStreamer {
public:
    void Create(VkDevice device, ImageHeap& heap, FFrameUploader& uploader, uint32_t frames);
    void Destroy();
    /**
     * @brief Load a file, or use it again. Returns the index of the texture, INVALID_IMAGE on failure.
     * @param numbers The picture contains numbers and not colors, for example normals or roughness. Colors are stored as the eye sees
     * them and become light when they are read. One file can be loaded in both ways.
     */
    uint32 Load(const std::string& path, bool numbers = false);
    /** @brief Give up one use of a texture. True if the image belongs to this class. */
    bool Release(uint32 id, uint64_t frameCounter);

    /** @brief Forget the needs of the last frame. */
    void BeginRequests();
    /** @brief A visible surface shows one repeat of the texture on this number of pixels. */
    void Request(uint32 id, float pixels);
    /** @brief The same for the interface, whose picture is built again only after a change. */
    void BeginInterface();
    void RequestInterface(uint32 id, float pixels);

    /** @brief Choose levels, record copies and collect changed descriptors. Call once when a frame begins. */
    void Update(VkCommandBuffer commands, uint64_t frameCounter, const FTextureSettings& settings);
    /** @brief Images whose descriptor has to be written for a frame slot. The list is empty afterwards. */
    std::vector<uint32> TakeChanged(uint32_t slot);
    /** @brief True once after a texture turned out to be opaque. */
    bool TakeOpacityChanged() { const bool changed = opacityChanged; opacityChanged = false; return changed; }

    bool IsTranslucent(uint32 id) const;
    /** @brief Largest resident level, or -1 for other images. */
    int ResidentLevel(uint32 id) const;
    const FTextureInfo* Info(uint32 id) const;
    const FTextureStats& Stats() const { return stats; }
    /** @brief True if nothing is loading and every texture has the level it needs. */
    bool IsIdle() const { return idle; }
    /** @brief One line per texture: file, resident size, full size, memory. */
    std::vector<std::string> Describe() const;
private:
    struct FLoad;
    struct FTexture;
    void Record(VkCommandBuffer commands, FTexture& texture, uint32_t level, const uint8_t* blocks, uint64_t frameCounter, bool isNew = false);
    void StartLoad(FTexture& texture, uint32_t level);
    uint64_t Bytes(const FTexture& texture, uint32_t level) const;
    VkDevice device = VK_NULL_HANDLE;
    ImageHeap* heap = nullptr;
    FFrameUploader* uploader = nullptr;
    std::unordered_map<uint32, std::shared_ptr<FTexture>> textures;
    std::vector<std::vector<uint32>> changed;
    FTextureStats stats;
    bool opacityChanged = false, idle = true;
};
