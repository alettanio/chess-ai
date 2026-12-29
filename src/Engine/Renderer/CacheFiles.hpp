#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <string>
#include <vector>

/** Results of slow work kept in build/Cache. Deleting the folder is always safe. */
namespace BPP::Cache {
BPP_ENGINE uint64_t Hash(const std::string& text, uint64_t seed = 0xCBF29CE484222325ull);
/** @brief Read a file written by Save. False if it is missing, damaged or was written for another key. */
BPP_ENGINE bool Load(const std::string& name, uint64_t key, std::vector<char>& data);
/** @brief Write through a temporary file, so a crash never leaves half a file. */
BPP_ENGINE bool Save(const std::string& name, uint64_t key, const void* data, size_t bytes);
/** @brief Delete the oldest files of a folder in build/Cache when all of them together need more space. */
BPP_ENGINE void Trim(const std::string& folder, uint64_t bytes);

VkPipelineCache LoadPipelines(VkDevice device, VkPhysicalDevice physical);
void SavePipelines(VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache);
}
