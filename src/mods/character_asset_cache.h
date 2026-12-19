#pragma once

// Clean-room runtime extractor that caches the 10 playable non-Raz character meshes (.plb),
// their textures (.dds), and their locomotion/jump/action animations (.jan) from the user's
// own legitimately installed WorkResource/PCLevelPackFiles/*.ppf, *.apf, and PsychonautsData2.pkg
// into WorkResource/ so every playable character works with full textures and animations in
// ALL 50 levels on Linux, macOS, and Windows.
//
// No copyrighted game assets are bundled with psycoopdx; everything is read at runtime from
// the local Psychonauts installation when WorkResource is writable.

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace psycoop {

struct CharacterAssetCacheStats {
    int meshes_written = 0;
    int textures_written = 0;
    int anims_written = 0;
    bool skipped_cached = false;
    bool writable = false;
};

namespace detail {

inline std::uint16_t read_le16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0]) |
           (static_cast<std::uint16_t>(p[1]) << 8);
}

inline std::uint32_t read_le32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

inline void write_le32(std::uint8_t* p, std::uint32_t v) {
    p[0] = static_cast<std::uint8_t>(v & 0xFFu);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
}

inline std::string to_lower_slash(std::string s) {
    for (char& c : s) {
        if (c == '\\') c = '/';
        else c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

inline bool read_file_bytes(const std::filesystem::path& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    const auto sz = in.tellg();
    if (sz <= 0) return false;
    out.resize(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    return static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), sz));
}

inline bool write_file_bytes(const std::filesystem::path& path, const std::uint8_t* data, std::size_t len) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    // Write atomically via a unique temp file so simultaneous Host + Client instances never truncate each other
    const auto uniq = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto tmp = std::filesystem::path(path.string() + ".tmp." + std::to_string(uniq));
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
        if (!out.good()) {
            out.close();
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

// Computes raw mipmap payload size for Psychonauts TPAK bitmap formats.
inline std::size_t compute_mip_chain_bytes(std::uint32_t fmt, std::uint32_t w, std::uint32_t h, std::uint32_t mips) {
    if (w == 0 || h == 0 || w > 8192 || h > 8192 || mips == 0 || mips > 16) return 0;
    std::size_t total = 0;
    std::uint32_t cw = w;
    std::uint32_t ch = h;
    for (std::uint32_t m = 0; m < mips; ++m) {
        if (fmt == 9) { // DXT1
            total += static_cast<std::size_t>(std::max<std::uint32_t>(1, (cw + 3) / 4)) *
                     static_cast<std::size_t>(std::max<std::uint32_t>(1, (ch + 3) / 4)) * 8u;
        } else if (fmt == 10 || fmt == 11) { // DXT3 / DXT5
            total += static_cast<std::size_t>(std::max<std::uint32_t>(1, (cw + 3) / 4)) *
                     static_cast<std::size_t>(std::max<std::uint32_t>(1, (ch + 3) / 4)) * 16u;
        } else if (fmt == 0) { // A8R8G8B8
            total += static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch) * 4u;
        } else if (fmt == 1) { // R8G8B8
            total += static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch) * 3u;
        } else if (fmt == 2 || fmt == 3 || fmt == 4) { // 16-bit RGB/ARGB
            total += static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch) * 2u;
        } else {
            return 0;
        }
        cw = std::max<std::uint32_t>(1, cw / 2);
        ch = std::max<std::uint32_t>(1, ch / 2);
    }
    return total;
}

