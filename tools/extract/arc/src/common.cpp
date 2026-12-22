#include "common.hpp"

#include <fstream>
#include <cstdio>
#include <sstream>

namespace bfnarc {

Bytes read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw Error("cannot open " + p.string());
    f.seekg(0, std::ios::end);
    auto n = f.tellg();
    f.seekg(0);
    Bytes b(static_cast<std::size_t>(n));
    if (n > 0) f.read(reinterpret_cast<char*>(b.data()), n);
    if (!f) throw Error("cannot read " + p.string());
    return b;
}

void write_file(const fs::path& p, std::span<const std::uint8_t> data) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) throw Error("cannot create " + p.string());
    f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!f) throw Error("cannot write " + p.string());
}

std::string to_hex(std::span<const std::uint8_t> b) {
    static const char* d = "0123456789abcdef";
    std::string s;
    s.reserve(b.size() * 2);
    for (auto c : b) {
        s.push_back(d[c >> 4]);
        s.push_back(d[c & 15]);
    }
    return s;
}

Bytes from_hex(std::string_view s) {
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        throw Error("bad hex digit");
    };
    if (s == "-") return {};
    if (s.size() % 2) throw Error("odd hex length");
    Bytes b;
    for (std::size_t i = 0; i < s.size(); i += 2) b.push_back(std::uint8_t(nib(s[i]) << 4 | nib(s[i + 1])));
    return b;
}

std::span<const std::uint8_t> trim_zeros(std::span<const std::uint8_t> b) {
    std::size_t n = b.size();
    while (n && b[n - 1] == 0) --n;
    return b.first(n);
}

std::string safe_component(std::string_view s) {
    std::string r;
    for (char c : s) {
        unsigned char u = static_cast<unsigned char>(c);
        if (c == '/' || c == '\\' || c == ':' || u < 0x20 || u >= 0x7f)
            r.push_back('_');
        else
            r.push_back(c);
    }
    if (r.empty() || r == "." || r == "..") r = "_" + r;
    return r;
}

const std::string& ManifestLine::get(const std::string& k) const {
    auto it = kv.find(k);
    if (it == kv.end()) throw Error("manifest line " + std::to_string(line_no) + ": missing '" + k + "'");
    return it->second;
}

std::uint32_t ManifestLine::num(const std::string& k) const {
    const auto& v = get(k);
    return static_cast<std::uint32_t>(std::stoul(v, nullptr, 0));
}

std::vector<ManifestLine> read_manifest(const fs::path& p) {
    std::ifstream f(p);
    if (!f) throw Error("cannot open manifest " + p.string());
    std::vector<ManifestLine> out;
    std::string line;
    int no = 0;
    while (std::getline(f, line)) {
        ++no;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        ManifestLine ml;
        ml.line_no = no;
        std::size_t pos = line.find(' ');
        ml.kind = line.substr(0, pos);
        while (pos != std::string::npos) {
            std::size_t start = pos + 1;
            if (line.compare(start, 5, "path=") == 0) {
                ml.kv["path"] = line.substr(start + 5);
                break;
            }
            pos = line.find(' ', start);
            std::string tok = line.substr(start, pos == std::string::npos ? std::string::npos : pos - start);
            if (tok.empty()) continue;
            auto eq = tok.find('=');
            if (eq == std::string::npos) throw Error("manifest line " + std::to_string(no) + ": bad token " + tok);
            ml.kv[tok.substr(0, eq)] = tok.substr(eq + 1);
        }
        out.push_back(std::move(ml));
    }
    return out;
}

std::string pct_encode(std::string_view s) {
    std::string r;
    for (unsigned char c : s) {
        if (c <= 0x20 || c >= 0x7f || c == '%' || c == '=') {
            char buf[4];
            std::snprintf(buf, sizeof buf, "%%%02X", c);
            r += buf;
        } else {
            r.push_back(char(c));
        }
    }
    return r;
}

std::string pct_decode(std::string_view s) {
    std::string r;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            r.push_back(char(std::stoi(std::string(s.substr(i + 1, 2)), nullptr, 16)));
            i += 2;
        } else {
            r.push_back(s[i]);
        }
    }
    return r;
}

std::string hex32(std::uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%08x", v);
    return buf;
}

}  // namespace bfnarc
