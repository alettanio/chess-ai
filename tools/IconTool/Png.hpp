#pragma once
/* Writes RGBA pictures as PNG. Matches are found with a small hash table and stored with the fixed Huffman codes. */
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace icons {
struct FPicture {
    int Width = 0, Height = 0;
    std::vector<uint8_t> Pixels;        ///< RGBA with straight alpha.
    FPicture(int width, int height) : Width(width), Height(height), Pixels(size_t(width) * size_t(height) * 4) {}
    uint8_t* At(int x, int y) { return &Pixels[(size_t(y) * size_t(Width) + size_t(x)) * 4]; }
    const uint8_t* At(int x, int y) const { return &Pixels[(size_t(y) * size_t(Width) + size_t(x)) * 4]; }
};

namespace detail {
struct FBits {
    std::string Out;
    uint32_t Held = 0;
    int Count = 0;
    void Put(uint32_t value, int bits) {
        Held |= value << Count;
        for (Count += bits; Count >= 8; Count -= 8) { Out += char(Held & 255); Held >>= 8; }
    }
    /** Huffman codes start with their highest bit. */
    void Code(uint32_t code, int bits) { for (int i = bits - 1; i >= 0; --i) Put(code >> i & 1, 1); }
    void Symbol(int s) {
        if (s < 144) Code(uint32_t(0x30 + s), 8);
        else if (s < 256) Code(uint32_t(0x190 + s - 144), 9);
        else if (s < 280) Code(uint32_t(s - 256), 7);
        else Code(uint32_t(0xC0 + s - 280), 8);
    }
    void Match(int length, int distance) {
        static const int lengths[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const int distances[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        int l = 28, d = 29;
        while (lengths[l] > length) --l;
        while (distances[d] > distance) --d;
        Symbol(257 + l);
        Put(uint32_t(length - lengths[l]), l < 8 || l == 28 ? 0 : l / 4 - 1);
        Code(uint32_t(d), 5);
        Put(uint32_t(distance - distances[d]), d < 4 ? 0 : d / 2 - 1);
    }
};
inline std::string Compress(const std::string& data) {
    FBits bits;
    bits.Out = "\x78\x01";
    bits.Put(1, 1);
    bits.Put(1, 2);
    std::vector<int> table(1 << 14, -1);
    const auto hash = [&](size_t i) { return (uint8_t(data[i]) * 2654435761u ^ uint8_t(data[i + 1]) * 40503u ^ uint8_t(data[i + 2]) * 193u) >> 3 & 0x3FFF; };
    for (size_t i = 0; i < data.size();) {
        int length = 0, distance = 0;
        if (i + 3 < data.size()) {
            auto& last = table[hash(i)];
            if (last >= 0 && i - size_t(last) <= 32768) {
                const int limit = int(std::min<size_t>(258, data.size() - i));
                while (length < limit && data[size_t(last) + size_t(length)] == data[i + size_t(length)]) ++length;
                distance = int(i) - last;
            }
            last = int(i);
        }
        if (length >= 4) { bits.Match(length, distance); i += size_t(length); }
        else bits.Symbol(uint8_t(data[i++]));
    }
    bits.Symbol(256);
    bits.Put(0, 7);
    uint32_t a = 1, b = 0;
    for (const char c : data) { a = (a + uint8_t(c)) % 65521; b = (b + a) % 65521; }
    for (const uint32_t v : {b >> 8, b, a >> 8, a}) bits.Out += char(v & 255);
    return bits.Out;
}
}

inline std::string EncodePng(const FPicture& picture) {
    std::string file("\x89PNG\r\n\x1A\n", 8);
    const auto number = [](uint32_t v) { std::string s; for (int i = 24; i >= 0; i -= 8) s += char(v >> i & 255); return s; };
    const auto chunk = [&](const std::string& body) {
        uint32_t crc = ~0u;
        for (const char c : body) { crc ^= uint8_t(c); for (int k = 0; k < 8; ++k) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0); }
        file += number(uint32_t(body.size() - 4)) + body + number(~crc);
    };
    std::string rows;
    for (int y = 0; y < picture.Height; ++y) { rows += '\0'; rows.append(reinterpret_cast<const char*>(picture.At(0, y)), size_t(picture.Width) * 4); }
    chunk("IHDR" + number(uint32_t(picture.Width)) + number(uint32_t(picture.Height)) + std::string("\x08\x06\0\0\0", 5));
    chunk("IDAT" + detail::Compress(rows));
    chunk("IEND");
    return file;
}
}
