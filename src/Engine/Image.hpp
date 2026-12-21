#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <utility>
#include "Core/Containers/array.hpp"
#include "Core/Logger.hpp"

constexpr uint32 INVALID_IMAGE = UINT32_MAX;

struct ImageAlloc {
    VkDeviceMemory memory = VK_NULL_HANDLE;  // wspólny blok, NIE zwalniać ręcznie
    VkDeviceSize   offset = 0;
    VkDeviceSize   size   = 0;
    uint32         block  = UINT32_MAX;
};

struct HeapRange {
    VkDeviceSize offset = 0;
    VkDeviceSize size   = 0;
};

struct ImageHeapBlock {
    VkDeviceMemory    memory = VK_NULL_HANDLE; // null = slot pusty, do ponownego użycia
    VkDeviceSize      size = 0;
    VkDeviceSize      freeBytes = 0;
    uint32            typeIndex = 0;
    TArray<HeapRange> freeRanges;              // posortowane po offset
};

// Wszystko, co trzeba wiedzieć o obrazie (przeniesienie, odtworzenie, debug).
struct ImageRecord {
    VkImage     image  = VK_NULL_HANDLE;
    VkImageView view   = VK_NULL_HANDLE;
    ImageAlloc  alloc;
    uint32      width  = 0;
    uint32      height = 0;
    VkFormat    format = VK_FORMAT_UNDEFINED;
};

struct RetiredImage {
    VkImage     image  = VK_NULL_HANDLE;
    VkImageView view   = VK_NULL_HANDLE;
    ImageAlloc  alloc;
    uint32      handle = INVALID_IMAGE;  // slot wraca do puli dopiero po zniszczeniu
    uint64_t    frame  = 0;
};

class ImageHeap {
public:
    // Wołać raz, po utworzeniu logicznego urządzenia.
    void init(VkPhysicalDevice phys, VkDevice dev, uint32 framesInFlight,
              uint32 reserveSlots = 256,
              VkDeviceSize blockSize = 64ull * 1024 * 1024)
    {
        device      = dev;
        framesDelay = framesInFlight;
        blockBytes  = blockSize;
        vkGetPhysicalDeviceMemoryProperties(phys, &memProps);

        // Szablon obrazu: później zmieniają się tylko extent i format.
        imageInfo = {};
        imageInfo.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType     = VK_IMAGE_TYPE_2D;
        imageInfo.extent.depth  = 1;
        imageInfo.mipLevels     = 1;
        imageInfo.arrayLayers   = 1;
        imageInfo.tiling        = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage         = VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                  VK_IMAGE_USAGE_SAMPLED_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // pod przenoszenie/odczyt
        imageInfo.samples       = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;

        // Szablon view (swizzle IDENTITY == 0, więc zerowanie wystarcza).
        viewInfo = {};
        viewInfo.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.layerCount = 1;

        records.reserve(static_cast<int32>(reserveSlots));
    }

    // Tworzy obraz i zwraca uchwyt (== ID tekstury / indeks w bindless).
    uint32 create(uint32 w, uint32 h, VkFormat fmt) {
        ImageRecord rec;
        if (!make(w, h, fmt, rec)) return INVALID_IMAGE;
        const uint32 handle = takeSlot();
        if (handle == INVALID_IMAGE) { destroyResources(rec.image, rec.view, rec.alloc); return INVALID_IMAGE; }
        records[I(handle)] = rec;
        return handle;
    }

    // Podmienia obraz pod tym samym uchwytem. Stary idzie do odroczonego niszczenia.
    bool recreate(uint32 handle, uint32 w, uint32 h, VkFormat fmt, uint64_t frame) {
        if (!isValid(handle)) return false;
        ImageRecord nr;
        if (!make(w, h, fmt, nr)) return false;
        ImageRecord& old = records[I(handle)];
        pushRetired(old, INVALID_IMAGE, frame);   // slot zostaje żywy
        old = nr;
        return true;
    }

