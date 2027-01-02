#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "Engine/Renderer/PostProcess.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/GpuMemory.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr VkFormat Color = VK_FORMAT_R16G16B16A16_SFLOAT;
uint32_t Groups(int size) { return uint32_t(size + 7) / 8; }
VkExtent2D Half(VkExtent2D s) { return {std::max(1u, (s.width + 1) / 2), std::max(1u, (s.height + 1) / 2)}; }
}

void FPostProcessor::Create(VkDevice owner, VkPhysicalDevice physical) {
    device = owner;
    createBuffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, exposure, exposureMemory, device, physical);
}
bool FPostProcessor::CreatePipelines(FComputeContext& c) {
    return c.Load(resolve, "src/shaders/depth_resolve.comp", "si", 20) && c.Load(resolveSamples, "src/shaders/depth_resolve.comp", "si", 20, {}, "#define SAMPLES\n") &&
           c.Load(gtao, "src/shaders/ambient_occlusion.comp", "si", 56) && c.Load(blur, "src/shaders/occlusion_blur.comp", "ssi", 16) && c.Load(down, "src/shaders/picture_down.comp", "si", 28) &&
           c.Load(up, "src/shaders/bloom_up.comp", "ssi", 44) && c.Load(measure, "src/shaders/exposure.comp", "sb", 32) && c.Load(temporal, "src/shaders/temporal.comp", "ssssi", 104) &&
           c.Load(focus, "src/shaders/depth_of_field.comp", "ssi", 36) && c.Load(motion, "src/shaders/motion_blur.comp", "sssi", 104);
}
void FPostProcessor::Destroy(FComputeContext& c) {
    if (!device) return;
    for (auto* kernel : {&resolve, &resolveSamples, &gtao, &blur, &down, &up, &measure, &temporal, &focus, &motion}) c.Unload(*kernel);
    Resize(c, {}, {});
    if (exposure) vkDestroyBuffer(device, exposure, nullptr);
    if (exposureMemory) vkFreeMemory(device, exposureMemory, nullptr);
    *this = {};
}
void FPostProcessor::Resize(FComputeContext& c, VkExtent2D sceneSize, VkExtent2D windowSize) {
    for (auto* image : {&depth, &occlusion[0], &occlusion[1], &picture, &bloom, &history[0], &history[1], &work[0], &work[1]}) c.DestroyImage(*image);
    scene = sceneSize;
    window = windowSize;
    historyValid = false;
    Forget();
}
bool FPostProcessor::Needs(const FPostParts& p) const {
    return (p.depth && !depth) || (p.occlusion && !occlusion[1]) || (p.picture && !picture) || (p.bloom && !bloom) || (p.temporal && !history[1]) || ((p.focus || p.motion) && !work[1]);
}
void FPostProcessor::Allocate(FComputeContext& c, const FPostParts& p, bool fullOcclusion) {
    const auto half = Half(scene), pictureHalf = Half({std::max(scene.width, window.width), std::max(scene.height, window.height)});
    if (p.depth && !depth) c.CreateImage(depth, VK_FORMAT_R32_SFLOAT, scene.width, scene.height);
    if (p.occlusion && !occlusion[1]) {
        fullSize = fullOcclusion;
        for (auto& image : occlusion) c.CreateImage(image, VK_FORMAT_R16_SFLOAT, fullSize ? scene.width : half.width, fullSize ? scene.height : half.height);
    }
    if (p.picture && !picture) c.CreateImage(picture, Color, pictureHalf.width, pictureHalf.height, PictureLevels);
    if (p.bloom && !bloom) c.CreateImage(bloom, Color, pictureHalf.width, pictureHalf.height, PictureLevels);
    if (p.temporal && !history[1]) for (auto& image : history) c.CreateImage(image, Color, window.width, window.height);
    if ((p.focus || p.motion) && !work[1]) for (auto& image : work) c.CreateImage(image, Color, window.width, window.height);
}

