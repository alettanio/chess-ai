#include "Engine/Renderer/TextureStreaming.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/CacheFiles.hpp"
#include "Core/Project.hpp"
#include "Engine/Renderer/FrameUploader.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace fs = std::filesystem;

namespace {
/** All of them have blocks of 16 bytes, so files and copies are the same. */
VkFormat FormatOf(const FTextureInfo& info, bool numbers) { return info.bLight ? VK_FORMAT_BC6H_UFLOAT_BLOCK : numbers ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_BC7_SRGB_BLOCK; }
constexpr uint32_t AlwaysResident = 64;         // Levels up to this size stay, so a texture never disappears.
constexpr uint32_t FirstSize = 256;             // Size of the first picture. Larger levels follow when they are needed.
constexpr uint32_t DropDelay = 180;             // Frames before unused levels are removed.
constexpr uint32_t MaxLoads = 4;
constexpr uint64_t UploadPerFrame = 32ull << 20;
constexpr uint64_t CacheBytes = 1024ull << 20;

/** Name for a prepared file. Equal files share one, whatever their names are. */
std::string CachePath(const std::vector<uint8_t>& data) {
    char name[64];
    std::snprintf(name, sizeof name, "textures/%016llx.bc7", static_cast<unsigned long long>(BPP::HashBytes(data.data(), data.size())));
    return FProject::Get().Cache(name);
}
bool WriteFileSafely(const std::string& path, const std::vector<uint8_t>& data) {
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    const auto temporary = path + ".tmp";
    if (!NwxWriteFile(temporary, data.data(), data.size())) return false;
    fs::rename(temporary, path, ec);
    if (ec) { std::error_code ignored; fs::remove(temporary, ignored); }
    return !ec;
}
/** Files are compared by name and time, so a file that was imported again is loaded again. */
std::string Identity(const std::string& path) {
    std::error_code ec;
    std::string file = path, asset;
    BPP::SplitAssetPath(path, file, asset);
    const auto time = fs::last_write_time(fs::u8path(file), ec);
    const auto full = fs::weakly_canonical(fs::u8path(file), ec);
    return (ec ? path : full.u8string()) + ":" + asset + "|" + std::to_string(time.time_since_epoch().count());
}
VkImageMemoryBarrier Barrier(VkImage image, uint32_t levels, VkImageLayout before, VkImageLayout after, VkAccessFlags from, VkAccessFlags to) {
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.oldLayout = before;
    barrier.newLayout = after;
    barrier.srcAccessMask = from;
    barrier.dstAccessMask = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
    return barrier;
}
}

/** Work of a background task. It owns its data, so a texture may disappear before the task ends. */
struct FTextureStreamer::FLoad {
    std::string path;
    FTextureInfo info;
    std::shared_ptr<const std::vector<uint8_t>> memory;     // used instead of the file if there is one
    uint32_t level = 0, count = 0;
    std::vector<uint8_t> blocks;
    bool completed = false, failed = false;
    bool Read() {
        if (!memory) return ReadTextureLevels(path, info, level, count, blocks);
        blocks.clear();
        for (uint32_t i = level; i < level + count; ++i) {
            const auto begin = memory->begin() + ptrdiff_t(info.Levels[i].Offset);
            blocks.insert(blocks.end(), begin, begin + ptrdiff_t(info.Levels[i].Bytes));
        }
        return true;
    }
};
struct FTextureStreamer::FTexture {
    uint32 id = INVALID_IMAGE;
    std::string identity, name, path;
    FTextureInfo info;
    std::shared_ptr<const std::vector<uint8_t>> memory;
    uint32_t uses = 1;
    uint32_t resident = 0;              // largest level on the GPU
    std::vector<uint8_t> first;         // blocks of the first image, until a frame can copy them
    float pixels = 0, interfacePixels = 0;
    float wanted = 0;
    uint32_t unused = 0;                // frames in which the largest level was not needed
    std::shared_ptr<FLoad> load;
    FTask task;
    bool failed = false, numbers = false;
    uint32_t Tail() const {
        uint32_t level = 0;
        while (level + 1 < info.Levels.size() && std::max(info.Levels[level].Width, info.Levels[level].Height) > AlwaysResident) ++level;
        return level;
    }
};

void FTextureStreamer::Create(VkDevice owner, ImageHeap& images, FFrameUploader& uploads, uint32_t frames) {
    device = owner;
    heap = &images;
    uploader = &uploads;
    changed.assign(frames, {});
}
void FTextureStreamer::Destroy() {
    for (auto& [id, texture] : textures) if (texture->load) texture->task.Wait();
    textures.clear();
    changed.clear();
    stats = {};
}

