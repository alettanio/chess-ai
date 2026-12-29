#include "Engine/Renderer/CacheFiles.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>

namespace BPP::Cache {
namespace fs = std::filesystem;
namespace {
constexpr char Folder[] = "build/Cache";
struct Header { uint32_t magic = 0x43505042, version = 1; uint64_t key = 0, bytes = 0, check = 0; };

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
    std::ifstream file(fs::path(Folder) / name, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const auto size = uint64_t(file.tellg());
    Header header;
    file.seekg(0);
    if (size < sizeof header || !file.read(reinterpret_cast<char*>(&header), sizeof header)) return false;
    if (header.magic != Header{}.magic || header.version != Header{}.version || header.key != key || header.bytes != size - sizeof header) return false;
    std::vector<char> content(size_t(header.bytes));
    if (!file.read(content.data(), std::streamsize(content.size())) || Hash({content.begin(), content.end()}) != header.check) return false;
    data = std::move(content);
    return true;
}
bool Save(const std::string& name, uint64_t key, const void* data, size_t bytes) {
    std::error_code ec;
    fs::create_directories(Folder, ec);
    const auto target = fs::path(Folder) / name;
    auto temporary = target;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary);
        Header header;
        header.key = key;
        header.bytes = bytes;
        header.check = Hash({static_cast<const char*>(data), bytes});
        file.write(reinterpret_cast<const char*>(&header), sizeof header);
        file.write(static_cast<const char*>(data), std::streamsize(bytes));
        if (!file) return false;
    }
    fs::rename(temporary, target, ec);
    if (ec) { std::error_code ignored; fs::remove(temporary, ignored); }
    return !ec;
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
