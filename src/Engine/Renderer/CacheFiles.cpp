#include "Engine/Renderer/CacheFiles.hpp"
#include "Core/Project.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace BPP::Cache {
namespace fs = std::filesystem;
namespace {
fs::path Folder() { return fs::u8path(FProject::Get().Cache()); }
struct Header { uint32_t magic = 0x43505042, version = 1; uint64_t key = 0, bytes = 0, check = 0; };

uint64_t Check(const char* data, size_t bytes) {
    uint64_t hash = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < bytes; ++i) hash = (hash ^ static_cast<unsigned char>(data[i])) * 0x100000001B3ull;
    return hash;
}
// The driver, its version and the device decide whether compiled pipelines can be used.
uint64_t DeviceKey(VkPhysicalDevice physical) {
    VkPhysicalDeviceProperties p{};
    vkGetPhysicalDeviceProperties(physical, &p);
    std::string text(reinterpret_cast<const char*>(p.pipelineCacheUUID), VK_UUID_SIZE);
    for (const uint32_t part : {p.vendorID, p.deviceID, p.driverVersion}) text += std::to_string(part) + "/";
    return Hash(text);
}
}
uint64_t Hash(const std::string& text, uint64_t seed) {
    for (const unsigned char c : text) seed = (seed ^ c) * 0x100000001B3ull;
    return seed;
}
bool Load(const std::string& name, uint64_t key, std::vector<char>& data) {
    std::ifstream file(Folder() / name, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const auto size = uint64_t(file.tellg());
    Header header;
    file.seekg(0);
    if (size < sizeof header || !file.read(reinterpret_cast<char*>(&header), sizeof header)) return false;
    if (header.magic != Header{}.magic || header.version != Header{}.version || header.key != key || header.bytes != size - sizeof header) return false;
    std::vector<char> content(size_t(header.bytes));
    if (!file.read(content.data(), std::streamsize(content.size())) || Check(content.data(), content.size()) != header.check) return false;
    data = std::move(content);
    return true;
}
bool Save(const std::string& name, uint64_t key, const void* data, size_t bytes) {
    std::error_code ec;
    const auto target = Folder() / name;
    fs::create_directories(target.parent_path(), ec);
    auto temporary = target;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary);
        Header header;
        header.key = key;
        header.bytes = bytes;
        header.check = Check(static_cast<const char*>(data), bytes);
        file.write(reinterpret_cast<const char*>(&header), sizeof header);
        file.write(static_cast<const char*>(data), std::streamsize(bytes));
        if (!file) return false;
    }
    fs::rename(temporary, target, ec);
    if (ec) { std::error_code ignored; fs::remove(temporary, ignored); }
    return !ec;
}
void Trim(const std::string& folder, uint64_t bytes) {
    struct Entry { fs::path path; fs::file_time_type time; uint64_t size; };
    std::vector<Entry> files;
    uint64_t sum = 0;
    std::error_code ec;
    for (fs::directory_iterator it(Folder() / folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ignored;
        if (!it->is_regular_file(ignored)) continue;
        files.push_back({it->path(), it->last_write_time(ignored), it->file_size(ignored)});
        sum += files.back().size;
    }
    if (sum <= bytes) return;
    std::sort(files.begin(), files.end(), [](const Entry& a, const Entry& b) { return a.time < b.time; });
    for (const auto& file : files) {
        if (sum <= bytes * 3 / 4) break;
        std::error_code ignored;
        if (fs::remove(file.path, ignored)) sum -= file.size;
    }
}
VkPipelineCache LoadPipelines(VkDevice device, VkPhysicalDevice physical) {
    std::vector<char> data;
    Load("pipelines.bin", DeviceKey(physical), data);
    VkPipelineCacheCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    info.initialDataSize = data.size();
    info.pInitialData = data.data();
    VkPipelineCache cache = VK_NULL_HANDLE;
    return vkCreatePipelineCache(device, &info, nullptr, &cache) == VK_SUCCESS ? cache : VK_NULL_HANDLE;
}
void SavePipelines(VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache) {
    size_t size = 0;
    if (!cache || vkGetPipelineCacheData(device, cache, &size, nullptr) != VK_SUCCESS || !size) return;
    std::vector<char> data(size);
    if (vkGetPipelineCacheData(device, cache, &size, data.data()) == VK_SUCCESS) Save("pipelines.bin", DeviceKey(physical), data.data(), size);
}
}
