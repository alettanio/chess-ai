/**
 * @file Image.hpp
 * @brief Vulkan image memory-arena utilities.
 */
#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <vector>

/**
 * @brief Describes a region of device memory bound to an image.
 * @remarks The arena owns the memory block; callers must not free it directly.
 */
struct ImageAlloc {
    VkDeviceMemory memory = VK_NULL_HANDLE; ///< Device-memory block owned by the arena.
    VkDeviceSize offset = 0;                ///< Byte offset of the image within the block.
    VkDeviceSize size = 0;                  ///< Size of the image allocation in bytes.
    uint32_t block = UINT32_MAX;            ///< Optional block identifier.
};

/**
 * @brief Represents a free range within a device-memory block.
 */
struct HeapRange {
    VkDeviceSize offset; ///< Start of the free range.
    VkDeviceSize size;   ///< Length of the free range in bytes.
};

/**
 * @brief Describes a reusable device-memory block and its free ranges.
 */
struct ImageHeapBlock {
    VkDeviceMemory memory = VK_NULL_HANDLE; ///< Backing device-memory allocation.
    VkDeviceSize size = 0;                  ///< Total block size in bytes.
    uint32_t typeIndex = 0;                 ///< Vulkan memory-type index.
    std::vector<HeapRange> freeRanges;      ///< Free ranges sorted by offset.
};

/**
 * @brief Allocates and binds Vulkan images from reusable device-memory blocks.
 *
 * The arena reuses compatible memory blocks and allocates a new block when
 * the requested image does not fit into an existing one.
 */
class ImageArena {
public:
    /**
     * @brief Initializes the arena with a physical device and logical device.
     * @param phys Physical device used to query memory properties.
     * @param dev Logical device used for memory allocation and image binding.
     * @param blockSize Default size of a newly allocated memory block in bytes.
     * @remarks Call after creating the logical device and before binding images.
     */
    void init(VkPhysicalDevice phys, VkDevice dev, VkDeviceSize blockSize = 64ull * 1024 * 1024) {
        physicalDevice = phys;
        device = dev;
        defaultBlockSize = blockSize;
        vkGetPhysicalDeviceMemoryProperties(phys, &memProps);
    }

    /**
     * @brief Binds an existing VkImage to a compatible arena memory block.
     * @param image Vulkan image to bind.
     * @param props Required Vulkan memory-property flags.
     * @return Description of the bound image allocation.
     * @throws std::runtime_error If no compatible memory type exists or Vulkan binding/allocation fails.
     * @remarks The returned memory block remains owned by the arena.
     */
    ImageAlloc bindImage(VkImage image,
                         VkMemoryPropertyFlags props = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
        std::lock_guard<std::mutex> lock(mtx);

        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device, image, &req);
        uint32_t typeIndex = findMemoryType(req.memoryTypeBits, props);

        for (auto& b : blocks) {
            if (b.typeIndex != typeIndex) continue;
            VkDeviceSize offset = alignUp(b.used, req.alignment);
            if (offset + req.size <= b.size) {
                if (vkBindImageMemory(device, image, b.memory, offset) != VK_SUCCESS)
                    throw std::runtime_error("vkBindImageMemory failed");
                b.used = offset + req.size;
                return { b.memory, offset, req.size };
            }
        }

        // No space remains in an existing block; allocate a new one.
        Block nb{};
        nb.typeIndex = typeIndex;
        nb.size = req.size > defaultBlockSize ? req.size : defaultBlockSize;

        VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        ai.allocationSize = nb.size;
        ai.memoryTypeIndex = typeIndex;
        if (vkAllocateMemory(device, &ai, nullptr, &nb.memory) != VK_SUCCESS)
            throw std::runtime_error("ImageArena: vkAllocateMemory failed");

        if (vkBindImageMemory(device, image, nb.memory, 0) != VK_SUCCESS)
            throw std::runtime_error("vkBindImageMemory failed");

        nb.used = req.size;
        blocks.push_back(nb);
        return { nb.memory, 0, req.size };
    }

    /**
     * @brief Frees all device-memory blocks owned by the arena.
     * @remarks Call after all images are destroyed and before vkDestroyDevice.
     */
    void destroy() {
        for (auto& b : blocks) vkFreeMemory(device, b.memory, nullptr);
        blocks.clear();
    }

    /**
     * @brief Returns the number of memory blocks currently owned by the arena.
     * @return Number of allocated memory blocks.
     */
    size_t blockCount() const { return blocks.size(); }

private:
    /**
     * @brief Internal state for one device-memory block.
     */
    struct Block {
        VkDeviceMemory memory = VK_NULL_HANDLE; ///< Backing memory allocation.
        VkDeviceSize size = 0;                  ///< Total block size in bytes.
        VkDeviceSize used = 0;                  ///< Number of bytes already used.
        uint32_t typeIndex = 0;                 ///< Vulkan memory-type index.
    };

    /**
     * @brief Aligns a value up to the requested alignment.
     * @param value Value to align.
     * @param alignment Power-of-two alignment requirement.
     * @return Aligned value.
     */
    static VkDeviceSize alignUp(VkDeviceSize value, VkDeviceSize alignment) {
        return (value + alignment - 1) & ~(alignment - 1);
    }

    /**
     * @brief Finds a Vulkan memory type satisfying the requested properties.
     * @param bits Memory-type bit mask reported by Vulkan.
     * @param props Required memory-property flags.
     * @return Index of a suitable memory type.
     * @throws std::runtime_error If no compatible memory type exists.
     */
    uint32_t findMemoryType(uint32_t bits, VkMemoryPropertyFlags props) const {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
            if ((bits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & props) == props)
                return i;
        throw std::runtime_error("ImageArena: no suitable memory type");
    }

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};
    VkDeviceSize defaultBlockSize = 0;
    std::vector<Block> blocks;
    std::mutex mtx;
};
