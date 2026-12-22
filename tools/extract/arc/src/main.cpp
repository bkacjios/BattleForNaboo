// bfnarc: lossless extractor/repacker for the data.hdr/data.bin archive of Star Wars: Battle for Naboo (PC).
//
//   bfnarc list    <data.hdr>
//   bfnarc extract <data.hdr> <outdir>
//   bfnarc pack    <dir>      <data.hdr>
//
// data.bin is the file beside data.hdr.
#include <cstdio>

#include "common.hpp"

using namespace bfnarc;

int main(int argc, char** argv) {
    std::string cmd = argc > 1 ? argv[1] : "";
    try {
        if (cmd == "list" && argc == 3) return dat_list(argv[2], fs::path(argv[2]).replace_extension(".bin"));
        if (cmd == "extract" && argc == 4)
            return dat_extract(argv[2], fs::path(argv[2]).replace_extension(".bin"), argv[3]);
        if (cmd == "pack" && argc == 4) return dat_pack(argv[2], argv[3], fs::path(argv[3]).replace_extension(".bin"));
    } catch (const std::exception& e) {
        std::fprintf(stderr, "bfnarc: error: %s\n", e.what());
        return 1;
    }
    std::fprintf(stderr, "usage:\n  bfnarc list <data.hdr>\n  bfnarc extract <data.hdr> <outdir>\n"
                         "  bfnarc pack <dir> <data.hdr>\n");
    return 2;
}
