#pragma once
/*
 * The file format of all assets: textures, meshes, materials, models, scenes and sounds.
 *
 * A .bppasset file is a package. It contains one asset or many that belong together, for example a model with its
 * meshes, materials and textures. Every asset is divided into chunks, which are compressed and read on their own, so a
 * small version of a texture does not need the rest of the file.
 *
 *     header (64 bytes) | chunks, each at a multiple of 16 | table with names, types and places of all chunks
 */
#include "Core/Uuid.hpp"
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

#ifndef BPP_CORE
#ifdef BPP_CORE_EXPORTS
#define BPP_CORE __declspec(dllexport)
#else
#define BPP_CORE __declspec(dllimport)
#endif
#endif

/** New types are appended, because files store the number. */
enum class EAssetType : uint32_t { None, Texture, Mesh, Material, Model, Scene, Sound, Prefab, Data, Skeleton, Animation, AnimationGraph, BehaviorTree, Landscape, Procedural, Count };
/** @brief Name of a type for people, for example "Texture". */
BPP_CORE const char* AssetTypeName(EAssetType type);

namespace BPP {
constexpr const char* AssetExtension = ".bppasset";
/** @brief 64 bit checksum. Fast, but no protection against people. */
BPP_CORE uint64_t HashBytes(const void* data, size_t bytes, uint64_t seed = 0xCBF29CE484222325ull);

/** @brief Appends numbers, texts and lists to a block of bytes. */
class FByteWriter {
public:
    std::vector<uint8_t> Bytes;
    void Raw(const void* data, size_t size) { const auto* p = static_cast<const uint8_t*>(data); Bytes.insert(Bytes.end(), p, p + size); }
    template<class T> void Put(const T& value) { static_assert(std::is_trivially_copyable_v<T>); Raw(&value, sizeof value); }
    void Text(const std::string& text) { Put(uint32_t(text.size())); Raw(text.data(), text.size()); }
    template<class T> void List(const std::vector<T>& items) { static_assert(std::is_trivially_copyable_v<T>); Put(uint32_t(items.size())); Raw(items.data(), items.size() * sizeof(T)); }
};
/** @brief Reads what FByteWriter wrote. After the first missing byte Ok is false and all results are empty. */
class FByteReader {
public:
    FByteReader(const void* data, size_t size) : at(static_cast<const uint8_t*>(data)), left(size) {}
    explicit FByteReader(const std::vector<uint8_t>& bytes) : FByteReader(bytes.data(), bytes.size()) {}
    bool Ok = true;
    size_t Left() const { return left; }
    const uint8_t* Take(size_t size) {
        if (!Ok || size > left) { Ok = false; return nullptr; }
        const auto* result = at;
        at += size;
        left -= size;
        return result;
    }
    template<class T> T Get() { static_assert(std::is_trivially_copyable_v<T>); T value{}; if (const auto* p = Take(sizeof value)) std::memcpy(static_cast<void*>(&value), p, sizeof value); return value; }
    std::string Text() { const auto size = Get<uint32_t>(); const auto* p = Take(size); return p ? std::string(reinterpret_cast<const char*>(p), size) : std::string(); }
    template<class T> std::vector<T> List() {
        const auto count = Get<uint32_t>();
        std::vector<T> items;
        const auto* p = count <= left / sizeof(T) ? Take(size_t(count) * sizeof(T)) : Take(left + 1);
        if (p && count) { items.resize(count); std::memcpy(static_cast<void*>(items.data()), p, items.size() * sizeof(T)); }
        return items;
    }
private:
    const uint8_t* at;
    size_t left;
};

enum class EPackageCodec : uint32_t {
    None,       ///< Stored as it is.
    Fast,       ///< Quick to unpack. The usual choice.
    Small       ///< Smallest files, about ten times slower to unpack.
};
struct FAssetChunk { uint64_t Offset = 0, Stored = 0, Bytes = 0, Hash = 0; EPackageCodec Codec = EPackageCodec::None; uint32_t Unused = 0; };
/** @brief One asset as described by the table of a package. */
struct FAssetRecord {
    std::string Name;                   ///< Unique within the package. The main asset has the name of the file.
    EAssetType Type = EAssetType::None;
    /** Stays the same when the file is renamed, moved or saved again. */
    FUuid Id;
    std::vector<std::string> Uses;      ///< Other assets it needs. ":Name" is one of the same package.
    std::vector<uint8_t> Meta;          ///< Small values, readable without a chunk.
    std::vector<FAssetChunk> Chunks;
    uint64_t Stored() const { uint64_t sum = 0; for (const auto& chunk : Chunks) sum += chunk.Stored; return sum; }
    uint64_t Bytes() const { uint64_t sum = 0; for (const auto& chunk : Chunks) sum += chunk.Bytes; return sum; }
};

/** @brief Reads a package. Damaged files are refused, so a result is always complete. All paths are UTF-8. */
class BPP_CORE FPackageReader {
public:
    /** @brief Read the table. False if the file is missing, damaged or written by a newer program. */
    bool Open(const std::string& path);
    const std::vector<FAssetRecord>& Assets() const { return records; }
    /** @brief An empty name is the main asset: the first one. */
    const FAssetRecord* Find(const std::string& name) const;
    /** @brief Unpack neighbouring chunks one after the other. Several threads may read at the same time. */
    bool Read(const FAssetRecord& record, uint32_t first, uint32_t count, std::vector<uint8_t>& bytes) const;
    const std::string& Path() const { return path; }
private:
    friend class FPackageWriter;
    std::string path;
    std::vector<FAssetRecord> records;
};
/** @brief Collects assets and writes them as one package. */
class BPP_CORE FPackageWriter {
public:
    /** @brief The first asset is the main one. Adding a name again replaces it. */
    void Add(FAssetRecord record, const std::vector<std::vector<uint8_t>>& chunks, EPackageCodec codec = EPackageCodec::Fast);
    /** @brief Take an asset from another package as it is, without unpacking it. */
    bool Copy(const FPackageReader& from, const FAssetRecord& record);
    /** @brief Add everything that another writer has collected. */
    void Append(const FPackageWriter& other) { for (const auto& item : other.items) Place(item.record) = item; }
    /** @brief Write through a temporary file, so a crash never leaves half a package. Assets that the old file had keep their numbers. */
    bool Save(const std::string& path) const;
    size_t Num() const { return items.size(); }
private:
    struct FItem { FAssetRecord record; std::vector<std::vector<uint8_t>> stored; };
    std::vector<FItem> items;
    FItem& Place(FAssetRecord record);
};
/** @brief Split "Cars/Car.bppasset:Wheel" into the file and the name of the asset. False if the path is no package. */
BPP_CORE bool SplitAssetPath(const std::string& path, std::string& file, std::string& name);
/** @brief Compress a block. The result is empty when it would not become smaller. */
BPP_CORE std::vector<uint8_t> PackBytes(const std::vector<uint8_t>& bytes, EPackageCodec codec);
BPP_CORE bool UnpackBytes(const uint8_t* data, size_t stored, EPackageCodec codec, uint8_t* result, size_t bytes);
}
