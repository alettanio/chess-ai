#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include <compressapi.h>
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

const char* AssetTypeName(EAssetType type) {
    static const char* const names[] = {"Unknown", "Texture", "Mesh", "Material", "Model", "Scene", "Sound", "Prefab", "Data", "Skeleton", "Animation", "Animation graph", "Behavior tree", "Landscape", "Procedural graph"};
    static_assert(sizeof names / sizeof *names == size_t(EAssetType::Count));
    return names[type < EAssetType::Count ? size_t(type) : 0];
}

namespace BPP {
namespace {
constexpr uint64_t Magic = 0x5445535341505042ull;   // "BPPASSET"
/** 2: every asset has a unique number. */
constexpr uint32_t CurrentVersion = 2;
constexpr uint64_t Alignment = 16, MaxChunk = 2ull << 30, MaxTable = 256ull << 20;
struct FHeader {
    uint64_t magic = Magic;
    uint32_t version = CurrentVersion, assets = 0;
    uint64_t tableOffset = 0, tableStored = 0, tableBytes = 0, tableHash = 0, fileBytes = 0, reserved = 0;
};
static_assert(sizeof(FHeader) == 64 && sizeof(FAssetChunk) == 40);

DWORD Algorithm(EPackageCodec codec) { return codec == EPackageCodec::Small ? COMPRESS_ALGORITHM_LZMS : COMPRESS_ALGORITHM_XPRESS_HUFF; }
/** Compressors of Windows. Creating one takes longer than a small block, so every thread keeps its own. */
struct FCodecs {
    COMPRESSOR_HANDLE pack[3]{};
    DECOMPRESSOR_HANDLE unpack[3]{};
    ~FCodecs() { for (auto h : pack) if (h) CloseCompressor(h); for (auto h : unpack) if (h) CloseDecompressor(h); }
    COMPRESSOR_HANDLE Pack(EPackageCodec codec) { auto& h = pack[int(codec)]; if (!h && !CreateCompressor(Algorithm(codec), nullptr, &h)) h = nullptr; return h; }
    DECOMPRESSOR_HANDLE Unpack(EPackageCodec codec) { auto& h = unpack[int(codec)]; if (!h && !CreateDecompressor(Algorithm(codec), nullptr, &h)) h = nullptr; return h; }
};
FCodecs& Codecs() { static thread_local FCodecs codecs; return codecs; }

bool ReadRange(std::ifstream& file, uint64_t offset, size_t bytes, std::vector<uint8_t>& out) {
    out.resize(bytes);
    file.seekg(std::streamoff(offset));
    return !bytes || bool(file.read(reinterpret_cast<char*>(out.data()), std::streamsize(bytes)));
}
}

uint64_t HashBytes(const void* data, size_t bytes, uint64_t seed) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint64_t hash = seed ^ bytes;
    size_t i = 0;
    for (; i + 8 <= bytes; i += 8) { uint64_t word; std::memcpy(&word, p + i, 8); hash = (hash ^ word) * 0x9E3779B97F4A7C15ull; hash ^= hash >> 32; }
    for (; i < bytes; ++i) hash = (hash ^ p[i]) * 0x100000001B3ull;
    return hash;
}
bool SplitAssetPath(const std::string& path, std::string& file, std::string& name) {
    const auto end = path.rfind(AssetExtension);
    if (end == std::string::npos) return false;
    const auto after = end + std::strlen(AssetExtension);
    if (after != path.size() && path[after] != ':') return false;
    file = path.substr(0, after);
    name = after < path.size() ? path.substr(after + 1) : std::string();
    return true;
}
std::vector<uint8_t> PackBytes(const std::vector<uint8_t>& bytes, EPackageCodec codec) {
    if (codec == EPackageCodec::None || bytes.size() < 64) return {};
    const auto handle = Codecs().Pack(codec);
    // Room for a result that is worth it. The compressor reports an error when it needs more.
    std::vector<uint8_t> result(bytes.size() - bytes.size() / 32);
    SIZE_T size = 0;
    if (!handle || !Compress(handle, const_cast<uint8_t*>(bytes.data()), bytes.size(), result.data(), result.size(), &size)) return {};
    result.resize(size);
    return result;
}
bool UnpackBytes(const uint8_t* data, size_t stored, EPackageCodec codec, uint8_t* result, size_t bytes) {
    if (codec == EPackageCodec::None) { if (stored != bytes) return false; std::memcpy(result, data, bytes); return true; }
    if (codec > EPackageCodec::Small) return false;
    const auto handle = Codecs().Unpack(codec);
    SIZE_T size = 0;
    return handle && Decompress(handle, const_cast<uint8_t*>(data), stored, result, bytes, &size) && size == bytes;
}

