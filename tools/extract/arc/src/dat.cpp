// data.hdr + data.bin archive pair.
//   data.hdr: 32-byte records { char name[28]; u32le base }, one per sub-archive in data.bin.
//   Sub-archive at base: { u32le dir_off; u32le dir_size; u32le 0; u32le 0 } then payloads
//   (16-byte aligned) then the directory: 32-byte records
//   { u32le off; u32le size; u32le unk (0xFFFFFFFF); u32le flags; char name[16] }.
//   flags bit 7 = group node; for groups, bits 16..31 = byte size of the group's directory
//   subtree including itself (32 * (1 + descendants)).
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>

#include "common.hpp"

namespace bfnarc {
namespace {

constexpr std::uint32_t kAlign = 16;
constexpr std::uint32_t kGroupFlag = 0x80;

struct Node {
    std::uint32_t off = 0, size = 0, unk = 0, flags = 0;
    Bytes name_field;  // 16 raw bytes
    std::string name;
    bool group() const { return flags & kGroupFlag; }
    std::uint32_t subtree_count() const { return (flags >> 16) / 32; }  // including itself
};

struct Sub {
    std::string name;
    Bytes hdr_name_field;  // 28 raw bytes from data.hdr
    std::uint32_t base = 0;
    std::uint32_t dir_off = 0, dir_size = 0;
    Bytes h8;  // header bytes +8..+16
    std::vector<Node> nodes;
};

std::string cstr(std::span<const std::uint8_t> b) {
    std::string s;
    for (auto c : b) {
        if (!c) break;
        s.push_back(char(c));
    }
    return s;
}

std::vector<Sub> parse(const Bytes& hdr, const Bytes& dat) {
    if (hdr.size() % 32) throw Error("data.hdr size not a multiple of 32");
    std::vector<Sub> subs;
    for (std::size_t o = 0; o < hdr.size(); o += 32) {
        Sub s;
        s.hdr_name_field.assign(hdr.begin() + o, hdr.begin() + o + 28);
        s.name = cstr(s.hdr_name_field);
        s.base = rd_le32(hdr, o + 28);
        if (std::size_t(s.base) + 16 > dat.size()) throw Error("sub-archive base out of range");
        s.dir_off = rd_le32(dat, s.base);
        s.dir_size = rd_le32(dat, s.base + 4);
        s.h8.assign(dat.begin() + s.base + 8, dat.begin() + s.base + 16);
        if (s.dir_size % 32) throw Error("directory size not a multiple of 32");
        std::size_t d0 = std::size_t(s.base) + s.dir_off;
        if (d0 + s.dir_size > dat.size()) throw Error("directory out of range");
        for (std::size_t p = d0; p < d0 + s.dir_size; p += 32) {
            Node n;
            n.off = rd_le32(dat, p);
            n.size = rd_le32(dat, p + 4);
            n.unk = rd_le32(dat, p + 8);
            n.flags = rd_le32(dat, p + 12);
            n.name_field.assign(dat.begin() + p + 16, dat.begin() + p + 32);
            n.name = cstr(n.name_field);
            s.nodes.push_back(std::move(n));
        }
        subs.push_back(std::move(s));
    }
    return subs;
}

// Builds the slash-separated group path for every node (parents only).
std::vector<std::string> node_parents(const Sub& s) {
    std::vector<std::string> out(s.nodes.size());
    std::vector<std::pair<std::size_t, std::string>> stack;  // (end index exclusive, name)
    for (std::size_t i = 0; i < s.nodes.size(); ++i) {
        while (!stack.empty() && stack.back().first <= i) stack.pop_back();
        std::string p;
        for (auto& [end, nm] : stack) p += safe_component(nm) + "/";
        out[i] = p;
        if (s.nodes[i].group()) stack.push_back({i + s.nodes[i].subtree_count(), s.nodes[i].name});
    }
    return out;
}

bool name_field_canonical(const Bytes& f, const std::string& name) {
    for (std::size_t i = name.size(); i < f.size(); ++i)
        if (f[i]) return false;
    return true;
}

}  // namespace

int dat_list(const fs::path& hdrp, const fs::path& datp) {
    Bytes hdr = read_file(hdrp), dat = read_file(datp);
    auto subs = parse(hdr, dat);
    for (auto& s : subs) {
        std::printf("sub-archive '%s' base=%s dir_off=%s entries=%u\n", s.name.c_str(), hex32(s.base).c_str(),
                    hex32(s.dir_off).c_str(), s.dir_size / 32);
        auto parents = node_parents(s);
        for (std::size_t i = 0; i < s.nodes.size(); ++i) {
            auto& n = s.nodes[i];
            std::printf("  %4zu %s %10u flags=%s %s%s%s\n", i, hex32(n.off).c_str(), n.size, hex32(n.flags).c_str(),
                        parents[i].c_str(), n.name.c_str(), n.group() ? "/" : "");
        }
    }
    return 0;
}

int dat_extract(const fs::path& hdrp, const fs::path& datp, const fs::path& outdir) {
    Bytes hdr = read_file(hdrp), dat = read_file(datp);
    auto subs = parse(hdr, dat);
    fs::create_directories(outdir);
    std::ofstream m(outdir / "manifest.txt");
    m << "bfnarc-dat version=1\n";
    m << "# data.hdr/data.bin. One 'sub' block per data.hdr record; 'node' lines in directory order.\n";
    m << "datsize size=" << dat.size() << "\n";
    std::size_t files = 0, gaps = 0;
    for (std::size_t si = 0; si < subs.size(); ++si) {
        auto& s = subs[si];
        std::string sname = safe_component(s.name);
        m << "sub base=" << s.base << " dir_off=" << s.dir_off << " dir_size=" << s.dir_size << " h8=" << to_hex(s.h8)
          << " namefield=" << to_hex(trim_zeros(s.hdr_name_field)) << " name=" << pct_encode(s.name) << "\n";
        auto parents = node_parents(s);
        std::set<std::string> used;
        struct Span { std::uint32_t a, b; };
        std::vector<Span> leaves;
        for (std::size_t i = 0; i < s.nodes.size(); ++i) {
            auto& n = s.nodes[i];
            std::string nf = name_field_canonical(n.name_field, n.name) ? "-" : to_hex(trim_zeros(n.name_field));
            m << "node kind=" << (n.group() ? "group" : "file") << " off=" << n.off << " size=" << n.size
              << " unk=" << hex32(n.unk) << " flags=" << hex32(n.flags) << " namefield=" << nf
              << " name=" << pct_encode(n.name);
            if (!n.group()) {
                std::string rel = "files/" + sname + "/" + parents[i] + safe_component(n.name);
                if (!used.insert(rel).second) rel += "~" + std::to_string(i);
                used.insert(rel);
                std::size_t a = std::size_t(s.base) + n.off;
                if (a + n.size > dat.size()) throw Error("entry out of range: " + n.name);
                write_file(outdir / rel, std::span(dat.data() + a, n.size));
                leaves.push_back({n.off, n.off + n.size});
                ++files;
                m << " path=" << rel;
            }
            m << "\n";
        }
        // Non-zero bytes between payloads (stale build leftovers) are kept as gap blobs.
        std::sort(leaves.begin(), leaves.end(), [](auto& x, auto& y) { return x.a < y.a; });
        std::uint32_t pos = 16;
        auto emit_gap = [&](std::uint32_t a, std::uint32_t b) {
            if (b <= a) return;
            std::span<const std::uint8_t> g(dat.data() + s.base + a, b - a);
            if (trim_zeros(g).empty()) return;
            std::string rel = "gaps/" + sname + "_" + hex32(a) + ".bin";
            write_file(outdir / rel, g);
            m << "gap off=" << a << " size=" << (b - a) << " path=" << rel << "\n";
            ++gaps;
        };
        for (auto& l : leaves) {
            emit_gap(pos, l.a);
            pos = std::max(pos, l.b);
        }
        emit_gap(pos, s.dir_off);
        std::uint32_t end = s.base + s.dir_off + s.dir_size;
        std::uint32_t next = si + 1 < subs.size() ? subs[si + 1].base : std::uint32_t(dat.size());
        if (next > end) {
            std::span<const std::uint8_t> g(dat.data() + end, next - end);
            if (!trim_zeros(g).empty()) {
                std::string rel = "gaps/" + sname + "_tail.bin";
                write_file(outdir / rel, g);
                m << "tailgap size=" << g.size() << " path=" << rel << "\n";
            }
        }
    }
    std::printf("%s: %zu sub-archives, %zu files, %zu non-zero gaps written to %s\n", datp.string().c_str(),
                subs.size(), files, gaps, outdir.string().c_str());
    return 0;
}

int dat_pack(const fs::path& dir, const fs::path& hdrp, const fs::path& datp) {
    auto lines = read_manifest(dir / "manifest.txt");
    if (lines.empty() || lines[0].kind != "bfnarc-dat") throw Error("not a dat manifest");
    struct PNode { Node n; std::string path; };
    struct Gap { std::uint32_t off; Bytes data; };
    struct PSub {
        std::string name; Bytes namefield; std::uint32_t base, dir_off, dir_size; Bytes h8;
        std::vector<PNode> nodes; std::vector<Gap> gaps; Bytes tail;
    };
    std::vector<PSub> subs;
    std::uint32_t stored_size = 0;
    for (auto& l : lines) {
        if (l.kind == "datsize") stored_size = l.num("size");
        else if (l.kind == "sub") {
            PSub s;
            s.name = pct_decode(l.get("name"));
            s.namefield = from_hex(l.get("namefield"));
            s.base = l.num("base");
            s.dir_off = l.num("dir_off");
            s.dir_size = l.num("dir_size");
            s.h8 = from_hex(l.get("h8"));
            subs.push_back(std::move(s));
        } else if (l.kind == "node") {
            if (subs.empty()) throw Error("node before sub");
            PNode p;
            p.n.off = l.num("off");
            p.n.size = l.num("size");
            p.n.unk = l.num("unk");
            p.n.flags = l.num("flags");
            p.n.name = pct_decode(l.get("name"));
            Bytes nf = from_hex(l.get("namefield"));
            if (nf.empty()) nf.assign(p.n.name.begin(), p.n.name.end());
            if (nf.size() > 16) throw Error("name too long: " + p.n.name);
            nf.resize(16, 0);
            p.n.name_field = nf;
            if (l.get("kind") == "file") p.path = l.get("path");
            subs.back().nodes.push_back(std::move(p));
        } else if (l.kind == "gap") {
            subs.back().gaps.push_back({l.num("off"), read_file(dir / l.get("path"))});
        } else if (l.kind == "tailgap") {
            subs.back().tail = read_file(dir / l.get("path"));
        }
    }

    Bytes out;
    Bytes hdr;
    for (auto& s : subs) {
        // Load payloads and decide whether the original layout can be kept.
        std::vector<Bytes> data(s.nodes.size());
        bool unchanged = true;
        for (std::size_t i = 0; i < s.nodes.size(); ++i) {
            if (s.nodes[i].n.group()) continue;
            data[i] = read_file(dir / s.nodes[i].path);
            if (data[i].size() != s.nodes[i].n.size) unchanged = false;
        }
        if (!unchanged) {
            // Relayout: payloads in directory order, each 16-byte aligned from +0x10;
            // groups span their descendants, size rounded up to 16; directory 16-byte aligned.
            std::fprintf(stderr, "note: sub-archive '%s' sizes changed; relaying out (gap blobs dropped)\n",
                         s.name.c_str());
            std::uint32_t pos = 16;
            for (std::size_t i = 0; i < s.nodes.size(); ++i) {
                auto& n = s.nodes[i].n;
                if (n.group()) continue;
                pos = align_up(pos, kAlign);
                n.off = pos;
                n.size = std::uint32_t(data[i].size());
                pos += n.size;
            }
            for (std::size_t i = s.nodes.size(); i-- > 0;) {
                auto& g = s.nodes[i].n;
                if (!g.group()) continue;
                std::size_t cnt = g.subtree_count();
                std::uint32_t lo = UINT32_MAX, hi = 0;
                for (std::size_t j = i + 1; j < i + cnt && j < s.nodes.size(); ++j) {
                    auto& c = s.nodes[j].n;
                    if (c.group()) continue;
                    lo = std::min(lo, c.off);
                    hi = std::max(hi, c.off + c.size);
                }
                if (lo == UINT32_MAX) lo = hi = align_up(pos, kAlign);
                g.off = lo;
                g.size = align_up(hi, kAlign) - lo;
            }
            s.gaps.clear();
            s.dir_off = align_up(pos, kAlign);
            s.dir_size = std::uint32_t(s.nodes.size() * 32);
        }
        if (s.dir_size != s.nodes.size() * 32) throw Error("dir_size mismatch for " + s.name);
        std::uint32_t base = std::uint32_t(out.size());
        if (unchanged && base < s.base) {
            out.resize(s.base, 0);
            base = s.base;
        }
        if (base != s.base) std::fprintf(stderr, "note: sub-archive '%s' base %u -> %u\n", s.name.c_str(), s.base, base);
        std::size_t sub_size = std::size_t(s.dir_off) + s.dir_size;
        out.resize(base + sub_size, 0);
        set_le32(out, base, s.dir_off);
        set_le32(out, base + 4, s.dir_size);
        std::copy(s.h8.begin(), s.h8.end(), out.begin() + base + 8);
        for (auto& g : s.gaps) {
            if (g.off + g.data.size() > s.dir_off) throw Error("gap out of range");
            std::copy(g.data.begin(), g.data.end(), out.begin() + base + g.off);
        }
        for (std::size_t i = 0; i < s.nodes.size(); ++i) {
            auto& n = s.nodes[i].n;
            if (!n.group()) {
                if (std::size_t(n.off) + n.size > s.dir_off) throw Error("payload overlaps directory: " + n.name);
                std::copy(data[i].begin(), data[i].end(), out.begin() + base + n.off);
            }
            std::size_t p = std::size_t(base) + s.dir_off + i * 32;
            set_le32(out, p, n.off);
            set_le32(out, p + 4, n.size);
            set_le32(out, p + 8, n.unk);
            set_le32(out, p + 12, n.flags);
            std::copy(n.name_field.begin(), n.name_field.end(), out.begin() + p + 16);
        }
        out.insert(out.end(), s.tail.begin(), s.tail.end());
        Bytes nf = s.namefield.empty() ? Bytes(s.name.begin(), s.name.end()) : s.namefield;
        if (nf.size() > 28) throw Error("sub-archive name too long");
        nf.resize(28, 0);
        hdr.insert(hdr.end(), nf.begin(), nf.end());
        put_le32(hdr, base);
    }
    if (out.size() != stored_size)
        std::fprintf(stderr, "note: data.bin size %u -> %zu\n", stored_size, out.size());
    write_file(hdrp, hdr);
    write_file(datp, out);
    std::printf("wrote %s (%zu bytes) and %s (%zu bytes)\n", hdrp.string().c_str(), hdr.size(), datp.string().c_str(),
                out.size());
    return 0;
}

}  // namespace bfnarc