FPostResult FPostProcessor::Record(VkCommandBuffer commands, FComputeContext& c, const FPostFrame& f, const FPostProcess& look, const FPostParts& p) {
    const glm::vec2 full(f.full.width, f.full.height), used(f.used.width, f.used.height), part = used / full;
    const glm::ivec2 size(f.used.width, f.used.height), out(f.area.width, f.area.height);
    FPostResult result{f.color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, part, 1.f / full};
    if (exposureFresh) {
        exposureFresh = false;
        vkCmdFillBuffer(commands, exposure, 0, VK_WHOLE_SIZE, 0x3F800000);     // 1.0
    }
    if (!p.Any()) { valid = false; return result; }
    const auto done = [&] { FComputeContext::Finish(commands); };
    const FPassBinding color{f.color, c.Linear(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const auto readable = f.depthAspect & VK_IMAGE_ASPECT_STENCIL_BIT ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    VkImageMemoryBarrier drawn{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    drawn.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    drawn.newLayout = readable;
    drawn.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    drawn.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    drawn.srcQueueFamilyIndex = drawn.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    drawn.image = f.depthImage;
    drawn.subresourceRange = {f.depthAspect, 0, 1, 0, 1};
    // The surfaces of this frame still read depth, occlusion and picture of the last one.
    VkMemoryBarrier finished{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    finished.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    finished.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &finished, 0, nullptr, 1, &drawn);
    Prepare(commands, c);

    const float a = f.proj[2][2], b = f.proj[3][2];
    if (p.depth) {
        const struct { glm::ivec2 size; float a, b, perspective; } k{size, a, b, f.perspective ? 1.f : 0.f};
        c.Dispatch(commands, f.multisampled ? resolveSamples : resolve, {{f.depth, c.Nearest(), readable}, FComputeContext::Write(depth)}, &k, sizeof k, Groups(size.x), Groups(size.y));
        done();
    }
    if (p.occlusion) {
        const glm::ivec2 small = fullSize ? size : glm::max((size + 1) / 2, glm::ivec2(1));
        struct { glm::ivec2 size; glm::vec2 used; glm::vec4 back; float radius, pixels, frame, perspective; glm::ivec2 full; } k{small, part, {}, look.OcclusionRadius, std::abs(f.proj[1][1]) * used.y * .5f, float(f.number % 64), f.perspective ? 1.f : 0.f, size};
        k.back = {1 / f.proj[0][0], 1 / f.proj[1][1], f.perspective ? f.proj[2][0] / f.proj[0][0] : -f.proj[3][0] / f.proj[0][0], f.perspective ? f.proj[2][1] / f.proj[1][1] : -f.proj[3][1] / f.proj[1][1]};
        // A still picture stays still: without temporal smoothing the pattern does not change.
        if (!p.temporal) k.frame = 0;
        c.Dispatch(commands, gtao, {{depth.view, c.Nearest()}, FComputeContext::Write(occlusion[0])}, &k, sizeof k, Groups(small.x), Groups(small.y));
        done();
        const struct { glm::ivec2 size, full; } s{small, size};
        c.Dispatch(commands, blur, {{occlusion[0].view, c.Nearest()}, {depth.view, c.Nearest()}, FComputeContext::Write(occlusion[1])}, &s, sizeof s, Groups(small.x), Groups(small.y));
        done();
    }
    FPassBinding shown = color;
    if (p.temporal) {
        const uint32_t next = 1 - current;
        const glm::vec2 all(history[0].width, history[0].height);
        const struct { glm::mat4 back; glm::ivec2 size, sceneSize; glm::vec2 jitter, historyUsed; float valid, keep; } k{f.before * glm::inverse(f.camera), out, size, f.jitter, glm::vec2(out) / all, historyValid && f.steady && historyUsed == glm::vec2(out) / all ? 1.f : 0.f, .93f};
        c.Dispatch(commands, temporal, {{f.color, c.Nearest(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {f.velocity, c.Nearest(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {depth.view, c.Nearest()}, c.Read(history[current]), FComputeContext::Write(history[next])}, &k, sizeof k, Groups(out.x), Groups(out.y));
        done();
        current = next;
        historyValid = true;
        historyUsed = glm::vec2(out) / all;
        shown = c.Read(history[current]);
        result = {history[current].view, VK_IMAGE_LAYOUT_GENERAL, historyUsed, 1.f / all};
    } else historyValid = false;
    const glm::vec2 depthUsed = part;
    if (p.focus) {
        const struct { glm::ivec2 size; glm::vec2 used, depthUsed; float focus, range, most; } k{out, result.used, depthUsed, look.FocusDistance, look.FocusRange * .5f, look.FocusBlur * float(out.y) / 1080.f};
        c.Dispatch(commands, focus, {shown, {depth.view, c.Nearest()}, FComputeContext::Write(work[0])}, &k, sizeof k, Groups(out.x), Groups(out.y));
        done();
        shown = c.Read(work[0]);
        const glm::vec2 all(work[0].width, work[0].height);
        result = {work[0].view, VK_IMAGE_LAYOUT_GENERAL, glm::vec2(out) / all, 1.f / all};
    }
    if (p.motion && f.steady) {
        const struct { glm::mat4 back; glm::ivec2 size; glm::vec2 used, depthUsed; float a, b, strength, own; } k{f.before * glm::inverse(f.camera), out, result.used, depthUsed, a, b, look.MotionBlur * std::clamp(1 / 60.f / std::max(f.seconds, 1e-3f), .25f, 4.f), f.velocity ? 1.f : 0.f};
        c.Dispatch(commands, motion, {shown, f.velocity ? FPassBinding{f.velocity, c.Nearest(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL} : FPassBinding{depth.view, c.Nearest()}, {depth.view, c.Nearest()}, FComputeContext::Write(work[1])}, &k, sizeof k, Groups(out.x), Groups(out.y));
        done();
        shown = c.Read(work[1]);
        const glm::vec2 all(work[1].width, work[1].height);
        result = {work[1].view, VK_IMAGE_LAYOUT_GENERAL, glm::vec2(out) / all, 1.f / all};
    }
    if (p.picture) {
        // The size follows the scene, so the next frame finds the same place in depth and picture.
        glm::vec2 from = result.used, texel = result.texel;
        glm::ivec2 level = glm::max(glm::ivec2(glm::ceil(part * glm::vec2(picture.width, picture.height))), glm::ivec2(1));
        FPassBinding source = shown;
        for (uint32_t i = 0; i < PictureLevels; ++i) {
            const glm::ivec2 extent(std::max(1u, picture.width >> i), std::max(1u, picture.height >> i));
            level = glm::clamp(glm::ivec2(glm::round(part * glm::vec2(extent))), glm::ivec2(1), extent);
            const struct { glm::ivec2 size; glm::vec2 texel, used; float first; } k{level, texel, from, i ? 0.f : 1.f};
            c.Dispatch(commands, down, {source, FComputeContext::Write(picture, i)}, &k, sizeof k, Groups(level.x), Groups(level.y));
            done();
            source = c.ReadLevel(picture, i);
            from = part;
            texel = 1.f / glm::vec2(extent);
        }
    }
    if (p.bloom) for (uint32_t i = PictureLevels; i--;) {
        const glm::ivec2 extent(std::max(1u, picture.width >> i), std::max(1u, picture.height >> i)), level = glm::clamp(glm::ivec2(glm::round(part * glm::vec2(extent))), glm::ivec2(1), extent);
        const bool last = i + 1 == PictureLevels;
        const glm::vec2 smaller(std::max(1u, picture.width >> (i + 1)), std::max(1u, picture.height >> (i + 1)));
        const struct { glm::ivec2 size; glm::vec2 texel, usedSmaller, usedPicture; float spread, threshold, last; } k{level, 1.f / smaller, part, part, look.BloomSize, look.BloomThreshold, last ? 1.f : 0.f};
        c.Dispatch(commands, up, {last ? c.ReadLevel(picture, i) : c.ReadLevel(bloom, i + 1), c.ReadLevel(picture, i), FComputeContext::Write(bloom, i)}, &k, sizeof k, Groups(level.x), Groups(level.y));
        done();
    }
    if (p.exposure) {
        const struct { glm::vec2 used; float low, high, target, speed, level, start; } k{part, look.MinExposure, std::max(look.MinExposure, look.MaxExposure), look.MiddleGray, look.ExposureSpeed * f.seconds, 4, measured ? 0.f : 1.f};
        c.Dispatch(commands, measure, {c.Read(picture), FComputeContext::Buffer(exposure)}, &k, sizeof k, 1, 1);
        done();
        measured = true;
    } else measured = false;
    valid = p.depth;
    lastUsed = part;
    return result;
}