// ---- Reader ----------------------------------------------------------------
bool FPackageReader::Open(const std::string& file) {
    path = file;
    records.clear();
    std::ifstream in(fs::u8path(path), std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto size = uint64_t(in.tellg());
    FHeader header;
    in.seekg(0);
    if (size < sizeof header || !in.read(reinterpret_cast<char*>(&header), sizeof header) || header.magic != Magic || !header.version || header.version > CurrentVersion || header.fileBytes != size ||
        header.tableBytes > MaxTable || header.tableStored > size || header.tableOffset > size - header.tableStored) return false;
    std::vector<uint8_t> stored, table(size_t(header.tableBytes));
    if (!ReadRange(in, header.tableOffset, size_t(header.tableStored), stored)) return false;
    const auto codec = stored.size() == table.size() ? EPackageCodec::None : EPackageCodec::Fast;
    if (!UnpackBytes(stored.data(), stored.size(), codec, table.data(), table.size()) || HashBytes(table.data(), table.size()) != header.tableHash) return false;
    FByteReader reader(table);
    std::vector<FAssetRecord> found;
    for (uint32_t i = 0; i < header.assets && reader.Ok; ++i) {
        FAssetRecord record;
        record.Name = reader.Text();
        record.Type = reader.Get<EAssetType>();
        // Files of version 1 get a number from their content, which is the same every time.
        record.Id = header.version > 1 ? reader.Get<FUuid>() : FUuid::FromName(record.Name + "|" + std::to_string(header.tableHash));
        const auto uses = reader.Get<uint32_t>();
        for (uint32_t k = 0; k < uses && reader.Ok; ++k) record.Uses.push_back(reader.Text());
        record.Meta = reader.List<uint8_t>();
        record.Chunks = reader.List<FAssetChunk>();
        for (const auto& chunk : record.Chunks)
            if (chunk.Bytes > MaxChunk || chunk.Stored > size || chunk.Offset > size - chunk.Stored || chunk.Codec > EPackageCodec::Small) return false;
        found.push_back(std::move(record));
    }
    if (!reader.Ok) return false;
    records = std::move(found);
    return true;
}
const FAssetRecord* FPackageReader::Find(const std::string& name) const {
    if (name.empty()) return records.empty() ? nullptr : &records.front();
    for (const auto& record : records) if (record.Name == name) return &record;
    return nullptr;
}
bool FPackageReader::Read(const FAssetRecord& record, uint32_t first, uint32_t count, std::vector<uint8_t>& bytes) const {
    bytes.clear();
    if (size_t(first) + count > record.Chunks.size()) return false;
    uint64_t total = 0;
    for (uint32_t i = first; i < first + count; ++i) total += record.Chunks[i].Bytes;
    if (total > MaxChunk) return false;
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) return false;
    bytes.resize(size_t(total));
    std::vector<uint8_t> stored;
    size_t at = 0;
    for (uint32_t i = first; i < first + count; ++i) {
        const auto& chunk = record.Chunks[i];
        if (!ReadRange(in, chunk.Offset, size_t(chunk.Stored), stored) || HashBytes(stored.data(), stored.size()) != chunk.Hash ||
            !UnpackBytes(stored.data(), stored.size(), chunk.Codec, bytes.data() + at, size_t(chunk.Bytes))) { bytes.clear(); return false; }
        at += size_t(chunk.Bytes);
    }
    return true;
}