// Builds a standard 128-byte DirectDraw Surface ("DDS ") header matching Psychonauts' TextureFormatFromDDSHeader.
inline bool build_dds_header(std::uint8_t hdr[128], std::uint32_t fmt, std::uint32_t w,
                             std::uint32_t h, std::uint32_t mips, bool is_cubemap) {
    std::memset(hdr, 0, 128);
    hdr[0] = 'D'; hdr[1] = 'D'; hdr[2] = 'S'; hdr[3] = ' ';
    write_le32(hdr + 4, 124); // dwSize
    std::uint32_t flags = 0x1u | 0x2u | 0x4u | 0x1000u; // CAPS | HEIGHT | WIDTH | PIXELFORMAT
    if (mips > 1) flags |= 0x20000u; // MIPMAPCOUNT
    const bool is_dxt = (fmt == 9 || fmt == 10 || fmt == 11);
    flags |= is_dxt ? 0x80000u : 0x8u; // LINEARSIZE vs PITCH
    write_le32(hdr + 8, flags);
    write_le32(hdr + 12, h);
    write_le32(hdr + 16, w);
    if (is_dxt) {
        const std::uint32_t bsz = (fmt == 9) ? 8u : 16u;
        write_le32(hdr + 20, std::max<std::uint32_t>(1, (w + 3) / 4) * std::max<std::uint32_t>(1, (h + 3) / 4) * bsz);
    } else {
        const std::uint32_t bpp = (fmt == 0) ? 4u : (fmt == 1 ? 3u : 2u);
        write_le32(hdr + 20, w * bpp);
    }
    write_le32(hdr + 28, mips);

    // DDS_PIXELFORMAT at offset 76 (4 + 72)
    write_le32(hdr + 76, 32); // pf.dwSize
    if (fmt == 9) {
        write_le32(hdr + 80, 0x4u); // DDPF_FOURCC
        std::memcpy(hdr + 84, "DXT1", 4);
    } else if (fmt == 10) {
        write_le32(hdr + 80, 0x4u);
        std::memcpy(hdr + 84, "DXT3", 4);
    } else if (fmt == 11) {
        write_le32(hdr + 80, 0x4u);
        std::memcpy(hdr + 84, "DXT5", 4);
    } else if (fmt == 0) { // A8R8G8B8
        write_le32(hdr + 80, 0x41u); // DDPF_RGB | DDPF_ALPHAPIXELS
        write_le32(hdr + 88, 32);
        write_le32(hdr + 92, 0x00FF0000u);
        write_le32(hdr + 96, 0x0000FF00u);
        write_le32(hdr + 100, 0x000000FFu);
        write_le32(hdr + 104, 0xFF000000u);
    } else if (fmt == 1) { // R8G8B8
        write_le32(hdr + 80, 0x40u); // DDPF_RGB
        write_le32(hdr + 88, 24);
        write_le32(hdr + 92, 0x00FF0000u);
        write_le32(hdr + 96, 0x0000FF00u);
        write_le32(hdr + 100, 0x000000FFu);
    } else if (fmt == 2) { // R5G6B5
        write_le32(hdr + 80, 0x40u);
        write_le32(hdr + 88, 16);
        write_le32(hdr + 92, 0xF800u);
        write_le32(hdr + 96, 0x07E0u);
        write_le32(hdr + 100, 0x001Fu);
    } else if (fmt == 3) { // A1R5G5B5
        write_le32(hdr + 80, 0x41u);
        write_le32(hdr + 88, 16);
        write_le32(hdr + 92, 0x7C00u);
        write_le32(hdr + 96, 0x03E0u);
        write_le32(hdr + 100, 0x001Fu);
        write_le32(hdr + 104, 0x8000u);
    } else if (fmt == 4) { // A4R4G4B4
        write_le32(hdr + 80, 0x41u);
        write_le32(hdr + 88, 16);
        write_le32(hdr + 92, 0x0F00u);
        write_le32(hdr + 96, 0x00F0u);
        write_le32(hdr + 100, 0x000Fu);
        write_le32(hdr + 104, 0xF000u);
    } else {
        return false;
    }

    std::uint32_t caps = 0x1000u; // DDSCAPS_TEXTURE
    if (mips > 1 || is_cubemap) caps |= 0x8u; // DDSCAPS_COMPLEX
    if (mips > 1) caps |= 0x400000u; // DDSCAPS_MIPMAP
    write_le32(hdr + 108, caps);
    if (is_cubemap) {
        write_le32(hdr + 112, 0xFE00u); // DDSCAPS2_CUBEMAP | ALLFACES
    }
    return true;
}

