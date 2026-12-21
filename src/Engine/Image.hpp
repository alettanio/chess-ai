#pragma once
#include <vulkan/vulkan.h>
#include <vector>
#include <mutex>
#include <stdexcept>

struct ImageAlloc {
    VkDeviceMemory memory = VK_NULL_HANDLE; // blok, nie zwalniać ręcznie
    VkDeviceSize   offset = 0;
    VkDeviceSize   size   = 0;
    uint32_t       block  = UINT32_MAX;
};
struct HeapRange { VkDeviceSize offset, size; };
struct ImageHeapBlock {
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize   size = 0;
    uint32_t       typeIndex = 0;
    std::vector<HeapRange> freeRanges; // posortowane po offset
};

class ImageArena {
public:
    void init(VkPhysicalDevice phys, VkDevice dev, VkDeviceSize blockSize = 64ull * 1024 * 1024) {
        physicalDevice = phys;
        device = dev;
        defaultBlockSize = blockSize;
        vkGetPhysicalDeviceMemoryProperties(phys, &memProps);
    }

    // Binduje już utworzony VkImage do wspólnego bloku pamięci.
    ImageAllocation bindImage(VkImage image,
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

        // brak miejsca -> nowy blok
        Block nb{};
        nb.typeIndex = typeIndex;
        nb.size = req.size > defaultBlockSize ? req.size : defaultBlockSize;

        VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        ai.allocationSize  = nb.size;
        ai.memoryTypeIndex = typeIndex;
        if (vkAllocateMemory(device, &ai, nullptr, &nb.memory) != VK_SUCCESS)
            throw std::runtime_error("ImageArena: vkAllocateMemory failed");

        if (vkBindImageMemory(device, image, nb.memory, 0) != VK_SUCCESS)
            throw std::runtime_error("vkBindImageMemory failed");

        nb.used = req.size;
        blocks.push_back(nb);
        return { nb.memory, 0, req.size };
    }

    // Wołać PO zniszczeniu wszystkich obrazów, a PRZED vkDestroyDevice.
    void destroy() {
        for (auto& b : blocks) vkFreeMemory(device, b.memory, nullptr);
        blocks.clear();
    }

    size_t blockCount() const { return blocks.size(); }

private:
    struct Block {
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize   size = 0;
        VkDeviceSize   used = 0;
        uint32_t       typeIndex = 0;
    };

    static VkDeviceSize alignUp(VkDeviceSize v, VkDeviceSize a) {
        return (v + a - 1) & ~(a - 1);
    }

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