/* Local Xbox disc access and experimental PC level pack preparation.
 * Included by cut-levels.cpp. Disc images are always opened read-only. */
namespace prototype {

struct File { uint64_t offset, size; };

class Disc {
    std::ifstream file;
    uint64_t size = 0;
    std::set<uint64_t> directories;
    std::map<std::string, File> levels_;
    Bytes at(uint64_t offset, uint64_t count) {
        if (offset > size || count > size - offset || count > 256ull * 1024 * 1024)
            throw Error("the Xbox disc image is cut short or has an unknown layout");
        Bytes b((size_t)count, '\0');
        file.clear();
        file.seekg((std::streamoff)offset);
        if (count && !file.read(&b[0], (std::streamsize)count)) throw Error("the Xbox disc image can't be read");
        return b;
    }
    void directory(uint64_t offset, uint32_t count, unsigned depth, const std::string &parent) {
        if (depth > 16 || count > 16 * 1024 * 1024 || !directories.insert(offset).second)
            throw Error("the Xbox disc directory has an unknown layout");
        Bytes b = at(offset, count);
        std::set<size_t> seen;
        std::vector<size_t> pending{0};
        while (!pending.empty()) {
            size_t pos = pending.back(); pending.pop_back();
            if (!seen.insert(pos).second || pos + 14 > b.size()) throw Error("the Xbox disc directory is damaged");
            uint16_t left = get<uint16_t>(&b[pos]), right = get<uint16_t>(&b[pos + 2]);
            uint32_t sector = get<uint32_t>(&b[pos + 4]), length = get<uint32_t>(&b[pos + 8]);
            unsigned char flags = (unsigned char)b[pos + 12], n = (unsigned char)b[pos + 13];
            if (!n || pos + 14 + n > b.size()) throw Error("the Xbox disc directory is damaged");
            std::string name = lower(b.substr(pos + 14, n));
            if (left) pending.push_back(4u * left);
            if (right) pending.push_back(4u * right);
            uint64_t start = SECTOR * sector;
            if (start > size || length > size - start) throw Error("the Xbox disc directory points outside the image");
            if ((flags & 16) && ((parent.empty() && name == "workresource") ||
                                 (parent == "workresource/" && name == "levelpackfiles")))
                directory(start, length, depth + 1, parent + name + "/");
            else if (!(flags & 16) && parent == "workresource/levelpackfiles/" && ends_with(name, ".ppf")) {
                std::string code = name.substr(0, name.size() - 4);
                if (code != "common" && !code.empty() && code.size() <= 32 &&
                    code.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos) {
                    if (!levels_.emplace(code, File{start, length}).second) throw Error("duplicate Xbox level name");
                }
            }
        }
    }
public:
    explicit Disc(const fs::path &input) {
        fs::path image = input;
        if (fs::is_directory(input)) {
            std::vector<fs::path> images;
            for (const auto &entry : fs::directory_iterator(input)) {
                std::string ext = lower(entry.path().extension().u8string());
                if (entry.is_regular_file() && (ext == ".iso" || ext == ".bin")) images.push_back(entry.path());
            }
            if (images.size() != 1) throw Error("choose a folder with one Xbox .iso or .bin file, or choose the image itself");
            image = images[0];
        }
        file.open(image, std::ios::binary);
        if (!file) throw Error("the Xbox disc image can't be opened");
        file.seekg(0, std::ios::end);
        auto end = file.tellg();
        if (end < 0) throw Error("the Xbox disc image can't be read");
        size = (uint64_t)end;
        Bytes descriptor = at(0x10000, 28);
        if (descriptor.compare(0, 20, "MICROSOFT*XBOX*MEDIA") != 0)
            throw Error("this isn't a supported Xbox disc image");
        directory(SECTOR * get<uint32_t>(&descriptor[20]), get<uint32_t>(&descriptor[24]), 0, "");
        if (!levels_.count("cali")) throw Error("this Xbox image doesn't contain Psychonauts level packs");
    }
    const std::map<std::string, File> &levels() const { return levels_; }
    Bytes read(const std::string &code) {
        auto i = levels_.find(code);
        if (i == levels_.end()) throw Error("that level isn't on the Xbox disc");
        return at(i->second.offset, i->second.size);
    }
};

struct PackParts {
    std::vector<Pack::Entry> models, scripts;
    Bytes scene;
    uint32_t version;
};

/* Xbox packs omit the PC script marker. The February pack also has an
 * unlabelled file table between scripts and scene. Validate the entire tail
 * before accepting an MPAK signature found in texture data. */
PackParts parse(const Bytes &data) {
    if (data.compare(0, 4, "PPAK") != 0) throw Error("unknown Xbox level pack");
    size_t pos = 4;
    for (unsigned attempt = 0; attempt < 64; attempt++) {
        pos = data.find("MPAK", pos);
        if (pos == Bytes::npos) break;
        size_t candidate = pos++;
        try {
            Copier r(data);
            r.skip(candidate);
            r.expect("MPAK");
            PackParts out;
            for (uint16_t n = r.one<uint16_t>(); n; n--) {
                Pack::Entry e;
                e.name = r.take(r.one<uint16_t>());
                if (e.name.empty() || e.name.size() > 512 || e.name.back() != '\0') throw Error("unknown model name");
                e.kind = r.one<uint16_t>();
                e.data = r.take(r.u32());
                if (e.data.compare(0, 4, "CYSP") != 0 || e.data.size() < 8) throw Error("unknown model");
                out.models.push_back(std::move(e));
            }
            for (uint16_t n = r.one<uint16_t>(); n; n--) {
                Pack::Entry e;
                e.name = r.take(r.one<uint16_t>());
                if (e.name.empty() || e.name.size() > 512 || e.name.back() != '\0') throw Error("unknown script name");
                e.kind = 0;
                e.data = r.take(r.u32());
                out.scripts.push_back(std::move(e));
            }
            if (data.compare(r.pos, 4, "CYSP") != 0) {
                for (uint16_t n = r.one<uint16_t>(); n; n--) r.skip(r.u32());
            }
            out.scene = r.rest();
            if (out.scene.size() < 16 || out.scene.compare(0, 4, "CYSP") != 0) throw Error("unknown scene");
            out.version = get<uint32_t>(&out.scene[4]);
            if (out.version < 0x130 || out.version > 0x13F) throw Error("unknown scene version");
            return out;
        } catch (const Error &) { /* Try the next signature. */ }
    }
    throw Error("the Xbox level pack has an unknown layout");
}

bool pc_version(uint32_t version) { return version >= 0x13D && version <= 0x13F; }

std::string prefix(uint32_t version) {
    return version <= 0x13C ? "X04_" : "X05_";
}

std::string upper(std::string s) {
    for (char &c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return s;
}

bool valid_alias(const std::string &alias) {
    if (alias == "MUSGALLERY") return true;
    return (alias.find("X04_") == 0 || alias.find("X05_") == 0) && alias.size() > 4 && alias.size() <= 36 &&
           alias.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", 4) == std::string::npos;
}

std::string manifest_name(const std::string &alias) { return "brain-tumbler-" + alias + ".txt"; }

Bytes manifest(const std::string &alias, const Bytes &ppf, const Bytes &apf) {
    return "Brain Tumbler Xbox prototype v1\n" + record(alias + ".ppf", ppf) + "\n" + record(alias + ".apf", apf) + "\n";
}

bool owned(const fs::path &folder, const std::string &alias) {
    if (!valid_alias(alias)) return false;
    fs::path m = folder / manifest_name(alias), p = folder / (alias + ".ppf"), a = folder / (alias + ".apf");
    if (!fs::is_regular_file(fs::symlink_status(m)) || !fs::is_regular_file(fs::symlink_status(p)) ||
        !fs::is_regular_file(fs::symlink_status(a))) return false;
    return read_file(m) == manifest(alias, read_file(p), read_file(a));
}

// A manifest is published first. A crash can leave either pack absent.
// Accept only matching files and keep the manifest when anything was changed.
bool removable(const fs::path &folder, const std::string &alias) {
    if (!valid_alias(alias)) return false;
    fs::path m = folder / manifest_name(alias);
    if (!fs::is_regular_file(fs::symlink_status(m))) return false;
    std::istringstream lines(read_file(m));
    std::string line;
    if (!std::getline(lines, line) || line != "Brain Tumbler Xbox prototype v1") return false;
    for (const char *extension : {".ppf", ".apf"}) {
        const std::string name = alias + extension, start = name + "\t";
        if (!std::getline(lines, line) || line.find(start) != 0) return false;
        const size_t split = line.find('\t', start.size());
        if (split == std::string::npos || split == start.size() || split + 1 == line.size()) return false;
        if (line.compare(split + 1, 2, "0x") != 0 || line.size() <= split + 3 || line.size() > split + 19 ||
            !std::all_of(line.begin() + start.size(), line.begin() + split, [](char c) { return c >= '0' && c <= '9'; }) ||
            !std::all_of(line.begin() + split + 3, line.end(), [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            })) return false;
        fs::path p = folder / name;
        auto status = fs::symlink_status(p);
        if (status.type() != fs::file_type::not_found &&
            (!fs::is_regular_file(status) || record(name, read_file(p)) != line)) return false;
    }
    return !std::getline(lines, line);
}

void scan(const fs::path &image) {
    Disc disc(image);
    if (pc_version(parse(disc.read("cali")).version))
        say({"prototype", "MUSGALLERY", "Museum Gallery", "Requires ActionLand from your PS2 disc"});
    for (const auto &item : disc.levels()) {
        // A disc can contain scenes from different revisions. Classify each
        // level using its own scene, including when generating its alias.
        PackParts parts = parse(disc.read(item.first));
        say({"prototype", prefix(parts.version) + upper(item.first), upper(item.first),
             pc_version(parts.version) ? "Experimental PC conversion" : "Scene conversion required"});
    }
}

std::string texture_key(std::string name) {
    name = after_last(slashes(lower(name)), "workresource/");
    size_t dot = name.rfind('.');
    if (dot != std::string::npos) name.resize(dot);
    return name + ".dds";
}

void require_actionland(const fs::path &folder) {
    const auto installed = added_files(folder);
    if (std::find(installed.begin(), installed.end(), "ACTIONLAND.ppf") == installed.end() ||
        std::find(installed.begin(), installed.end(), "ACTIONLAND.apf") == installed.end())
        throw Error("add ActionLand from your PS2 disc in Cut Content first");
}

/* A separate copy of the converted ActionLand gym serves as the gallery.
 * Only import models whose texture dependencies can be satisfied by the PC game. */
Bytes gallery(Disc &disc, const fs::path &folder) {
    Pack result(read_file(folder / "ACTIONLAND.ppf"));
    fs::path common_path = find_file(folder, "common.ppf");
    if (common_path.empty()) throw Error("the PC common pack is missing");
    Pack common(read_file(common_path));
    std::map<std::string, Bytes> textures;
    for (const auto &t : common.textures) textures.emplace(texture_key(Pack::texture_name(t)), t);
    std::set<std::string> present;
    for (const auto &t : result.textures) present.insert(texture_key(Pack::texture_name(t)));
    for (const auto &t : common.textures) present.insert(texture_key(Pack::texture_name(t)));
    struct Exhibit { const char *level, *model; };
    const Exhibit exhibits[] = {
        {"wwma", "globalmodels/objects/heldobjects/bv_vault_reel.plb"},
        {"mcbb", "levels/mc_meatcircus/props/phase2flaps.plb"},
    };
    for (const auto &exhibit : exhibits) {
        PackParts source = parse(disc.read(exhibit.level));
        auto model = std::find_if(source.models.begin(), source.models.end(), [&](const Pack::Entry &e) {
            return slashes(plain(e.name)) == exhibit.model && e.kind == 3 && pc_version(get<uint32_t>(&e.data[4]));
        });
        if (model == source.models.end()) throw Error(std::string(exhibit.model) + " is missing or needs conversion");
        fs::path pc_path = find_file(folder, std::string(exhibit.level) + ".ppf");
        if (pc_path.empty()) throw Error("the corresponding PC level pack is missing");
        Pack pc(read_file(pc_path));
        for (const auto &t : pc.textures) textures.emplace(texture_key(Pack::texture_name(t)), t);
        Copier reader(model->data);
        reader.expect("CYSP");
        reader.skip(4);
        reader.skip(4);
        for (uint32_t count = reader.u32(); count; count--) {
            std::string key = texture_key(reader.text());
            reader.skip(2);
            if (present.count(key)) continue;
            auto found = textures.find(key);
            if (found == textures.end()) throw Error(key + " needs a texture conversion");
            result.textures.push_back(found->second);
            present.insert(key);
        }
        auto existing = std::find_if(result.models.begin(), result.models.end(), [&](const Pack::Entry &e) {
            return slashes(plain(e.name)) == exhibit.model;
        });
        if (existing == result.models.end()) result.models.push_back(std::move(*model));
        else *existing = std::move(*model);
    }
    std::string script = LEVEL_SCRIPT;
    script.replace(script.find("@LEVEL@"), 7, "MUSGALLERY");
    result.scripts.push_back({"mu.MUSGALLERY" + Bytes(1, '\0'), 0, script});
    return result.write();
}

/* Use the PC pack's texture records and audio. Xbox models and scripts are
 * accepted only where the PC reader supports their versions. This is an
 * experimental scene port. Xbox-only textures and audio are not converted. */
Bytes build(Disc &disc, const std::string &code, const std::string &alias, const fs::path &folder) {
    PackParts xbox = parse(disc.read(code));
    if (!pc_version(xbox.version)) throw Error("This level cannot be prepared from this prototype yet. Try another level or the February 2005 prototype.");
    fs::path base = find_file(folder, code + ".ppf");
    if (base.empty()) throw Error("the corresponding PC level pack is missing");
    Pack pc(read_file(base));
    auto merge = [](std::vector<Pack::Entry> &into, Pack::Entry entry) {
        auto i = std::find_if(into.begin(), into.end(), [&](const Pack::Entry &e) { return plain(e.name) == plain(entry.name); });
        if (i == into.end()) into.push_back(std::move(entry));
        else *i = std::move(entry);
    };
    for (auto &model : xbox.models) {
        if (pc_version(get<uint32_t>(&model.data[4]))) merge(pc.models, std::move(model));
    }
    const Bytes lua_header("\x1bLua\x40\x01\x04\x04\x02\x10\x06\x05\x04", 13);
    for (auto &script : xbox.scripts) {
        if (script.data.compare(0, lua_header.size(), lua_header) == 0) merge(pc.scripts, std::move(script));
    }
    std::string script = LEVEL_SCRIPT;
    script.replace(script.find("@LEVEL@"), 7, alias);
    merge(pc.scripts, {lower(alias.substr(0, 2)) + "." + alias + '\0', 0, script});
    pc.scene = std::move(xbox.scene);
    return pc.write();
}

void add(const fs::path &image, const fs::path &game, const std::string &alias) {
    if (!valid_alias(alias)) throw Error("invalid prototype level name");
    Disc disc(image);
    bool is_gallery = alias == "MUSGALLERY";
    std::string code = is_gallery ? "ACTIONLAND" : lower(alias.substr(4));
    if (prefix(parse(disc.read(is_gallery ? "cali" : code)).version) != (is_gallery ? "X05_" : alias.substr(0, 4)))
        throw Error("the selected level belongs to a different prototype");
    fs::path folder = pack_folder(game);
    Stage stage(folder); /* same lock as PS2 conversion */
    fs::path p = folder / (alias + ".ppf"), a = folder / (alias + ".apf"), m = folder / manifest_name(alias);
    if (!find_file(folder, alias + ".ppf").empty() || !find_file(folder, alias + ".apf").empty() ||
        fs::symlink_status(m).type() != fs::file_type::not_found)
        throw Error("prototype files already exist. Remove the installed level first");
    if (is_gallery) require_actionland(folder);
    fs::path audio = find_file(folder, code + ".apf");
    if (audio.empty()) throw Error("the corresponding PC audio pack is missing");
    Bytes ppf = is_gallery ? gallery(disc, folder) : build(disc, code, alias, folder), apf = read_file(audio);
    write_file(stage / "prototype.ppf", ppf);
    write_file(stage / "prototype.apf", apf);
    write_file(stage / "prototype.txt", manifest(alias, ppf, apf));
    if (!find_file(folder, alias + ".ppf").empty() || !find_file(folder, alias + ".apf").empty() ||
        fs::symlink_status(m).type() != fs::file_type::not_found)
        throw Error("prototype files appeared during conversion");
    /* Hard links publish complete files without replacing existing destinations. */
    bool moved_manifest = false, moved_ppf = false, moved_apf = false;
    try {
        fs::create_hard_link(stage / "prototype.txt", m); moved_manifest = true;
        fs::create_hard_link(stage / "prototype.ppf", p); moved_ppf = true;
        fs::create_hard_link(stage / "prototype.apf", a); moved_apf = true;
    } catch (...) {
        std::error_code ignored;
        if (moved_ppf) fs::remove(p, ignored);
        if (moved_apf) fs::remove(a, ignored);
        if (moved_manifest) fs::remove(m, ignored);
        throw;
    }
    say({"done", alias});
}

void list(const fs::path &game) {
    fs::path folder = pack_folder(game);
    for (const auto &entry : fs::directory_iterator(folder)) {
        std::string name = entry.path().filename().u8string();
        const std::string start = "brain-tumbler-";
        if (name.find(start) != 0 || !ends_with(name, ".txt")) continue;
        std::string alias = name.substr(start.size(), name.size() - start.size() - 4);
        if (owned(folder, alias) && alias != "MUSGALLERY") say({"level", lower(alias),
            std::string(alias[1] == '4' ? "December 2004 - " : "February 2005 - ") + alias.substr(4),
            "Experimental Xbox scene with PC textures and audio."});
    }
}

void remove(const fs::path &game, const std::string &alias) {
    fs::path folder = pack_folder(game);
    Stage stage(folder);
    std::string name = upper(alias);
    if (!removable(folder, name)) throw Error("the prototype files or record changed. They were left alone");
    fs::remove(folder / (name + ".ppf"));
    fs::remove(folder / (name + ".apf"));
    fs::remove(folder / manifest_name(name));
}

/* Caller holds the conversion lock. */
void remove_all(const fs::path &game) {
    fs::path folder = pack_folder(game);
    std::vector<std::string> aliases;
    for (const auto &entry : fs::directory_iterator(folder)) {
        std::string name = entry.path().filename().u8string();
        const std::string start = "brain-tumbler-";
        if (name.find(start) != 0 || !ends_with(name, ".txt")) continue;
        std::string alias = name.substr(start.size(), name.size() - start.size() - 4);
        if (removable(folder, alias)) aliases.push_back(alias);
    }
    for (const std::string &alias : aliases) {
        fs::remove(folder / (alias + ".ppf"));
        fs::remove(folder / (alias + ".apf"));
        fs::remove(folder / manifest_name(alias));
    }
}

} // namespace prototype