    // Zwalnia uchwyt: zasoby zostaną zniszczone po framesInFlight klatkach.
    void retire(uint32 handle, uint64_t frame) {
        if (!isValid(handle)) return;
        pushRetired(records[I(handle)], handle, frame);
        records[I(handle)] = ImageRecord{};
    }

    // Wołać raz na klatkę z licznikiem klatek.
    void collect(uint64_t frame) {
        for (int32 i = retired.num() - 1; i >= 0; --i) {
            RetiredImage& r = retired[i];
            if (frame < r.frame + framesDelay) continue;
            destroyResources(r.image, r.view, r.alloc);
            if (r.handle != INVALID_IMAGE) freeSlots.add(r.handle);
            retired.removeatswap(i);
        }
    }

    // Natychmiast. Tylko gdy GPU na pewno nie używa obrazu (np. po vkDeviceWaitIdle).
    void destroy(uint32 handle) {
        if (!isValid(handle)) return;
        ImageRecord& r = records[I(handle)];
        destroyResources(r.image, r.view, r.alloc);
        r = ImageRecord{};
        freeSlots.add(handle);
    }

    // Oddaje sterownikowi bloki w całości puste (keepEmpty zostaje jako zapas).
    void trim(uint32 keepEmpty = 1) {
        uint32 kept = 0;
        for (ImageHeapBlock& b : blocks) {
            if (b.memory == VK_NULL_HANDLE) continue;
            if (b.freeRanges.num() != 1 || b.freeRanges[0].size != b.size) continue;
            if (kept < keepEmpty) { ++kept; continue; }
            vkFreeMemory(device, b.memory, nullptr);
            b.memory = VK_NULL_HANDLE;
            b.size = 0;
            b.freeBytes = 0;
            b.freeRanges.reset();
        }
    }

    // Po vkDeviceWaitIdle, przed vkDestroyDevice.
    void shutdown() {
        for (ImageRecord& r : records)
            if (r.image != VK_NULL_HANDLE) destroyResources(r.image, r.view, r.alloc);
        for (RetiredImage& r : retired)
            destroyResources(r.image, r.view, r.alloc);
        for (ImageHeapBlock& b : blocks)
            if (b.memory != VK_NULL_HANDLE) vkFreeMemory(device, b.memory, nullptr);
        records.empty();
        retired.empty();
        freeSlots.empty();
        blocks.empty();
    }

    // --- dostęp ---
    bool isValid(uint32 h) const {
        return h < static_cast<uint32>(records.num()) && records[I(h)].image != VK_NULL_HANDLE;
    }
    VkImage     image(uint32 h) const { return isValid(h) ? records[I(h)].image : VK_NULL_HANDLE; }
    VkImageView view(uint32 h)  const { return isValid(h) ? records[I(h)].view  : VK_NULL_HANDLE; }
    // Wskaźnik ważny tylko do następnego create/recreate. Trwale trzymaj uchwyt.
    const ImageRecord* record(uint32 h) const { return isValid(h) ? &records[I(h)] : nullptr; }
    int32 slotCount() const { return records.num(); }  // do pętli po wszystkich uchwytach

