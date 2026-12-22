// bfnarc - Battle for Naboo archive tool: shared helpers.
// The format is described in dat.cpp.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace bfnarc {

namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

Bytes read_file(const fs::path& p);
void write_file(const fs::path& p, std::span<const std::uint8_t> data);

inline std::uint32_t rd_le32(std::span<const std::uint8_t> b, std::size_t o) {
    if (o + 4 > b.size()) throw Error("read past end (le32)");
    return std::uint32_t(b[o]) | std::uint32_t(b[o + 1]) << 8 | std::uint32_t(b[o + 2]) << 16 |
           std::uint32_t(b[o + 3]) << 24;
}
inline std::uint16_t rd_le16(std::span<const std::uint8_t> b, std::size_t o) {
    if (o + 2 > b.size()) throw Error("read past end (le16)");
    return std::uint16_t(b[o] | b[o + 1] << 8);
}
inline std::uint32_t rd_be32(std::span<const std::uint8_t> b, std::size_t o) {
    if (o + 4 > b.size()) throw Error("read past end (be32)");
    return std::uint32_t(b[o]) << 24 | std::uint32_t(b[o + 1]) << 16 | std::uint32_t(b[o + 2]) << 8 |
           std::uint32_t(b[o + 3]);
}
inline void put_le32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(std::uint8_t(v >> (8 * i)));
}
inline void put_le16(Bytes& b, std::uint16_t v) {
    b.push_back(std::uint8_t(v));
    b.push_back(std::uint8_t(v >> 8));
}
inline void put_be32(Bytes& b, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) b.push_back(std::uint8_t(v >> (8 * i)));
}
inline void set_le32(Bytes& b, std::size_t o, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[o + i] = std::uint8_t(v >> (8 * i));
}
inline void set_be32(Bytes& b, std::size_t o, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[o + i] = std::uint8_t(v >> (8 * (3 - i)));
}
inline std::uint32_t align_up(std::uint32_t v, std::uint32_t a) { return (v + a - 1) / a * a; }

std::string to_hex(std::span<const std::uint8_t> b);
Bytes from_hex(std::string_view s);

// Strip trailing zero bytes (used to store only the meaningful part of padded fields).
std::span<const std::uint8_t> trim_zeros(std::span<const std::uint8_t> b);

// Make a safe relative path component from an archive name (no "..", no separators).
std::string safe_component(std::string_view s);

// ---- Manifest: line oriented text. Each line: a keyword followed by key=value tokens.
// A token "path=" (if present) must come last and takes the rest of the line.
struct ManifestLine {
    std::string kind;
    std::map<std::string, std::string> kv;
    int line_no = 0;
    const std::string& get(const std::string& k) const;
    bool has(const std::string& k) const { return kv.count(k) != 0; }
    std::uint32_t num(const std::string& k) const;  // accepts decimal or 0x hex
};
std::vector<ManifestLine> read_manifest(const fs::path& p);

std::string hex32(std::uint32_t v);

// Percent-encode bytes that would break manifest tokenization (space, =, %, non-printables).
std::string pct_encode(std::string_view s);
std::string pct_decode(std::string_view s);

// Format handlers. Each returns 0 on success.

int dat_list(const fs::path& hdr, const fs::path& dat);
int dat_extract(const fs::path& hdr, const fs::path& dat, const fs::path& outdir);
int dat_pack(const fs::path& dir, const fs::path& hdr, const fs::path& dat);


}  // namespace bfnarc