uint32 FTextureStreamer::Load(const std::string& path, bool numbers) {
    const auto identity = Identity(path) + (numbers ? "|numbers" : "");
    for (auto& [id, texture] : textures) if (texture->identity == identity) { ++texture->uses; return id; }
    auto texture = std::make_shared<FTexture>();
    texture->identity = identity;
    texture->name = texture->path = path;
    texture->numbers = numbers;
    if (!ReadTextureInfo(path, texture->info)) {
        LOG_ERR("Texture file is missing, damaged or too short: " + path);
        return INVALID_IMAGE;
    }
    const auto complete = std::make_shared<FLoad>();
    if (!texture->info.IsComplete()) {
        // A file of the old format. Its smaller levels may have been created by an earlier start.
        const auto text = NwxReadFile(path);
        auto data = std::make_shared<std::vector<uint8_t>>(text.begin(), text.end());
        FTextureInfo cached;
        complete->path = CachePath(*data);
        if (ReadTextureInfo(complete->path, cached) && cached.IsComplete() && cached.Width == texture->info.Width && cached.Height == texture->info.Height) {
            texture->path = complete->path;
            texture->info = std::move(cached);
            // Files that are in use stay when the cache is cleaned.
            std::error_code ignored;
            fs::last_write_time(complete->path, fs::file_time_type::clock::now(), ignored);
        } else {
            texture->load = complete;
            texture->load->completed = true;
            texture->load->memory = std::move(data);
        }
    }
    const auto& levels = texture->info.Levels;
    while (texture->resident + 1 < levels.size() && std::max(levels[texture->resident].Width, levels[texture->resident].Height) > FirstSize) ++texture->resident;
    const auto count = uint32_t(levels.size()) - texture->resident;
    if (!ReadTextureLevels(texture->path, texture->info, texture->resident, count, texture->first)) {
        LOG_ERR("Texture file cannot be read: " + path);
        return INVALID_IMAGE;
    }
    texture->id = heap->create(levels[texture->resident].Width, levels[texture->resident].Height, FormatOf(texture->info, numbers), count);
    if (texture->id == INVALID_IMAGE) { LOG_ERR("ImageHeap could not create BC7 image: " + path); return INVALID_IMAGE; }
    if (texture->load) {
        const auto work = texture->load;
        texture->task = FTaskGraph::Run("Texture levels", [work] {
            auto file = CompleteTextureFile(work->memory->data(), work->memory->size(), false);
            work->memory.reset();
            if (file.empty() || !ParseTextureInfo(file.data(), file.size(), file.size(), work->info)) { work->failed = true; return; }
            // Without a writable folder the levels stay in memory.
            if (!WriteFileSafely(work->path, file)) work->memory = std::make_shared<const std::vector<uint8_t>>(std::move(file));
            static std::once_flag once;
            std::call_once(once, [] { BPP::Cache::Trim("textures", CacheBytes); });
        });
    }
    const uint32 id = texture->id;
    LOG_OUT("Texture loaded: " + path + " -> ID " + std::to_string(id), true);
    textures[id] = std::move(texture);
    for (auto& slot : changed) slot.push_back(id);
    return id;
}
bool FTextureStreamer::Release(uint32 id, uint64_t frameCounter) {
    const auto found = textures.find(id);
    if (found == textures.end()) return false;
    if (--found->second->uses) return true;
    textures.erase(found);
    heap->retire(id, frameCounter);
    return true;
}

void FTextureStreamer::BeginRequests() { for (auto& [id, texture] : textures) texture->pixels = 0; }
void FTextureStreamer::Request(uint32 id, float pixels) {
    if (const auto found = textures.find(id); found != textures.end()) found->second->pixels = std::max(found->second->pixels, pixels);
}
void FTextureStreamer::BeginInterface() { for (auto& [id, texture] : textures) texture->interfacePixels = 0; }
void FTextureStreamer::RequestInterface(uint32 id, float pixels) {
    if (const auto found = textures.find(id); found != textures.end()) found->second->interfacePixels = std::max(found->second->interfacePixels, pixels);
}
uint64_t FTextureStreamer::Bytes(const FTexture& texture, uint32_t level) const {
    uint64_t sum = 0;
    for (size_t i = level; i < texture.info.Levels.size(); ++i) sum += texture.info.Levels[i].Bytes;
    return sum;
}