struct MpakEntry {
    std::size_t offset = 0;
    std::size_t size = 0;
};

struct TpakEntry {
    std::size_t data_offset = 0;
    std::size_t data_size = 0;
    std::uint32_t fmt = 0;
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    std::uint32_t mips = 0;
    bool is_cubemap = false;
};

inline std::unordered_map<std::string, MpakEntry> index_ppf_mpak(const std::vector<std::uint8_t>& ppf) {
    std::unordered_map<std::string, MpakEntry> out;
    const char magic[4] = {'M', 'P', 'A', 'K'};
    auto it = std::search(ppf.begin(), ppf.end(), magic, magic + 4);
    if (it == ppf.end()) return out;
    std::size_t pos = static_cast<std::size_t>(it - ppf.begin()) + 4;
    if (pos + 2 > ppf.size()) return out;
    const std::uint16_t count = read_le16(ppf.data() + pos);
    pos += 2;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (pos + 2 > ppf.size()) break;
        const std::uint16_t slen = read_le16(ppf.data() + pos);
        pos += 2;
        if (pos + slen + 6 > ppf.size()) break;
        std::size_t name_len = slen;
        while (name_len > 0 && ppf[pos + name_len - 1] == 0) --name_len;
        std::string name(reinterpret_cast<const char*>(ppf.data() + pos), name_len);
        pos += slen;
        // u16 dtype, u32 blob_size
        const std::uint32_t blob_size = read_le32(ppf.data() + pos + 2);
        pos += 6;
        if (pos + blob_size > ppf.size()) break;
        out[to_lower_slash(name)] = MpakEntry{pos, blob_size};
        pos += blob_size;
    }
    return out;
}

inline std::unordered_map<std::string, TpakEntry> index_ppf_tpak(const std::vector<std::uint8_t>& ppf) {
    std::unordered_map<std::string, TpakEntry> out;
    const char mpak_magic[4] = {'M', 'P', 'A', 'K'};
    auto mpak_it = std::search(ppf.begin(), ppf.end(), mpak_magic, mpak_magic + 4);
    const std::size_t tpak_end = (mpak_it == ppf.end()) ? ppf.size()
                                                        : static_cast<std::size_t>(mpak_it - ppf.begin());
    const char needle[9] = {'t', 'e', 'x', 't', 'u', 'r', 'e', 's', '\\'};
    std::size_t pos = 2;
    while (pos + 16 < tpak_end) {
        auto hit = std::search(ppf.begin() + static_cast<std::ptrdiff_t>(pos),
                               ppf.begin() + static_cast<std::ptrdiff_t>(tpak_end),
                               needle, needle + 9,
                               [](std::uint8_t a, char b) {
                                   return std::tolower(a) == static_cast<unsigned char>(b);
                               });
        if (hit == ppf.begin() + static_cast<std::ptrdiff_t>(tpak_end)) break;
        const std::size_t str_start = static_cast<std::size_t>(hit - ppf.begin());
        pos = str_start + 9;
        if (str_start < 2) continue;
        const std::uint16_t slen = read_le16(ppf.data() + str_start - 2);
        if (slen < 14 || slen > 256 || str_start + slen + 44 > tpak_end) continue;
        if (ppf[str_start + slen - 1] != 0) continue;
        std::string name(reinterpret_cast<const char*>(ppf.data() + str_start), slen - 1);
        std::string low = to_lower_slash(name);
        if (low.size() < 4 || low.substr(low.size() - 4) != ".dds") continue;
        const std::size_t hdr_off = str_start + slen;
        const std::uint32_t fmt = read_le32(ppf.data() + hdr_off + 4);
        const std::uint32_t f1 = read_le32(ppf.data() + hdr_off + 8);
        const std::uint32_t w = read_le32(ppf.data() + hdr_off + 16);
        const std::uint32_t h = read_le32(ppf.data() + hdr_off + 20);
        const std::uint32_t mips = read_le32(ppf.data() + hdr_off + 24);
        const bool is_cube = (f1 == 1u);
        const std::size_t face_bytes = compute_mip_chain_bytes(fmt, w, h, mips);
        const std::size_t total_bytes = face_bytes * (is_cube ? 6u : 1u);
        const std::size_t data_off = hdr_off + 44;
        if (total_bytes > 0 && data_off + total_bytes <= tpak_end) {
            out[low] = TpakEntry{data_off, total_bytes, fmt, w, h, mips, is_cube};
            pos = data_off + total_bytes;
        }
    }
    return out;
}