    // --- statystyki ---
    int32 blockCount() const {
        int32 n = 0;
        for (const ImageHeapBlock& b : blocks) if (b.memory != VK_NULL_HANDLE) ++n;
        return n;
    }
    VkDeviceSize reservedBytes() const {
        VkDeviceSize s = 0;
        for (const ImageHeapBlock& b : blocks) s += b.size;
        return s;
    }
    VkDeviceSize usedBytes() const {
        VkDeviceSize s = 0;
        for (const ImageHeapBlock& b : blocks) s += b.size - b.freeBytes;
        return s;
    }

private:
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};
    VkImageCreateInfo     imageInfo{};
    VkImageViewCreateInfo viewInfo{};
    VkDeviceSize blockBytes = 0;
    uint32 framesDelay = 3;

    TArray<ImageHeapBlock> blocks;
    TArray<ImageRecord>    records;     // indeks == uchwyt
    TArray<uint32>         freeSlots;   // stos wolnych uchwytów
    TArray<RetiredImage>   retired;

    static int32 I(uint32 v) { return static_cast<int32>(v); }
    static VkDeviceSize alignUp(VkDeviceSize v, VkDeviceSize a) { return (v + a - 1) & ~(a - 1); }

    static void insertAt(TArray<HeapRange>& arr, int32 index, HeapRange v) {
        if (!arr.add(v)) return;
        for (int32 i = arr.num() - 1; i > index; --i) arr[i] = arr[i - 1];
        arr[index] = v;
    }

    uint32 takeSlot() {
        if (freeSlots.num() > 0) {
            const uint32 h = freeSlots.last();
            freeSlots.pop();
            return h;
        }
        if (!records.add(ImageRecord{})) return INVALID_IMAGE;
        return static_cast<uint32>(records.num() - 1);
    }

    void pushRetired(const ImageRecord& r, uint32 handle, uint64_t frame) {
        RetiredImage ri;
        ri.image = r.image; ri.view = r.view; ri.alloc = r.alloc;
        ri.handle = handle; ri.frame = frame;
        if (!retired.add(ri)) {
            // brak pamięci na kolejkę: bezpieczniej poczekać na GPU niż zrobić use-after-free
            vkDeviceWaitIdle(device);
            destroyResources(r.image, r.view, r.alloc);
            if (handle != INVALID_IMAGE) freeSlots.add(handle);
        }
    }

    void destroyResources(VkImage img, VkImageView v, ImageAlloc& a) {
        if (v   != VK_NULL_HANDLE) vkDestroyImageView(device, v, nullptr);
        if (img != VK_NULL_HANDLE) vkDestroyImage(device, img, nullptr);
        release(a);
    }

    // Tworzy image + bind w stercie + view. Zmienia tylko extent/format szablonu.
    bool make(uint32 w, uint32 h, VkFormat fmt, ImageRecord& out) {
        imageInfo.extent.width  = w;
        imageInfo.extent.height = h;
        imageInfo.format        = fmt;

        VkImage img = VK_NULL_HANDLE;
        if (vkCreateImage(device, &imageInfo, nullptr, &img) != VK_SUCCESS) {
            LOG_ERR("ImageHeap: vkCreateImage failed");
            return false;
        }
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, img, &req);

        ImageAlloc a;
        if (!suballocate(req, a)) {
            LOG_ERR("ImageHeap: suballocate failed");
            vkDestroyImage(device, img, nullptr);
            return false;
        }
        if (vkBindImageMemory(device, img, a.memory, a.offset) != VK_SUCCESS) {
            LOG_ERR("ImageHeap: vkBindImageMemory failed");
            release(a);
            vkDestroyImage(device, img, nullptr);
            return false;
        }
        viewInfo.image  = img;
        viewInfo.format = fmt;
        VkImageView v = VK_NULL_HANDLE;
        if (vkCreateImageView(device, &viewInfo, nullptr, &v) != VK_SUCCESS) {
            LOG_ERR("ImageHeap: vkCreateImageView failed");
            release(a);
            vkDestroyImage(device, img, nullptr);
            return false;
        }
        out.image = img; out.view = v; out.alloc = a;
        out.width = w; out.height = h; out.format = fmt;
        return true;
    }

    uint32 findDeviceLocalType(uint32 typeBits) const {
        for (uint32 i = 0; i < memProps.memoryTypeCount; ++i)
            if ((typeBits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
                return i;
        return UINT32_MAX;
    }

    // Wycina kawałek z wolnych zakresów jednego bloku (first-fit).
    bool tryBlock(uint32 b, const VkMemoryRequirements& req, ImageAlloc& out) {
        ImageHeapBlock& blk = blocks[I(b)];
        for (int32 f = 0; f < blk.freeRanges.num(); ++f) {
            const HeapRange r = blk.freeRanges[f];
            const VkDeviceSize rEnd  = r.offset + r.size;
            const VkDeviceSize start = alignUp(r.offset, req.alignment);
            const VkDeviceSize end   = start + req.size;
            if (end > rEnd) continue;

            const bool left  = start > r.offset;
            const bool right = end < rEnd;
            if (left && right) {
                blk.freeRanges[f].size = start - r.offset;
                insertAt(blk.freeRanges, f + 1, HeapRange{ end, rEnd - end });
            } else if (left) {
                blk.freeRanges[f].size = start - r.offset;
            } else if (right) {
                blk.freeRanges[f] = HeapRange{ end, rEnd - end };
            } else {
                blk.freeRanges.removeat(f);
            }
            blk.freeBytes -= req.size;
            out.memory = blk.memory; out.offset = start; out.size = req.size; out.block = b;
            return true;
        }
        return false;
    }

    // Jedyne miejsce, gdzie wołamy vkAllocateMemory.
    uint32 addBlock(uint32 type, VkDeviceSize size) {
        VkMemoryAllocateInfo ai{};
        ai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.allocationSize  = size;
        ai.memoryTypeIndex = type;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        if (vkAllocateMemory(device, &ai, nullptr, &mem) != VK_SUCCESS) return UINT32_MAX;

        int32 idx = -1;
        for (int32 i = 0; i < blocks.num(); ++i)
            if (blocks[i].memory == VK_NULL_HANDLE) { idx = i; break; }   // reuse po trim()
        if (idx < 0) {
            if (!blocks.add(ImageHeapBlock{})) { vkFreeMemory(device, mem, nullptr); return UINT32_MAX; }
            idx = blocks.num() - 1;
        }
        ImageHeapBlock& b = blocks[idx];
        b.memory = mem; b.size = size; b.freeBytes = size; b.typeIndex = type;
        b.freeRanges.reset();
        b.freeRanges.add(HeapRange{ 0, size });
        return static_cast<uint32>(idx);
    }

    bool suballocate(const VkMemoryRequirements& req, ImageAlloc& out) {
        const uint32 type = findDeviceLocalType(req.memoryTypeBits);
        if (type == UINT32_MAX) return false;

        for (int32 b = 0; b < blocks.num(); ++b) {
            const ImageHeapBlock& blk = blocks[b];
            if (blk.memory == VK_NULL_HANDLE || blk.typeIndex != type || blk.freeBytes < req.size) continue;
            if (tryBlock(static_cast<uint32>(b), req, out)) return true;
        }
        const VkDeviceSize size = req.size > blockBytes ? req.size : blockBytes;
        const uint32 nb = addBlock(type, size);
        return nb != UINT32_MAX && tryBlock(nb, req, out);
    }

    // Oddaje zakres do puli (zakresy posortowane, scalanie z sąsiadami).
    void release(ImageAlloc& a) {
        if (a.memory == VK_NULL_HANDLE || a.block >= static_cast<uint32>(blocks.num())) { a = ImageAlloc{}; return; }
        ImageHeapBlock& blk = blocks[I(a.block)];
        TArray<HeapRange>& r = blk.freeRanges;

        int32 i = 0;
        while (i < r.num() && r[i].offset < a.offset) ++i;
        insertAt(r, i, HeapRange{ a.offset, a.size });
        blk.freeBytes += a.size;

        if (i + 1 < r.num() && r[i].offset + r[i].size == r[i + 1].offset) {
            r[i].size += r[i + 1].size;
            r.removeat(i + 1);
        }
        if (i > 0 && r[i - 1].offset + r[i - 1].size == r[i].offset) {
            r[i - 1].size += r[i].size;
            r.removeat(i);
        }
        a = ImageAlloc{};
    }
};