void FTextureStreamer::StartLoad(FTexture& texture, uint32_t level) {
    const auto work = std::make_shared<FLoad>();
    work->path = texture.path;
    work->info = texture.info;
    work->memory = texture.memory;
    work->level = level;
    work->count = texture.resident - level;
    texture.load = work;
    texture.task = FTaskGraph::Run("Texture streaming", [work] { work->failed = !work->Read(); });
}

/** Replace the image by one that begins with another level. blocks holds the levels that are not on the GPU yet. */
void FTextureStreamer::Record(VkCommandBuffer commands, FTexture& texture, uint32_t level, const uint8_t* blocks, uint64_t frameCounter, bool isNew) {
    const auto& levels = texture.info.Levels;
    const uint32_t count = uint32_t(levels.size()) - level;
    // Levels that the old image does not have: all of them for a new one.
    const uint32_t from = isNew ? uint32_t(levels.size()) : std::max(level, texture.resident);
    uint64_t bytes = 0;
    for (uint32_t i = level; i < from; ++i) bytes += levels[i].Bytes;
    FFrameUploader::FPart part;
    if (bytes) {
        part = uploader->Allocate(bytes);
        if (!part.data) return;
        std::memcpy(part.data, blocks, size_t(bytes));
        stats.UploadedBytes += bytes;
    }
    const VkImage old = heap->image(texture.id);
    const uint32_t oldLevels = heap->record(texture.id)->mips;
    if (!isNew) {
        // The commands of this frame still read the old image, so it has to live for one more frame.
        if (!heap->recreate(texture.id, levels[level].Width, levels[level].Height, FormatOf(texture.info, texture.numbers), frameCounter + 1, count)) return;
        for (auto& slot : changed) slot.push_back(texture.id);
    }
    const VkImage image = heap->image(texture.id);
    VkImageMemoryBarrier barriers[2]{Barrier(image, count, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT)};
    if (!isNew) barriers[1] = Barrier(old, oldLevels, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, isNew ? 1 : 2, barriers);
    std::vector<VkBufferImageCopy> uploads;
    std::vector<VkImageCopy> copies;
    VkDeviceSize offset = part.offset;
    for (uint32_t i = level; i < levels.size(); ++i) {
        const VkImageSubresourceLayers target{VK_IMAGE_ASPECT_COLOR_BIT, i - level, 0, 1};
        const VkExtent3D extent{levels[i].Width, levels[i].Height, 1};
        if (i < from) {
            uploads.push_back({offset, 0, 0, target, {0, 0, 0}, extent});
            offset += levels[i].Bytes;
        } else copies.push_back({{VK_IMAGE_ASPECT_COLOR_BIT, i - texture.resident, 0, 1}, {0, 0, 0}, target, {0, 0, 0}, extent});
    }
    if (!uploads.empty()) vkCmdCopyBufferToImage(commands, part.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(uploads.size()), uploads.data());
    if (!copies.empty()) vkCmdCopyImage(commands, old, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size()), copies.data());
    const auto ready = Barrier(image, count, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ready);
    texture.resident = level;
    texture.unused = 0;
    if (isNew) texture.first = {};
}