inline std::vector<std::string> scan_plb_texture_refs(const std::uint8_t* data, std::size_t len) {
    std::vector<std::string> refs;
    std::unordered_set<std::string> seen;
    std::size_t i = 0;
    while (i < len) {
        if (data[i] >= 0x20 && data[i] <= 0x7E) {
            const std::size_t start = i;
            while (i < len && data[i] >= 0x20 && data[i] <= 0x7E) ++i;
            const std::size_t slen = i - start;
            if (slen >= 6 && slen <= 220) {
                std::string s(reinterpret_cast<const char*>(data + start), slen);
                std::string low = to_lower_slash(s);
                if (low.size() >= 4 &&
                    (low.substr(low.size() - 4) == ".tga" || low.substr(low.size() - 4) == ".dds")) {
                    // Replace .tga -> .dds and trim prefix up to textures/
                    low.replace(low.size() - 4, 4, ".dds");
                    const std::size_t ti = low.find("textures/");
                    std::string key = (ti != std::string::npos) ? low.substr(ti) : low;
                    if (seen.insert(key).second) {
                        refs.push_back(key);
                    }
                }
            }
        } else {
            ++i;
        }
    }
    return refs;
}

struct ApfAnimEntry {
    std::uint32_t pkg_offset = 0;
    std::uint32_t pkg_size = 0;
};

inline std::unordered_map<std::string, ApfAnimEntry> index_apf_anims(const std::vector<std::uint8_t>& apf) {
    std::unordered_map<std::string, ApfAnimEntry> out;
    if (apf.size() < 16 || std::memcmp(apf.data(), "KAPA", 4) != 0) return out;
    const char btsa[4] = {'B', 'T', 'S', 'A'};
    std::size_t pos = 8;
    while (pos + 16 < apf.size()) {
        auto it = std::search(apf.begin() + static_cast<std::ptrdiff_t>(pos), apf.end(), btsa, btsa + 4);
        if (it == apf.end()) break;
        const std::size_t tag = static_cast<std::size_t>(it - apf.begin());
        if (tag + 6 > apf.size()) break;
        const std::uint16_t slen = read_le16(apf.data() + tag + 4);
        if (slen < 8 || slen > 256 || tag + 6 + slen + 8 > apf.size()) {
            pos = tag + 4;
            continue;
        }
        std::size_t name_len = slen;
        while (name_len > 0 && apf[tag + 6 + name_len - 1] == 0) --name_len;
        std::string name(reinterpret_cast<const char*>(apf.data() + tag + 6), name_len);
        const std::uint32_t off = read_le32(apf.data() + tag + 6 + slen);
        const std::uint32_t sz = read_le32(apf.data() + tag + 6 + slen + 4);
        if (sz > 0 && sz < 8u * 1024u * 1024u) {
            out[to_lower_slash(name)] = ApfAnimEntry{off, sz};
        }
        pos = tag + 6 + slen + 8;
    }
    return out;
}

} // namespace detail

