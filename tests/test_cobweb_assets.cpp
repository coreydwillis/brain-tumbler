#include "mods/character_asset_cache.h"

#include <cstdlib>
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << "Failed at " << __LINE__ << ": " #x "\n"; std::abort(); } } while (false)

int main() {
    using namespace psycoop;
    namespace fs = std::filesystem;
    using Bytes = std::vector<std::uint8_t>;
    Bytes pack;
    const auto text = [&](const std::string& s) { pack.insert(pack.end(), s.begin(), s.end()); };
    const auto u16 = [&](std::size_t n) { detail::write_le16(pack, static_cast<std::uint16_t>(n)); };
    const auto u32 = [&](std::size_t n) { detail::append_le32(pack, static_cast<std::uint32_t>(n)); };
    const std::string texture = "textures\\collectibles\\cobwebs\\cobweb.dds";
    const std::string mesh = "globalmodels\\co_collectibles\\co_cobweb.plb";
    u16(texture.size() + 1);
    text(texture); pack.push_back(0);
    u32(0); u32(9); u32(0); u32(0); u32(4); u32(4); u32(1);
    for (int i = 0; i < 4; ++i) u32(0);
    for (int i = 0; i < 8; ++i) pack.push_back(42);
    text("MPAK"); u16(1); u16(mesh.size() + 1); text(mesh); pack.push_back(0); u16(3);
    u32(texture.size() + 1); text(texture); pack.push_back(0);

    const auto dir = fs::temp_directory_path() / ("brain-tumbler-cobweb-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(!fs::exists(dir));
    CHECK(!cache_cobweb_assets_from_pack(dir, {}));
    CHECK(cache_cobweb_assets_from_pack(dir, pack));
    const auto mesh_path = dir / "GlobalModels/CO_Collectibles/Co_Cobweb.plb";
    const auto tex_path = dir / "Textures/Collectibles/Cobwebs/cobweb.dds";
    Bytes mesh_data, tex_data;
    CHECK(detail::read_file_bytes(mesh_path, mesh_data));
    CHECK(detail::read_file_bytes(tex_path, tex_data));
    CHECK(mesh_data.size() == texture.size() + 1);
    CHECK(tex_data.size() == 136 && std::memcmp(tex_data.data(), "DDS ", 4) == 0);
    CHECK(fs::is_regular_file(dir / ".brain_tumbler_cobweb_cache_v1"));
    // Existing user files are left alone even on a repeat run.
    const Bytes replacement{1, 2, 3};
    CHECK(detail::write_file_bytes(mesh_path, replacement.data(), replacement.size()));
    CHECK(cache_cobweb_assets_from_pack(dir, pack));
    CHECK(detail::read_file_bytes(mesh_path, mesh_data) && mesh_data == replacement);
    fs::remove_all(dir);
}