void FTextureStreamer::Update(VkCommandBuffer commands, uint64_t frameCounter, const FTextureSettings& settings) {
    stats.Textures = uint32_t(textures.size());
    stats.Loading = 0;
    idle = true;
    // First pictures of new textures, then levels that arrived from the disk.
    const uint64_t uploadedBefore = stats.UploadedBytes;
    for (auto& [id, entry] : textures) {
        auto& texture = *entry;
        if (!texture.first.empty()) Record(commands, texture, texture.resident, texture.first.data(), frameCounter, true);
        if (!texture.load || !texture.task.IsDone()) continue;
        if (texture.load->failed) { texture.failed = true; texture.load.reset(); continue; }
        if (stats.UploadedBytes - uploadedBefore > UploadPerFrame) continue;
        const auto load = std::move(texture.load);
        if (load->completed) {
            // The image has one level so far. It is replaced by one with all smaller levels.
            FLoad tail = *load;
            tail.level = 0;
            tail.count = uint32_t(tail.info.Levels.size());
            if (!tail.Read()) { texture.failed = true; continue; }
            texture.path = load->path;
            texture.info = load->info;
            texture.memory = load->memory;
            texture.resident = 0;
            opacityChanged |= !texture.info.bTranslucent;
            // Everything is copied again, as if the texture had just been loaded.
            if (!heap->recreate(id, texture.info.Width, texture.info.Height, FormatOf(texture.info, texture.numbers), frameCounter + 1, tail.count)) { texture.failed = true; continue; }
            texture.first = std::move(tail.blocks);
            for (auto& slot : changed) slot.push_back(id);
            Record(commands, texture, 0, texture.first.data(), frameCounter, true);
        } else if (load->level + load->count == texture.resident) Record(commands, texture, load->level, load->blocks.data(), frameCounter);
    }

    // The level that shows one texel per pixel, before the budget is known.
    for (auto& [id, entry] : textures) {
        auto& texture = *entry;
        const auto& info = texture.info;
        const float pixels = std::max(texture.pixels, texture.interfacePixels);
        const float tail = float(texture.Tail());
        texture.wanted = pixels > 0 ? std::log2(float(std::min(info.Width, info.Height)) / pixels) + settings.Bias : tail;
        if (!settings.bStreaming) texture.wanted = settings.Bias;
    }
    const auto lowest = [&](const FTexture& texture) {
        uint32_t level = 0;
        while (settings.MaxSize && level < texture.Tail() && std::max(texture.info.Levels[level].Width, texture.info.Levels[level].Height) > settings.MaxSize) ++level;
        return float(level);
    };
    const auto choose = [&](const FTexture& texture, float bias) {
        return uint32_t(std::clamp(std::floor(texture.wanted + bias), std::min(lowest(texture), float(texture.Tail())), float(texture.Tail())));
    };
    // Too little memory makes all textures smaller by the same number of levels.
    float bias = 0;
    for (; bias < 16; bias += .5f) {
        double sum = 0;
        for (const auto& [id, texture] : textures) sum += double(Bytes(*texture, choose(*texture, bias)));
        if (sum <= settings.BudgetBytes) break;
    }
    stats.BudgetBias = bias;
    stats.ResidentBytes = stats.FullBytes = 0;
    for (const auto& [id, texture] : textures) stats.ResidentBytes += Bytes(*texture, texture->resident);

    struct FNeed { FTexture* texture; uint32_t level; };
    std::vector<FNeed> needs;
    for (auto& [id, entry] : textures) {
        auto& texture = *entry;
        stats.FullBytes += Bytes(texture, 0);
        if (texture.load) { ++stats.Loading; idle = false; continue; }
        if (texture.failed) continue;
        const uint32_t level = choose(texture, bias);
        if (level < texture.resident) { needs.push_back({&texture, level}); texture.unused = 0; continue; }
        if (level == texture.resident) { texture.unused = 0; continue; }
        // Levels are removed late, because an object often comes back, but at once when memory is short.
        const bool pressed = double(stats.ResidentBytes) > settings.BudgetBytes || float(texture.resident) < lowest(texture);
        const uint32_t kept = choose(texture, bias - .25f);
        if (!pressed && (kept <= texture.resident || ++texture.unused < DropDelay)) { idle = idle && kept <= texture.resident; continue; }
        const uint64_t before = Bytes(texture, texture.resident);
        Record(commands, texture, pressed ? level : kept, nullptr, frameCounter);
        stats.ResidentBytes -= before - Bytes(texture, texture.resident);
    }
    if (!needs.empty()) idle = false;
    std::sort(needs.begin(), needs.end(), [](const FNeed& a, const FNeed& b) { return a.texture->resident - a.level > b.texture->resident - b.level; });
    for (const auto& need : needs) {
        if (stats.Loading >= MaxLoads) break;
        StartLoad(*need.texture, need.level);
        ++stats.Loading;
    }
}
std::vector<uint32> FTextureStreamer::TakeChanged(uint32_t slot) {
    std::vector<uint32> list;
    if (slot < changed.size()) list.swap(changed[slot]);
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
    return list;
}
bool FTextureStreamer::IsTranslucent(uint32 id) const { const auto found = textures.find(id); return found != textures.end() && found->second->info.bTranslucent; }
int FTextureStreamer::ResidentLevel(uint32 id) const { const auto found = textures.find(id); return found == textures.end() ? -1 : int(found->second->resident); }
const FTextureInfo* FTextureStreamer::Info(uint32 id) const { const auto found = textures.find(id); return found == textures.end() ? nullptr : &found->second->info; }
std::vector<std::string> FTextureStreamer::Describe() const {
    std::vector<std::string> lines;
    for (const auto& [id, texture] : textures) {
        const auto& level = texture->info.Levels[texture->resident];
        char text[160];
        std::snprintf(text, sizeof text, "  %ux%u of %ux%u  %.2f MB%s", level.Width, level.Height, texture->info.Width, texture->info.Height, double(Bytes(*texture, texture->resident)) / (1 << 20), texture->load ? "  loading" : "");
        lines.push_back(std::to_string(id) + "  " + texture->name + text);
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}
