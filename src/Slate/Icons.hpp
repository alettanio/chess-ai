#pragma once
/*
 * Pictures of the interface: one PNG per icon in Engine/assets/icons, used by its file name without ".png".
 * Everything is drawn from a single texture. A small icon gets its own copy in exactly the size it has on the
 * screen, so it is as sharp as text and drawing it needs no extra draw call.
 */
#include "Slate/Slate.hpp"

namespace BPP::Slate {
class SLATE_API FIconAtlas {
public:
    static FIconAtlas& Get();
    FIconAtlas(const FIconAtlas&) = delete;
    FIconAtlas& operator=(const FIconAtlas&) = delete;

    /** @brief Use another folder. The default is Engine/assets/icons. */
    void SetFolder(const std::string& folder);
    const std::string& Folder() const;
    /** @brief True when the file exists and can be read. The file is loaded once, on first use. */
    bool Has(const std::string& name);
    /** @brief Names of all PNG files in the folder, sorted. */
    std::vector<std::string> Names() const;
    /**
     * @brief Texture area of an icon for the given size in pixels.
     * @return False when the file is missing, which is written once to the log.
     */
    bool Find(const std::string& name, int pixels, FRect& area);

    /** @brief Forget all pictures, for example after a file was replaced. */
    void Reload();
    /** @brief Notice files changed on the disk. Call once per frame; a new number means that the interface must be painted again. */
    uint64_t Refresh();

    // ---- Used by the renderer ----------------------------------------------
    static constexpr int Size = 1024;
    /** @brief RGBA pixels of the texture, Size x Size, with straight alpha and sRGB colors. */
    const uint32_t* Pixels() const;
    /** @brief True once after the pixels changed. */
    bool ConsumeUpload();
    /** @brief Filtered linear color at normalized coordinates, for painting without a GPU. */
    glm::vec4 Sample(float u, float v) const;
    /** @brief Start again with an empty texture when the last picture did not fit. */
    void BeginPaint();
private:
    FIconAtlas();
    struct Data;
    Data* data;
};
}