// Finds WorkResource directory relative to the game directory (or CWD).
inline std::filesystem::path find_work_resource_dir(const std::filesystem::path& base_dir = {}) {
    std::vector<std::filesystem::path> candidates;
    if (!base_dir.empty()) {
        candidates.push_back(base_dir / "WorkResource");
        // Native macOS Psychonauts.app bundle places WorkResource at Contents/WorkResource
        // alongside Contents/MacOS/Psychonauts (and Contents/Psychonautsdata2.pkg).
        candidates.push_back(base_dir / ".." / "WorkResource");
        candidates.push_back(base_dir / ".." / "Resources" / "WorkResource");
    }
    candidates.push_back(std::filesystem::path("WorkResource"));
    candidates.push_back(std::filesystem::path("../WorkResource"));
    candidates.push_back(std::filesystem::path("../Resources/WorkResource"));
    std::error_code ec;
    for (const auto& c : candidates) {
        if (std::filesystem::is_directory(c / "PCLevelPackFiles", ec)) {
            return c;
        }
    }
    return {};
}

// Extracts the 10 non-Raz playable character meshes, textures, and native animations once into
// WorkResource/ so ALL 11 characters load with full models, textures, and animations in every level.
inline CharacterAssetCacheStats ensure_character_assets_cached(const std::filesystem::path& work_resource_dir) {
    CharacterAssetCacheStats stats{};
    if (work_resource_dir.empty()) return stats;

    std::error_code ec;
    const auto pack_dir = work_resource_dir / "PCLevelPackFiles";
    if (!std::filesystem::is_directory(pack_dir, ec)) {
        return stats;
    }

    const auto marker = work_resource_dir / "characters" / ".psycoopdx_cache_v5";
    if (std::filesystem::is_regular_file(marker, ec)) {
        stats.skipped_cached = true;
        stats.writable = true;
        return stats;
    }

    // Probe write permission with a unique temp filename (multi-instance safe)
    std::filesystem::create_directories(work_resource_dir / "characters", ec);
    if (ec) {
        return stats;
    }
    const auto probe_path = std::filesystem::path(
        marker.string() + ".probe." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        std::ofstream probe(probe_path, std::ios::binary | std::ios::trunc);
        if (!probe.is_open()) {
            return stats;
        }
        probe << "probe";
    }
    std::filesystem::remove(probe_path, ec);
    stats.writable = true;

    struct MeshSource {
        const char* ppf_name;
        const char* mesh_path;
    };
    static constexpr MeshSource kMeshes[] = {
        {"CAMA.ppf", "characters/lili.plb"},
        {"CAMA.ppf", "characters/janitor.plb"},
        {"CAMA.ppf", "characters/dart_straightjacket.plb"},
        {"CAMA.ppf", "characters/bobbyziltch.plb"},
        {"CAMA.ppf", "characters/censorlevel1.plb"},
        {"CABH.ppf", "characters/dogen.plb"},
        {"CABH.ppf", "characters/milla.plb"},
        {"CASA.ppf", "characters/sasha.plb"},
        {"CAKC.ppf", "characters/coach.plb"},
        {"MMI1.ppf", "characters/boyd.plb"},
    };

    // Group by source .ppf so each packfile is only read once
    std::unordered_map<std::string, std::vector<std::string>> meshes_by_ppf;
    for (const auto& m : kMeshes) {
        meshes_by_ppf[m.ppf_name].push_back(m.mesh_path);
    }

    for (const auto& kv : meshes_by_ppf) {
        std::vector<std::uint8_t> ppf;
        if (!detail::read_file_bytes(pack_dir / kv.first, ppf)) continue;
        const auto mpak = detail::index_ppf_mpak(ppf);
        const auto tpak = detail::index_ppf_tpak(ppf);

        for (const auto& mesh_rel : kv.second) {
            auto mit = mpak.find(mesh_rel);
            if (mit == mpak.end()) continue;
            const auto out_mesh = work_resource_dir / mesh_rel;
            if (!std::filesystem::is_regular_file(out_mesh, ec)) {
                if (detail::write_file_bytes(out_mesh, ppf.data() + mit->second.offset, mit->second.size)) {
                    ++stats.meshes_written;
                }
            }

            // Extract every referenced texture from this .ppf's TPAK into WorkResource/Textures/...
            const auto tex_refs = detail::scan_plb_texture_refs(ppf.data() + mit->second.offset, mit->second.size);
            for (const auto& ref : tex_refs) {
                auto tit = tpak.find(ref);
                if (tit == tpak.end()) {
                    // Fallback: match by filename if path differed slightly inside the .plb
                    const std::size_t slash = ref.rfind('/');
                    const std::string bn = (slash != std::string::npos) ? ref.substr(slash) : ("/" + ref);
                    for (auto it2 = tpak.begin(); it2 != tpak.end(); ++it2) {
                        if (it2->first.size() >= bn.size() &&
                            it2->first.compare(it2->first.size() - bn.size(), bn.size(), bn) == 0) {
                            tit = it2;
                            break;
                        }
                    }
                }
                if (tit == tpak.end()) continue;
                // Preserve existing WorkResource/Textures directory casing on case-sensitive filesystems
                std::string rel_tex = tit->first;
                if (rel_tex.rfind("textures/", 0) == 0) {
                    rel_tex[0] = 'T';
                }
                const auto out_tex = work_resource_dir / rel_tex;
                if (std::filesystem::is_regular_file(out_tex, ec)) continue;

                std::uint8_t dds_hdr[128];
                if (!detail::build_dds_header(dds_hdr, tit->second.fmt, tit->second.w, tit->second.h,
                                              tit->second.mips, tit->second.is_cubemap)) {
                    continue;
                }
                std::vector<std::uint8_t> dds_file(128 + tit->second.data_size);
                std::memcpy(dds_file.data(), dds_hdr, 128);
                std::memcpy(dds_file.data() + 128, ppf.data() + tit->second.data_offset, tit->second.data_size);
                if (detail::write_file_bytes(out_tex, dds_file.data(), dds_file.size())) {
                    ++stats.textures_written;
                }
            }
        }
    }

    // Extract native character locomotion, jump, and action .jan animations from PsychonautsData2.pkg
    // (or Psychonautsdata2.pkg on macOS GOG bundles) using the tiny .apf stub offset tables so every
    // character's exact skeleton-matched anims load in ALL 50 levels with zero joint-count mismatches.
    std::filesystem::path pkg_path = work_resource_dir.parent_path() / "PsychonautsData2.pkg";
    if (!std::filesystem::is_regular_file(pkg_path, ec)) {
        pkg_path = work_resource_dir.parent_path() / "Psychonautsdata2.pkg";
    }
    std::ifstream pkg_in(pkg_path, std::ios::binary);
    if (pkg_in.is_open()) {
        struct AnimSource {
            const char* apf_name;
            const char* anim_path;
        };
        static constexpr AnimSource kAnims[] = {
            // Lili (native lili skeleton + shared campkids locomotion rig)
            {"CABH.apf", "anims/lili/lili_waitcycle.jan"},
            {"CABH.apf", "anims/lili/flinch.jan"},
            {"CABH.apf", "anims/lili/punch.jan"},
            {"BBA1.apf", "anims/lili/smellflower.jan"},
            {"CABH.apf", "anims/campkids/run01.jan"},
            {"CABH.apf", "anims/campkids/walk01.jan"},
            {"CAMA.apf", "anims/campkids/jumpjoy01.jan"},
            {"CABH.apf", "anims/campkids/tked_land.jan"},
            // Dogen (native dogen skeleton)
            {"BBA1.apf", "anims/dogen/idle1.jan"},
            {"CABH.apf", "anims/dogen/breathe_posea.jan"},
            {"BBA1.apf", "anims/dogen/runpanic.jan"},
            {"CABH.apf", "anims/dogen/fall_loop.jan"},
            {"CABH.apf", "anims/dogen/fall_end.jan"},
            {"CABH.apf", "anims/dogen/punch_priority.jan"},
            {"BBA1.apf", "anims/dogen/punchreaction.jan"},
            {"CABU.apf", "anims/dogen/talk_hand_rt.jan"},
            // Sasha Nein (native sasha skeleton + skeleton-matched adult walk)
            {"CABU.apf", "anims/sasha/sasha_idle1.jan"},
            {"MMI1.apf", "anims/gman/walk.jan"},
            {"CASA.apf", "anims/sasha/jumpon_reaction.jan"},
            {"ASLB.apf", "anims/sasha/sashapsiblast.jan"},
            {"ASLB.apf", "anims/sasha/sasha_psiblast_reaction.jan"},
            {"ASCO.apf", "anims/sasha/sashagesture1.jan"},
            // Milla Vodello (native milla skeleton + skeleton-matched female walk)
            {"CABH.apf", "anims/milla/meditate.jan"},
            {"ASCO.apf", "anims/shegore/walk.jan"},
            {"ASCO.apf", "anims/shegore/shegore_run.jan"},
            {"CABH.apf", "anims/milla/millatk.jan"},
            {"ASLB.apf", "anims/milla/milla_psiblast.jan"},
            {"ASLB.apf", "anims/milla/milla_psiblast_reaction.jan"},
            {"MIFL.apf", "anims/milla/idle01.jan"},
            {"MIFL.apf", "anims/milla/milla_danceloop01.jan"},
            // Ford Cruller (native janitor skeleton)
            {"CABH.apf", "anims/janitor/idle1_janitor.jan"},
            {"CABH.apf", "anims/janitor/walk_janitor.jan"},
            {"CABH.apf", "anims/janitor/walk_scout.jan"},
            {"CABH.apf", "anims/janitor/jumpon_reaction.jan"},
            {"CABH.apf", "anims/janitor/fordtk.jan"},
            {"CABH.apf", "anims/janitor/ninja_slap.jan"},
            {"CABU.apf", "anims/janitor/pointup.jan"},
            // Coach Oleander (native coach skeleton + kid_coach run/walk rig)
            {"BBA1.apf", "anims/coach/coach_breathe.jan"},
            {"CABU.apf", "anims/coach/coach_radioidle1.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_run.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_walk.jan"},
            {"CABU.apf", "anims/coach/coach_psiblast_reaction.jan"},
            {"CABU.apf", "anims/coach/yourlatesoldier.jan"},
            // Boyd Cooper (native boyd skeleton)
            {"MMDM.apf", "anims/boyd/idle1.jan"},
            {"MMDM.apf", "anims/boyd/talk.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_walk.jan"},
            {"ASGR.apf", "anims/boyd/tk.jan"},
            {"ASGR.apf", "anims/boyd/firestarting.jan"},
            {"MMI1.apf", "anims/boyd/flinch.jan"},
            // Bobby Zilch (native bobby skeleton)
            {"CABH.apf", "anims/bobby/b_breathe.jan"},
            {"CABH.apf", "anims/bobby/talk_loop.jan"},
            {"CABH.apf", "anims/bobby/run.jan"},
            {"CABH.apf", "anims/bobby/walk.jan"},
            {"CABH.apf", "anims/bobby/punch.jan"},
            {"CABH.apf", "anims/bobby/flinch.jan"},
            {"BBA1.apf", "anims/bobby/jumpontorail.jan"},
            {"BBA1.apf", "anims/bobby/a_taunt01.jan"},
            // Censor (native censor1l skeleton)
            {"BVRB.apf", "anims/censor1l/idle1.jan"},
            {"BVRB.apf", "anims/censor1l/run3.jan"},
            {"BVRB.apf", "anims/censor1l/jump_loop.jan"},
            {"BVRB.apf", "anims/censor1l/jump_end.jan"},
            {"BVRB.apf", "anims/censor1l/melee1_scaled.jan"},
            {"BVRB.apf", "anims/censor1l/melee2_scaled.jan"},
            {"BVRB.apf", "anims/censor1l/damagefront_med.jan"},
            {"BVRB.apf", "anims/censor1l/scold.jan"},
        };

        std::unordered_map<std::string, std::vector<std::string>> anims_by_apf;
        for (const auto& a : kAnims) {
            anims_by_apf[a.apf_name].push_back(a.anim_path);
        }

        std::vector<std::uint8_t> buf;
        std::unordered_set<std::string> missing_anims;
        for (const auto& kv : anims_by_apf) {
            std::vector<std::uint8_t> apf;
            const bool loaded_apf = detail::read_file_bytes(pack_dir / kv.first, apf);
            const auto idx = loaded_apf ? detail::index_apf_anims(apf)
                                        : std::unordered_map<std::string, detail::ApfAnimEntry>{};
            for (const auto& anim_rel : kv.second) {
                const auto out_anim = work_resource_dir / anim_rel;
                if (std::filesystem::is_regular_file(out_anim, ec)) continue;
                auto ait = idx.find(anim_rel);
                if (ait == idx.end()) {
                    missing_anims.insert(anim_rel);
                    continue;
                }
                buf.resize(ait->second.pkg_size);
                pkg_in.clear();
                pkg_in.seekg(static_cast<std::streamoff>(ait->second.pkg_offset), std::ios::beg);
                if (pkg_in.read(reinterpret_cast<char*>(buf.data()),
                                static_cast<std::streamsize>(ait->second.pkg_size))) {
                    if (detail::write_file_bytes(out_anim, buf.data(), buf.size())) {
                        ++stats.anims_written;
                    }
                }
            }
        }
        // Fallback scan across all .apf files if any anim wasn't in its primary .apf (handles regional/port variants)
        if (!missing_anims.empty()) {
            for (const auto& entry : std::filesystem::directory_iterator(pack_dir, ec)) {
                if (missing_anims.empty()) break;
                if (!entry.is_regular_file() || entry.path().extension() != ".apf") continue;
                std::vector<std::uint8_t> apf;
                if (!detail::read_file_bytes(entry.path(), apf)) continue;
                const auto idx = detail::index_apf_anims(apf);
                for (auto it = missing_anims.begin(); it != missing_anims.end();) {
                    auto ait = idx.find(*it);
                    if (ait != idx.end()) {
                        buf.resize(ait->second.pkg_size);
                        pkg_in.clear();
                        pkg_in.seekg(static_cast<std::streamoff>(ait->second.pkg_offset), std::ios::beg);
                        if (pkg_in.read(reinterpret_cast<char*>(buf.data()),
                                        static_cast<std::streamsize>(ait->second.pkg_size))) {
                            if (detail::write_file_bytes(work_resource_dir / *it, buf.data(), buf.size())) {
                                ++stats.anims_written;
                            }
                        }
                        it = missing_anims.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }
    }

    // Write marker only once both core character meshes AND key native animations are verified on disk
    const bool has_meshes = stats.meshes_written > 0 ||
                            std::filesystem::is_regular_file(work_resource_dir / "characters" / "sasha.plb", ec);
    const bool has_anims = stats.anims_written > 0 ||
                           (std::filesystem::is_regular_file(work_resource_dir / "anims" / "campkids" / "run01.jan", ec) &&
                            std::filesystem::is_regular_file(work_resource_dir / "anims" / "gman" / "walk.jan", ec));
    if (has_meshes && has_anims) {
        const std::string tag = "psycoopdx-character-cache-v5\n";
        detail::write_file_bytes(marker, reinterpret_cast<const std::uint8_t*>(tag.data()), tag.size());
    }
    return stats;
}

} // namespace psycoop