// ---- Writer ----------------------------------------------------------------
FPackageWriter::FItem& FPackageWriter::Place(FAssetRecord record) {
    for (auto& item : items) if (item.record.Name == record.Name) { item = {std::move(record), {}}; return item; }
    items.push_back({std::move(record), {}});
    return items.back();
}
void FPackageWriter::Add(FAssetRecord record, const std::vector<std::vector<uint8_t>>& chunks, EPackageCodec codec) {
    auto& item = Place(std::move(record));
    item.record.Chunks.assign(chunks.size(), {});
    item.stored.resize(chunks.size());
    NwxFor(unsigned(chunks.size()), [&](unsigned i) {
        auto& chunk = item.record.Chunks[i];
        auto packed = PackBytes(chunks[i], codec);
        chunk.Codec = packed.empty() ? EPackageCodec::None : codec;
        item.stored[i] = packed.empty() ? chunks[i] : std::move(packed);
        chunk.Bytes = chunks[i].size();
        chunk.Stored = item.stored[i].size();
        chunk.Hash = HashBytes(item.stored[i].data(), item.stored[i].size());
    });
}
bool FPackageWriter::Copy(const FPackageReader& from, const FAssetRecord& record) {
    std::ifstream in(fs::u8path(from.path), std::ios::binary);
    std::vector<std::vector<uint8_t>> stored(record.Chunks.size());
    for (size_t i = 0; i < stored.size(); ++i)
        if (!ReadRange(in, record.Chunks[i].Offset, size_t(record.Chunks[i].Stored), stored[i]) || HashBytes(stored[i].data(), stored[i].size()) != record.Chunks[i].Hash) return false;
    Place(record).stored = std::move(stored);
    return true;
}
bool FPackageWriter::Save(const std::string& path) const {
    std::error_code error;
    FPackageReader old;
    old.Open(path);
    // The main asset is the first one, whatever its name is. All others are found by name.
    const auto number = [&](size_t i) {
        if (items[i].record.Id.IsValid()) return items[i].record.Id;
        const auto* before = i ? old.Find(items[i].record.Name) : old.Find({});
        return before && before->Type == items[i].record.Type ? before->Id : FUuid::New();
    };
    const auto target = fs::u8path(path), temporary = fs::u8path(path + ".tmp");
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), error);
    bool good = false;
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        FHeader header;
        header.assets = uint32_t(items.size());
        uint64_t at = sizeof header;
        FByteWriter table;
        out.write(reinterpret_cast<const char*>(&header), sizeof header);
        const auto write = [&](const std::vector<uint8_t>& bytes) {
            static const char zeros[Alignment]{};
            const auto offset = at;
            out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
            const auto padding = (Alignment - bytes.size() % Alignment) % Alignment;
            out.write(zeros, std::streamsize(padding));
            at += bytes.size() + padding;
            return offset;
        };
        for (const auto& item : items) {
            auto chunks = item.record.Chunks;
            for (size_t i = 0; i < chunks.size(); ++i) chunks[i].Offset = write(item.stored[i]);
            table.Text(item.record.Name);
            table.Put(item.record.Type);
            table.Put(number(size_t(&item - items.data())));
            table.Put(uint32_t(item.record.Uses.size()));
            for (const auto& use : item.record.Uses) table.Text(use);
            table.List(item.record.Meta);
            table.List(chunks);
        }
        auto packed = PackBytes(table.Bytes, EPackageCodec::Fast);
        const auto& stored = packed.empty() ? table.Bytes : packed;
        header.tableBytes = table.Bytes.size();
        header.tableStored = stored.size();
        header.tableHash = HashBytes(table.Bytes.data(), table.Bytes.size());
        header.tableOffset = write(stored);
        header.fileBytes = at;
        out.seekp(0);
        out.write(reinterpret_cast<const char*>(&header), sizeof header);
        out.close();
        good = out.good();
    }
    good = good && MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!good) fs::remove(temporary, error);
    return good;
}
}
