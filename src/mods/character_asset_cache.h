#pragma once

// Clean-room runtime extractor that caches the 10 playable non-Raz character meshes (.plb),
// their textures (.dds), and their locomotion/jump/action animations (.jan) from the user's
// own legitimately installed WorkResource/PCLevelPackFiles/*.ppf, *.apf, and PsychonautsData2.pkg
// into WorkResource/ so every playable character works with full textures and animations in
// ALL 50 levels on Linux, macOS, and Windows.
//
// No copyrighted game assets are bundled with brain-tumbler-multiplayer; everything is read at runtime from
// the local Psychonauts installation when WorkResource is writable.

#include "mods/collision_box.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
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
    static std::atomic<std::uint64_t> s_tmp_seq{1};
    const auto uniq = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto seq = s_tmp_seq.fetch_add(1, std::memory_order_relaxed);
    const auto tmp = std::filesystem::path(path.string() + ".tmp." + std::to_string(uniq) + "." + std::to_string(seq));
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
        // On Windows, rename fails if target already exists; remove then retry
        std::error_code ec2;
        std::filesystem::remove(path, ec2);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

inline void write_le16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}

inline void append_le32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

inline float read_le_f32(const std::uint8_t* p) {
    const std::uint32_t u = read_le32(p);
    float f = 0.0f;
    std::memcpy(&f, &u, sizeof(float));
    return f;
}

inline void append_le_f32(std::vector<std::uint8_t>& out, float f) {
    std::uint32_t u = 0;
    std::memcpy(&u, &f, sizeof(float));
    append_le32(out, u);
}

struct XajpQuat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

struct XajpVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

inline XajpQuat qnorm(XajpQuat q) {
    const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len < 1e-6f || !std::isfinite(len)) return XajpQuat{0.0f, 0.0f, 0.0f, 1.0f};
    const float inv = 1.0f / len;
    return XajpQuat{q.x * inv, q.y * inv, q.z * inv, q.w * inv};
}

inline XajpQuat qconj(XajpQuat q) {
    q = qnorm(q);
    return XajpQuat{-q.x, -q.y, -q.z, q.w};
}

inline XajpQuat qmul(XajpQuat a, XajpQuat b) {
    return qnorm(XajpQuat{
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
    });
}

inline float qdot(XajpQuat a, XajpQuat b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

inline XajpQuat qnlerp(XajpQuat a, XajpQuat b, float t) {
    if (qdot(a, b) < 0.0f) {
        b = XajpQuat{-b.x, -b.y, -b.z, -b.w};
    }
    const float s = 1.0f - t;
    return qnorm(XajpQuat{
        a.x * s + b.x * t,
        a.y * s + b.y * t,
        a.z * s + b.z * t,
        a.w * s + b.w * t,
    });
}

struct XajpPosKey {
    std::uint16_t frame = 0;
    XajpVec3 v{};
};

struct XajpRotKey {
    std::uint16_t frame = 0;
    XajpQuat q{};
};

struct XajpJointNode {
    std::string raw_name;
    std::string norm_name;
    bool has_pos = false;
    bool has_rot = false;
    bool has_scale = false;
    std::vector<XajpPosKey> pos_keys;
    std::vector<XajpRotKey> rot_keys;
    std::vector<XajpPosKey> scale_keys;
    std::vector<XajpJointNode> children;
};

struct XajpAnim {
    std::uint16_t flags1 = 0;
    std::uint16_t num_frames = 0;
    std::uint8_t flags2 = 0;
    std::uint8_t num_joints = 0;
    XajpJointNode root;
};

inline std::string normalize_joint_name(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if (c == '\0') break;
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    if (out.size() > 2 && out[out.size() - 2] == '_' && out[out.size() - 1] == '1') {
        out.resize(out.size() - 2);
    }
    // Dogen's joints are named like the campers', with an underscore at the end
    while (out.size() > 1 && out.back() == '_') out.pop_back();
    return out;
}

inline bool is_locomotion_joint(const std::string& norm) {
    static constexpr const char* kTokens[] = {
        "root", "pelvis", "spine", "leg", "thigh", "shin", "knee",
        "foot", "toe", "clav", "shoulder", "arm", "elbow", "wrist",
        "hand", "neck", "head"
    };
    for (const char* tok : kTokens) {
        if (norm.find(tok) != std::string::npos) return true;
    }
    return false;
}

inline bool parse_xajp_node(const std::vector<std::uint8_t>& data, std::size_t& pos,
                            XajpJointNode& node, int depth) {
    if (depth > 64 || pos + 4 > data.size()) return false;
    const std::uint32_t nlen = read_le32(data.data() + pos);
    pos += 4;
    if (nlen == 0 || nlen > 128 || pos + nlen + 2 > data.size()) return false;
    node.raw_name.assign(reinterpret_cast<const char*>(data.data() + pos), nlen);
    while (!node.raw_name.empty() && node.raw_name.back() == '\0') node.raw_name.pop_back();
    node.norm_name = normalize_joint_name(node.raw_name);
    pos += nlen;

    const std::uint16_t nch = read_le16(data.data() + pos);
    pos += 2;
    if (nch > 8) return false;
    for (std::uint16_t c = 0; c < nch; ++c) {
        if (pos + 4 > data.size()) return false;
        const std::uint16_t ctype = read_le16(data.data() + pos);
        const std::uint16_t nkeys = read_le16(data.data() + pos + 2);
        pos += 4;
        const std::size_t stride = (ctype == 0 || ctype == 2) ? 14u : (ctype == 1 ? 18u : (ctype == 3 ? 8u : 0u));
        if (stride == 0 || nkeys == 0 || pos + static_cast<std::size_t>(nkeys) * stride > data.size()) {
            return false;
        }
        if (ctype == 0) {
            node.has_pos = true;
            node.pos_keys.reserve(nkeys);
            for (std::uint16_t k = 0; k < nkeys; ++k) {
                const std::uint8_t* kp = data.data() + pos + static_cast<std::size_t>(k) * 14u;
                node.pos_keys.push_back(XajpPosKey{
                    read_le16(kp),
                    XajpVec3{read_le_f32(kp + 2), read_le_f32(kp + 6), read_le_f32(kp + 10)}
                });
            }
        } else if (ctype == 1) {
            node.has_rot = true;
            node.rot_keys.reserve(nkeys);
            for (std::uint16_t k = 0; k < nkeys; ++k) {
                const std::uint8_t* kp = data.data() + pos + static_cast<std::size_t>(k) * 18u;
                node.rot_keys.push_back(XajpRotKey{
                    read_le16(kp),
                    qnorm(XajpQuat{read_le_f32(kp + 2), read_le_f32(kp + 6), read_le_f32(kp + 10), read_le_f32(kp + 14)})
                });
            }
        } else if (ctype == 2) {
            node.has_scale = true;
            node.scale_keys.reserve(nkeys);
            for (std::uint16_t k = 0; k < nkeys; ++k) {
                const std::uint8_t* kp = data.data() + pos + static_cast<std::size_t>(k) * 14u;
                node.scale_keys.push_back(XajpPosKey{
                    read_le16(kp),
                    XajpVec3{read_le_f32(kp + 2), read_le_f32(kp + 6), read_le_f32(kp + 10)}
                });
            }
        }
        pos += static_cast<std::size_t>(nkeys) * stride;
    }

    if (pos + 2 > data.size()) return false;
    const std::uint16_t nchild = read_le16(data.data() + pos);
    pos += 2;
    if (nchild > 64) return false;
    node.children.resize(nchild);
    for (std::uint16_t i = 0; i < nchild; ++i) {
        if (!parse_xajp_node(data, pos, node.children[i], depth + 1)) return false;
    }
    return true;
}

// Joints of the older version 200: 32-bit frame numbers, and a track without keys holds one fixed value.
inline bool parse_xajp_node_v200(const std::vector<std::uint8_t>& data, std::size_t& pos,
                                 XajpJointNode& node, int depth, std::uint16_t& last_frame) {
    if (depth > 64 || pos + 4 > data.size()) return false;
    const std::uint32_t nlen = read_le32(data.data() + pos);
    pos += 4;
    if (nlen == 0 || nlen > 128 || pos + nlen + 2 > data.size()) return false;
    node.raw_name.assign(reinterpret_cast<const char*>(data.data() + pos), nlen);
    while (!node.raw_name.empty() && node.raw_name.back() == '\0') node.raw_name.pop_back();
    node.norm_name = normalize_joint_name(node.raw_name);
    pos += nlen;

    const std::uint16_t ntracks = read_le16(data.data() + pos);
    pos += 2;
    if (ntracks > 8) return false;
    for (std::uint16_t t = 0; t < ntracks; ++t) {
        if (pos + 4 > data.size()) return false;
        const std::uint16_t type = read_le16(data.data() + pos);
        const std::uint16_t stored = read_le16(data.data() + pos + 2);
        pos += 4;
        if (type > 3) return false;
        const std::size_t frame_size = stored == 0 ? 0u : 4u;
        const std::size_t stride = frame_size + (type == 1 ? 16u : (type == 3 ? 8u : 12u));
        const std::size_t nkeys = stored == 0 ? 1u : stored;
        if (nkeys * stride > data.size() - pos) return false;
        // What type 3 does isn't known, so it's skipped, as in version 201
        for (std::size_t k = 0; type != 3 && k < nkeys; ++k) {
            const std::uint8_t* kp = data.data() + pos + k * stride;
            const std::uint32_t frame = frame_size == 0 ? 0u : read_le32(kp);
            if (frame > 4096) return false;
            kp += frame_size;
            const auto f = static_cast<std::uint16_t>(frame);
            last_frame = std::max(last_frame, f);
            const XajpVec3 v{read_le_f32(kp), read_le_f32(kp + 4), read_le_f32(kp + 8)};
            if (type == 0) {
                node.has_pos = true;
                node.pos_keys.push_back(XajpPosKey{f, v});
            } else if (type == 1) {
                node.has_rot = true;
                node.rot_keys.push_back(XajpRotKey{f, qnorm(XajpQuat{v.x, v.y, v.z, read_le_f32(kp + 12)})});
            } else {
                node.has_scale = true;
                node.scale_keys.push_back(XajpPosKey{f, v});
            }
        }
        pos += nkeys * stride;
    }

    if (pos + 2 > data.size()) return false;
    const std::uint16_t nchild = read_le16(data.data() + pos);
    pos += 2;
    if (nchild > 64) return false;
    node.children.resize(nchild);
    for (auto& child : node.children) {
        if (!parse_xajp_node_v200(data, pos, child, depth + 1, last_frame)) return false;
    }
    return true;
}

inline bool parse_xajp_anim(const std::vector<std::uint8_t>& data, XajpAnim& out) {
    if (data.size() < 26 || std::memcmp(data.data(), "XAJP", 4) != 0) return false;
    if (read_le32(data.data() + 4) == 200u) {
        if (data.size() < 0x50 || read_le32(data.data() + 0x24) > 255u) return false;
        out.num_joints = static_cast<std::uint8_t>(read_le32(data.data() + 0x24));
        std::size_t pos = 0x50;
        return parse_xajp_node_v200(data, pos, out.root, 0, out.num_frames) && pos == data.size();
    }
    if (read_le32(data.data() + 4) != 201u) return false;
    out.flags1 = read_le16(data.data() + 8);
    out.num_frames = read_le16(data.data() + 10);
    out.flags2 = data[12];
    out.num_joints = data[13];
    std::size_t pos = 18;
    return parse_xajp_node(data, pos, out.root, 0) && pos == data.size();
}

inline XajpQuat sample_rot(const std::vector<XajpRotKey>& keys, std::uint16_t frame) {
    if (keys.empty()) return XajpQuat{0.0f, 0.0f, 0.0f, 1.0f};
    if (keys.size() == 1 || frame <= keys.front().frame) return keys.front().q;
    if (frame >= keys.back().frame) return keys.back().q;
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        if (frame >= keys[i].frame && frame <= keys[i + 1].frame) {
            const float span = static_cast<float>(keys[i + 1].frame - keys[i].frame);
            const float t = (span > 0.0f) ? (static_cast<float>(frame - keys[i].frame) / span) : 0.0f;
            return qnlerp(keys[i].q, keys[i + 1].q, t);
        }
    }
    return keys.back().q;
}

inline XajpVec3 sample_pos(const std::vector<XajpPosKey>& keys, std::uint16_t frame) {
    if (keys.empty()) return XajpVec3{};
    if (keys.size() == 1 || frame <= keys.front().frame) return keys.front().v;
    if (frame >= keys.back().frame) return keys.back().v;
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        if (frame >= keys[i].frame && frame <= keys[i + 1].frame) {
            const float span = static_cast<float>(keys[i + 1].frame - keys[i].frame);
            const float t = (span > 0.0f) ? (static_cast<float>(frame - keys[i].frame) / span) : 0.0f;
            const float s = 1.0f - t;
            return XajpVec3{
                keys[i].v.x * s + keys[i + 1].v.x * t,
                keys[i].v.y * s + keys[i + 1].v.y * t,
                keys[i].v.z * s + keys[i + 1].v.z * t,
            };
        }
    }
    return keys.back().v;
}

inline void collect_world_rots(const XajpJointNode& node, XajpQuat parent_w, std::uint16_t frame,
                               std::unordered_map<std::string, XajpQuat>& out_w) {
    const XajpQuat local_q = node.has_rot ? sample_rot(node.rot_keys, frame) : XajpQuat{0.0f, 0.0f, 0.0f, 1.0f};
    const XajpQuat cur_w = qmul(parent_w, local_q);
    out_w[node.norm_name] = cur_w;
    for (const auto& ch : node.children) {
        collect_world_rots(ch, cur_w, frame, out_w);
    }
}

inline void collect_pos_nodes(const XajpJointNode& node,
                              std::unordered_map<std::string, const XajpJointNode*>& out_map) {
    if (node.has_pos && !node.pos_keys.empty()) {
        out_map[node.norm_name] = &node;
    }
    for (const auto& ch : node.children) {
        collect_pos_nodes(ch, out_map);
    }
}

inline void build_retargeted_node(const XajpJointNode& tgt_node,
                                  XajpQuat tgt_parent_w0,
                                  const std::vector<XajpQuat>& tgt_parent_wf,
                                  const std::unordered_map<std::string, XajpQuat>& src_w0,
                                  const std::vector<std::unordered_map<std::string, XajpQuat>>& src_wf,
                                  const std::unordered_map<std::string, const XajpJointNode*>& src_idle_pos,
                                  const std::unordered_map<std::string, const XajpJointNode*>& src_mot_pos,
                                  std::uint16_t num_frames,
                                  int depth,
                                  XajpJointNode& out_node) {
    out_node.raw_name = tgt_node.raw_name;
    out_node.norm_name = tgt_node.norm_name;

    const XajpQuat tgt_local0 = tgt_node.has_rot ? sample_rot(tgt_node.rot_keys, 0) : XajpQuat{0.0f, 0.0f, 0.0f, 1.0f};
    const XajpQuat tgt_w0 = qmul(tgt_parent_w0, tgt_local0);
    const std::size_t nframes_total = static_cast<std::size_t>(num_frames) + 1u;

    std::vector<XajpQuat> cur_wf(nframes_total);
    auto it_s0 = src_w0.find(tgt_node.norm_name);
    const bool apply_motion = tgt_node.has_rot && is_locomotion_joint(tgt_node.norm_name) &&
                              it_s0 != src_w0.end() &&
                              !src_wf.empty() && src_wf[0].find(tgt_node.norm_name) != src_wf[0].end();

    if (tgt_node.has_rot) {
        out_node.has_rot = true;
        if (apply_motion) {
            out_node.rot_keys.reserve(nframes_total);
            const XajpQuat inv_s0 = qconj(it_s0->second);
            XajpQuat prev_local{};
            bool has_prev = false;
            for (std::size_t f = 0; f < nframes_total; ++f) {
                const auto it_sf = src_wf[f].find(tgt_node.norm_name);
                const XajpQuat sf = (it_sf != src_wf[f].end()) ? it_sf->second : it_s0->second;
                const XajpQuat delta_w = qmul(sf, inv_s0);
                const XajpQuat desired_w = qmul(delta_w, tgt_w0);
                cur_wf[f] = desired_w;
                XajpQuat local_q = qmul(qconj(tgt_parent_wf[f]), desired_w);
                if (has_prev && qdot(local_q, prev_local) < 0.0f) {
                    local_q = XajpQuat{-local_q.x, -local_q.y, -local_q.z, -local_q.w};
                }
                prev_local = local_q;
                has_prev = true;
                out_node.rot_keys.push_back(XajpRotKey{static_cast<std::uint16_t>(f), local_q});
            }
        } else {
            out_node.rot_keys.push_back(XajpRotKey{0, tgt_local0});
            for (std::size_t f = 0; f < nframes_total; ++f) {
                cur_wf[f] = qmul(tgt_parent_wf[f], tgt_local0);
            }
        }
    } else {
        for (std::size_t f = 0; f < nframes_total; ++f) {
            cur_wf[f] = tgt_parent_wf[f];
        }
    }

    if (tgt_node.has_pos && !tgt_node.pos_keys.empty()) {
        out_node.has_pos = true;
        const XajpVec3 base_p = tgt_node.pos_keys.front().v;
        const bool is_root_or_pelvis = (depth <= 1) ||
                                       (tgt_node.norm_name.find("root") != std::string::npos) ||
                                       (tgt_node.norm_name.find("pelvis") != std::string::npos);
        auto it_ip = src_idle_pos.find(tgt_node.norm_name);
        auto it_mp = src_mot_pos.find(tgt_node.norm_name);
        if (is_root_or_pelvis && it_ip != src_idle_pos.end() && it_mp != src_mot_pos.end()) {
            const float y0 = it_ip->second->pos_keys.front().v.y;
            out_node.pos_keys.reserve(nframes_total);
            for (std::size_t f = 0; f < nframes_total; ++f) {
                const float dy = std::clamp(sample_pos(it_mp->second->pos_keys, static_cast<std::uint16_t>(f)).y - y0,
                                            -10.0f, 14.0f);
                out_node.pos_keys.push_back(XajpPosKey{
                    static_cast<std::uint16_t>(f),
                    XajpVec3{base_p.x, base_p.y + dy, base_p.z}
                });
            }
        } else {
            out_node.pos_keys.push_back(XajpPosKey{0, base_p});
        }
    }

    if (tgt_node.has_scale && !tgt_node.scale_keys.empty()) {
        out_node.has_scale = true;
        out_node.scale_keys.push_back(XajpPosKey{0, tgt_node.scale_keys.front().v});
    }

    out_node.children.resize(tgt_node.children.size());
    for (std::size_t i = 0; i < tgt_node.children.size(); ++i) {
        build_retargeted_node(tgt_node.children[i], tgt_w0, cur_wf, src_w0, src_wf,
                              src_idle_pos, src_mot_pos, num_frames, depth + 1, out_node.children[i]);
    }
}

inline void count_xajp_channels(const XajpJointNode& node, int& nj, int& c0, int& c1, int& c2) {
    ++nj;
    if (node.has_pos && !node.pos_keys.empty()) ++c0;
    if (node.has_rot && !node.rot_keys.empty()) ++c1;
    if (node.has_scale && !node.scale_keys.empty()) ++c2;
    for (const auto& ch : node.children) {
        count_xajp_channels(ch, nj, c0, c1, c2);
    }
}

inline void serialize_xajp_node(const XajpJointNode& node, std::vector<std::uint8_t>& out) {
    const std::uint32_t nlen = static_cast<std::uint32_t>(node.raw_name.size() + 1u);
    append_le32(out, nlen);
    out.insert(out.end(), node.raw_name.begin(), node.raw_name.end());
    out.push_back(0);

    std::uint16_t nch = 0;
    if (node.has_pos && !node.pos_keys.empty()) ++nch;
    if (node.has_rot && !node.rot_keys.empty()) ++nch;
    if (node.has_scale && !node.scale_keys.empty()) ++nch;
    write_le16(out, nch);

    if (node.has_pos && !node.pos_keys.empty()) {
        write_le16(out, 0);
        write_le16(out, static_cast<std::uint16_t>(node.pos_keys.size()));
        for (const auto& k : node.pos_keys) {
            write_le16(out, k.frame);
            append_le_f32(out, k.v.x);
            append_le_f32(out, k.v.y);
            append_le_f32(out, k.v.z);
        }
    }
    if (node.has_rot && !node.rot_keys.empty()) {
        write_le16(out, 1);
        write_le16(out, static_cast<std::uint16_t>(node.rot_keys.size()));
        for (const auto& k : node.rot_keys) {
            write_le16(out, k.frame);
            append_le_f32(out, k.q.x);
            append_le_f32(out, k.q.y);
            append_le_f32(out, k.q.z);
            append_le_f32(out, k.q.w);
        }
    }
    if (node.has_scale && !node.scale_keys.empty()) {
        write_le16(out, 2);
        write_le16(out, static_cast<std::uint16_t>(node.scale_keys.size()));
        for (const auto& k : node.scale_keys) {
            write_le16(out, k.frame);
            append_le_f32(out, k.v.x);
            append_le_f32(out, k.v.y);
            append_le_f32(out, k.v.z);
        }
    }

    write_le16(out, static_cast<std::uint16_t>(node.children.size()));
    for (const auto& ch : node.children) {
        serialize_xajp_node(ch, out);
    }
}

inline bool write_xajp_anim(const XajpJointNode& root, std::uint16_t flags1, std::uint16_t num_frames,
                            std::vector<std::uint8_t>& out_bytes) {
    int nj = 0, c0 = 0, c1 = 0, c2 = 0;
    count_xajp_channels(root, nj, c0, c1, c2);
    if (nj <= 0 || nj > 255 || c0 > 255 || c1 > 255 || c2 > 255) return false;

    out_bytes.clear();
    out_bytes.insert(out_bytes.end(), {'X', 'A', 'J', 'P'});
    append_le32(out_bytes, 201u);
    write_le16(out_bytes, flags1);
    write_le16(out_bytes, num_frames);
    out_bytes.push_back(0); // In-place locomotion (no DeltaTrans root-motion extraction drift)
    out_bytes.push_back(static_cast<std::uint8_t>(nj));
    out_bytes.push_back(static_cast<std::uint8_t>(c0));
    out_bytes.push_back(static_cast<std::uint8_t>(c1));
    out_bytes.push_back(static_cast<std::uint8_t>(c2));
    out_bytes.push_back(0);
    serialize_xajp_node(root, out_bytes);
    return out_bytes.size() >= 26;
}

// Character-space skeletal animation retargeting for XAJP v201 (.jan) files:
// Transfers real locomotion/jump motion from a source rig (e.g. CampKids / Janitor / KidCoach)
// onto a target character's exact skeleton hierarchy and joint count (e.g. Lili 129 joints,
// Sasha 107 joints, Milla 136 joints, Coach 89 joints) without local-axis distortion or stretching.
inline bool retarget_xajp_anim(const std::vector<std::uint8_t>& target_idle_bytes,
                               const std::vector<std::uint8_t>& src_idle_bytes,
                               const std::vector<std::uint8_t>& src_motion_bytes,
                               std::vector<std::uint8_t>& out_bytes) {
    XajpAnim tgt_idle{}, src_idle{}, src_motion{};
    if (!parse_xajp_anim(target_idle_bytes, tgt_idle) ||
        !parse_xajp_anim(src_idle_bytes, src_idle) ||
        !parse_xajp_anim(src_motion_bytes, src_motion)) {
        return false;
    }
    if (src_motion.num_frames == 0) return false;
    src_motion.num_frames = std::min<std::uint16_t>(src_motion.num_frames, 300);

    const XajpQuat ident{0.0f, 0.0f, 0.0f, 1.0f};
    std::unordered_map<std::string, XajpQuat> src_w0;
    collect_world_rots(src_idle.root, ident, 0, src_w0);

    const std::size_t nframes_total = static_cast<std::size_t>(src_motion.num_frames) + 1u;
    std::vector<std::unordered_map<std::string, XajpQuat>> src_wf(nframes_total);
    for (std::size_t f = 0; f < nframes_total; ++f) {
        collect_world_rots(src_motion.root, ident, static_cast<std::uint16_t>(f), src_wf[f]);
    }

    std::unordered_map<std::string, const XajpJointNode*> src_idle_pos;
    std::unordered_map<std::string, const XajpJointNode*> src_mot_pos;
    collect_pos_nodes(src_idle.root, src_idle_pos);
    collect_pos_nodes(src_motion.root, src_mot_pos);

    std::vector<XajpQuat> root_parent_wf(nframes_total, ident);
    XajpJointNode out_root{};
    build_retargeted_node(tgt_idle.root, ident, root_parent_wf, src_w0, src_wf,
                          src_idle_pos, src_mot_pos, src_motion.num_frames, 0, out_root);

    return write_xajp_anim(out_root, tgt_idle.flags1, src_motion.num_frames, out_bytes);
}

inline XajpJointNode* find_xajp_joint(XajpJointNode& node, const std::string& norm_name) {
    if (node.norm_name == norm_name) return &node;
    for (auto& ch : node.children) {
        if (auto* found = find_xajp_joint(ch, norm_name)) return found;
    }
    return nullptr;
}

inline bool same_xajp_shape(const XajpJointNode& a, const XajpJointNode& b) {
    if (a.norm_name != b.norm_name || a.children.size() != b.children.size()) return false;
    for (std::size_t i = 0; i < a.children.size(); ++i) {
        if (!same_xajp_shape(a.children[i], b.children[i])) return false;
    }
    return true;
}

// Drops keys after the last frame, and holds the pose the joint had there.
inline void trim_xajp_node(XajpJointNode& node, std::uint16_t last_frame) {
    const auto trim = [last_frame](auto& keys, const auto& sample) {
        if (keys.empty() || keys.back().frame <= last_frame) return;
        const auto end_value = sample(keys, last_frame);
        while (!keys.empty() && keys.back().frame >= last_frame) keys.pop_back();
        keys.push_back({last_frame, end_value});
    };
    trim(node.pos_keys, sample_pos);
    trim(node.rot_keys, sample_rot);
    trim(node.scale_keys, sample_pos);
    for (auto& ch : node.children) trim_xajp_node(ch, last_frame);
}

// Some animations cover only part of a body, such as a nod that starts at the neck. The game plays an
// animation only on a skeleton with the same joints, so put the part onto a full idle animation.
inline bool merge_partial_xajp_anim(const std::vector<std::uint8_t>& full_bytes,
                                    const std::vector<std::uint8_t>& partial_bytes,
                                    std::vector<std::uint8_t>& out_bytes) {
    XajpAnim full{}, partial{};
    if (!parse_xajp_anim(full_bytes, full) || !parse_xajp_anim(partial_bytes, partial)) return false;
    XajpJointNode* part = find_xajp_joint(full.root, partial.root.norm_name);
    if (!part || !same_xajp_shape(*part, partial.root)) return false;
    trim_xajp_node(full.root, partial.num_frames);
    *part = std::move(partial.root);
    return write_xajp_anim(full.root, full.flags1, partial.num_frames, out_bytes);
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

// Finds files by path in the game's .pkg, for animations that no .apf lists. The folder names are a
// search tree of letters; docs/game-files.md describes the layout.
inline std::unordered_map<std::string, ApfAnimEntry> find_pkg_files(std::istream& pkg,
                                                                    const std::unordered_set<std::string>& wanted) {
    std::unordered_map<std::string, ApfAnimEntry> out;
    std::vector<std::uint8_t> head(512);
    pkg.clear();
    pkg.seekg(0, std::ios::beg);
    if (!pkg.read(reinterpret_cast<char*>(head.data()), 512) || std::memcmp(head.data(), "ZPKG", 4) != 0) return out;
    const std::size_t end = read_le32(head.data() + 8);
    const std::size_t count = read_le32(head.data() + 12);
    const std::size_t folders = read_le32(head.data() + 20);
    const std::size_t names_at = read_le32(head.data() + 24);
    const std::size_t ext_at = read_le32(head.data() + 28);
    const std::size_t nodes_at = 512u + count * 16u;
    if (end > 16u * 1024u * 1024u || count > 200000u || folders > 65535u ||
        names_at > ext_at || ext_at > end || nodes_at + folders * 12u > end) return out;
    std::vector<std::uint8_t> dir(end);
    pkg.seekg(0, std::ios::beg);
    if (!pkg.read(reinterpret_cast<char*>(dir.data()), static_cast<std::streamsize>(end))) return out;

    const auto text = [&dir](std::size_t at, std::size_t stop) {
        std::string t;
        while (at < stop && dir[at] != 0) t.push_back(static_cast<char>(dir[at++]));
        return t;
    };
    struct Folder {
        char letter;
        std::uint16_t less, greater, next, first, stop;
    };
    std::vector<Folder> tree(folders);
    std::vector<bool> linked(folders, false), seen(folders, false);
    for (std::size_t i = 0; i < folders; ++i) {
        const std::uint8_t* n = dir.data() + nodes_at + i * 12u;
        tree[i] = Folder{static_cast<char>(n[0]), read_le16(n + 2), read_le16(n + 4), read_le16(n + 6),
                         read_le16(n + 8), read_le16(n + 10)};
    }
    const auto link = [&linked](std::uint16_t i) { if (i < linked.size()) linked[i] = true; };
    for (const auto& n : tree) {
        link(n.less);
        link(n.greater);
        if (n.first == n.stop) link(n.next);
    }
    std::vector<std::pair<std::uint16_t, std::string>> todo;
    if (folders > 0) todo.emplace_back(std::uint16_t{0}, std::string{});
    while (!todo.empty()) {
        const auto [i, prefix] = todo.back();
        todo.pop_back();
        if (i >= folders || seen[i]) continue;
        seen[i] = true;
        const Folder& n = tree[i];
        if (n.less) todo.emplace_back(n.less, prefix);
        if (n.greater) todo.emplace_back(n.greater, prefix);
        const std::string folder = prefix + n.letter;
        if (n.next && (n.first == n.stop || (n.next < folders && !linked[n.next]))) todo.emplace_back(n.next, folder);
        std::string base = to_lower_slash(folder);
        if (!base.empty() && base.back() != '/') base += '/';
        for (std::size_t f = n.first; f < n.stop && f < count; ++f) {
            const std::uint8_t* r = dir.data() + 512u + f * 16u;
            const std::string path = to_lower_slash(base + text(names_at + read_le32(r + 4), ext_at) + "." +
                                                    text(ext_at + read_le16(r + 1), end));
            const std::uint32_t size = read_le32(r + 12);
            if (size > 0 && size < 8u * 1024u * 1024u && wanted.count(path) != 0) {
                out[path] = ApfAnimEntry{read_le32(r + 8), size};
            }
        }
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

// The step under the shared brain's Join door (collision_box.h). Written again only when it has changed.
inline void write_door_box(const std::filesystem::path& work_resource_dir) {
    const auto model = collision_box::box_model();
    const auto path = work_resource_dir / collision_box::kDoorBoxFile;
    std::vector<std::uint8_t> there;
    if (!detail::read_file_bytes(path, there) || there != model) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec || !detail::write_file_bytes(path, model.data(), model.size())) return;
    }
    collision_box::door_box_ready = true;
}

// Copy the real cobweb from the player's own level pack. The Web Busters script can
// then load it in levels that do not contain cobwebs. Never replace an existing asset.
inline bool cache_cobweb_assets_from_pack(const std::filesystem::path& destination,
                                         const std::vector<std::uint8_t>& pack) {
    if (destination.empty()) return false;
    constexpr const char* mesh_key = "globalmodels/co_collectibles/co_cobweb.plb";
    constexpr const char* texture_key = "textures/collectibles/cobwebs/cobweb.dds";
    const auto mesh_path = destination / "GlobalModels/CO_Collectibles/Co_Cobweb.plb";
    const auto texture_path = destination / "Textures/Collectibles/Cobwebs/cobweb.dds";
    const auto marker = destination / ".brain_tumbler_cobweb_cache_v1";
    std::error_code ec;
    const auto exists = [&](const std::filesystem::path& p) {
        return std::filesystem::is_regular_file(p, ec);
    };
    if (!exists(mesh_path) || !exists(texture_path)) {
        const auto models = detail::index_ppf_mpak(pack);
        const auto textures = detail::index_ppf_tpak(pack);
        const auto mesh = models.find(mesh_key);
        const auto tex = textures.find(texture_key);
        if (mesh == models.end() || tex == textures.end() || !mesh->second.size) return false;
        const auto& m = mesh->second;
        const auto& t = tex->second;
        const auto refs = detail::scan_plb_texture_refs(pack.data() + m.offset, m.size);
        if (std::find(refs.begin(), refs.end(), texture_key) == refs.end()) return false;
        std::uint8_t header[128];
        if (!detail::build_dds_header(header, t.fmt, t.w, t.h, t.mips, t.is_cubemap)) return false;
        if (!exists(texture_path)) {
            std::vector<std::uint8_t> dds(header, header + sizeof(header));
            dds.insert(dds.end(), pack.begin() + t.data_offset, pack.begin() + t.data_offset + t.data_size);
            if (!detail::write_file_bytes(texture_path, dds.data(), dds.size())) return false;
        }
        if (!exists(mesh_path) && !detail::write_file_bytes(mesh_path, pack.data() + m.offset, m.size)) return false;
    }
    if (!exists(marker)) {
        const std::string tag = "brain-tumbler-cobweb-cache-v1\n";
        return detail::write_file_bytes(marker, reinterpret_cast<const std::uint8_t*>(tag.data()), tag.size());
    }
    return true;
}

inline bool ensure_cobweb_assets_cached(const std::filesystem::path& destination,
                                        const std::filesystem::path& pack_dir) {
    if (destination.empty()) return false;
    std::error_code ec;
    if (std::filesystem::is_regular_file(destination / ".brain_tumbler_cobweb_cache_v1", ec) &&
        std::filesystem::is_regular_file(destination / "GlobalModels/CO_Collectibles/Co_Cobweb.plb", ec) &&
        std::filesystem::is_regular_file(destination / "Textures/Collectibles/Cobwebs/cobweb.dds", ec)) return true;
    std::vector<std::uint8_t> pack;
    return detail::read_file_bytes(pack_dir / "BBLT.ppf", pack) && cache_cobweb_assets_from_pack(destination, pack);
}

// Extracts playable character meshes, textures, and native animations into WorkResource. `from` is the game's
// own WorkResource when that's another folder, as in Recomp, which never writes to the game's folder.
inline CharacterAssetCacheStats ensure_character_assets_cached(const std::filesystem::path& work_resource_dir,
                                                               const std::filesystem::path& from = {}) {
    CharacterAssetCacheStats stats{};
    if (work_resource_dir.empty()) return stats;

    std::error_code ec;
    const auto& game_files = from.empty() ? work_resource_dir : from;
    const auto pack_dir = game_files / "PCLevelPackFiles";
    if (!std::filesystem::is_directory(pack_dir, ec)) {
        return stats;
    }

    write_door_box(work_resource_dir);

    (void)ensure_cobweb_assets_cached(work_resource_dir, pack_dir);

    const auto marker = work_resource_dir / "characters" / ".brain_tumbler_cache_v38";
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
        {"ASLB.ppf", "characters/sheegor.plb"},
        {"ASLB.ppf", "characters/drloboto.plb"},
        {"MMI1.ppf", "characters/gman.plb"},
        {"ASGR.ppf", "characters/gloria.plb"},
        {"WWMA.ppf", "characters/fredbonaparte.plb"},
        {"CAGP.ppf", "characters/chloe.plb"},
        {"CABH.ppf", "characters/benny.plb"},
        {"CABU.ppf", "characters/maloof.plb"},
        {"CAGP.ppf", "characters/mikhail.plb"},
        {"CABH.ppf", "characters/phoebe.plb"},
        {"CABH.ppf", "characters/quentin.plb"},
        {"BBA1.ppf", "characters/vernon.plb"},
        {"BVMA.ppf", "characters/matador.plb"},
        {"WWMA.ppf", "characters/napoleon.plb"},
        {"BVES.ppf", "characters/bv_raz.plb"},
        {"CAJA.ppf", "characters/janitorninja.plb"},
        {"CALI.ppf", "characters/janitorcook.plb"},
        {"MCTC.ppf", "characters/kidcoach.plb"},
        {"BVRB.ppf", "characters/luchalibre_cobra.plb"},
        {"MCBB.ppf", "characters/butcher.plb"},
        {"ASCO.ppf", "characters/fredbonaparte_tshirt.plb"},
        {"CABH.ppf", "characters/crystal.plb"},
        {"CABH.ppf", "characters/elton.plb"},
        {"CAGP.ppf", "characters/nils.plb"},
        {"CAGP.ppf", "characters/jt.plb"},
        {"CAKC.ppf", "characters/kitty.plb"},
        {"CAKC.ppf", "characters/franke.plb"},
        {"CABH.ppf", "characters/clem.plb"},
        {"CAMA.ppf", "characters/janitorscoutmaster.plb"},
        {"CABH.ppf", "characters/janitorskipper.plb"},
        {"BVRB.ppf", "characters/luchalibre_tiger.plb"},
        {"BVRB.ppf", "characters/luchalibre_dragon.plb"},
        {"BVRB.ppf", "characters/luchalibre_eagle.plb"},
        {"ASCO.ppf", "characters/edgarteglee.plb"},
        {"ASCO.ppf", "characters/crispenwhitehead.plb"},
        {"THMS.ppf", "characters/becky.plb"},
        {"THFB.ppf", "characters/jasper.plb"},
        {"THCW.ppf", "characters/phantom.plb"},
        {"MMDM.ppf", "characters/denmother.plb"},
        {"MMI1.ppf", "characters/rainbowsquirt.plb"},
        {"LOCB.ppf", "characters/ultracoach.plb"},
        {"MCTC.ppf", "characters/knifethrower.plb"},
        {"MCBB.ppf", "characters/razdad_evil.plb"},
        {"MCTC.ppf", "characters/bunnydemon.plb"},
        {"BVRB.ppf", "characters/burlycensor.plb"},
        {"BVRB.ppf", "characters/bvpainterbulldog.plb"},
        {"WWMA.ppf", "characters/ww_heartyknight.plb"},
        {"CAKC.ppf", "characters/milka.plb"},
        {"CAGP.ppf", "characters/chops.plb"},
        {"CAGP.ppf", "characters/elka.plb"},
        {"CAGP.ppf", "characters/bear.plb"},
        {"CAGP.ppf", "characters/cougar.plb"},
        {"BVRB.ppf", "characters/bull.plb"},
        {"LLLL.ppf", "characters/lungfish.plb"},
        {"SACU.ppf", "characters/megacensor.plb"},
        {"CAGP.ppf", "characters/squirrel.plb"},
        {"CAGP.ppf", "characters/salamander.plb"},
        {"BVRB.ppf", "characters/bvpaintercollie.plb"},
        {"BVRB.ppf", "characters/bvpainterdalmation.plb"},
        {"BVRB.ppf", "characters/bvpainterstbernard.plb"},
        {"BVMA.ppf", "characters/flamencodancer.plb"},
        {"SACU.ppf", "characters/censorlevel2.plb"},
        {"SACU.ppf", "characters/censorsuicide.plb"},
        {"ASLB.ppf", "characters/pokeylope.plb"},
        {"MMI2.ppf", "characters/milkman_andmilkcrate.plb"},
        {"MIFL.ppf", "characters/dancera.plb"},
        {"MIFL.ppf", "characters/dancerb.plb"},
        {"MIMM.ppf", "characters/dancerd.plb"},
        {"MIFL.ppf", "characters/dancere.plb"},
        {"LOMA.ppf", "characters/lfcminizealot.plb"},
        {"LOMA.ppf", "characters/lowrezlfcpoliceman.plb"},
        {"LOMA.ppf", "characters/lowrezlfcwoman.plb"},
        {"LOMA.ppf", "characters/lowrezlfctophat.plb"},
        {"THMS.ppf", "characters/hound.plb"},
        {"THMS.ppf", "characters/thistle.plb"},
        {"THMS.ppf", "characters/flower.plb"},
        {"THMS.ppf", "characters/puppies.plb"},
        {"THMS.ppf", "characters/harpie.plb"},
        {"THMS.ppf", "characters/birdie.plb"},
        {"WWMA.ppf", "characters/ww_bucketofsnails.plb"},
        {"WWMA.ppf", "characters/ww_carpenter.plb"},
        {"WWMA.ppf", "characters/ww_militia.plb"},
        {"WWMA.ppf", "characters/ww_soldier.plb"},
        {"WWMA.ppf", "characters/walkingcannon.plb"},
        {"MIFL.ppf", "characters/demon.plb"},
        {"ASUP.ppf", "characters/as_rat.plb"},
        {"MCTC.ppf", "characters/meatcircus_bunny.plb"},
        {"CABH.ppf", "characters/seagull.plb"},
        {"ASLB.ppf", "characters/crow.plb"},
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
    std::filesystem::path pkg_path = game_files.parent_path() / "PsychonautsData2.pkg";
    if (!std::filesystem::is_regular_file(pkg_path, ec)) {
        pkg_path = game_files.parent_path() / "Psychonautsdata2.pkg";
    }
    std::ifstream pkg_in(pkg_path, std::ios::binary);
    // Stays false if any animation the game has could not be copied, so the next launch tries again.
    // An animation that no .apf lists is not a failure: that copy of the game doesn't have it.
    bool anims_copied = pkg_in.is_open();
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
            {"BBA1.apf", "anims/campkids/breathe.jan"},
            {"CABH.apf", "anims/campkids/run01.jan"},
            {"CAMA.apf", "anims/campkids/jumpjoy01.jan"},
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
            {"common.apf", "anims/janitor/hint_loop.jan"},
            {"CABH.apf", "anims/janitor/jumpon_reaction.jan"},
            {"CABH.apf", "anims/janitor/fordtk.jan"},
            {"CABH.apf", "anims/janitor/ninja_slap.jan"},
            {"CABU.apf", "anims/janitor/pointup.jan"},
            // Coach Oleander (native coach skeleton + kid_coach run rig)
            {"BBA1.apf", "anims/coach/coach_breathe.jan"},
            {"CABU.apf", "anims/coach/coach_radioidle1.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_idle.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_run.jan"},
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
            // Sheegor (Turtle Lady - native shegore skeleton)
            {"ASLB.apf", "anims/shegore/posea_breathe.jan"},
            {"ASLB.apf", "anims/shegore/shegore_run.jan"},
            {"ASLB.apf", "anims/shegore/walk.jan"},
            {"ASLB.apf", "anims/shegore/inawe_start.jan"},
            {"ASLB.apf", "anims/shegore/inawe_idleloop.jan"},
            {"ASLB.apf", "anims/shegore/inawe_yesnod.jan"},
            {"ASLB.apf", "anims/shegore/posea_scream.jan"},
            {"ASLB.apf", "anims/shegore/sheegor_threaten_loboto.jan"},
            // Dr. Loboto (native lobato skeleton)
            {"ASLB.apf", "anims/lobato/lobatoposea_breathe.jan"},
            {"ASLB.apf", "anims/lobato/lobatowalk.jan"},
            {"ASLB.apf", "anims/lobato/loboto_idle_brainjars.jan"},
            {"ASLB.apf", "anims/lobato/loboto_cringe.jan"},
            {"ASLB.apf", "anims/lobato/talk1.jan"},
            {"ASLB.apf", "anims/lobato/talk2.jan"},
            {"ASLB.apf", "anims/lobato/turnslowly.jan"},
            // G-Man (native gman skeleton)
            {"MMI1.apf", "anims/gman/arrestsequence_idle.jan"},
            {"MMI1.apf", "anims/gman/clippers/flying.jan"},
            {"MMI1.apf", "anims/gman/gun_start.jan"},
            {"MMI1.apf", "anims/gman/riflescan_loop.jan"},
            {"MMI2.apf", "anims/gman/gman_diebackflip.jan"},
            {"MMI1.apf", "anims/gman/keypad.jan"},
            // Gloria Von Gouton (native gloria skeleton)
            {"ASGR.apf", "anims/gloria/gloriatalka.jan"},
            {"ASGR.apf", "anims/gloria/gloriatalkb.jan"},
            {"ASGR.apf", "anims/gloria/gloriawalkcycle.jan"},
            {"ASGR.apf", "anims/gloria/asgtsurprise.jan"},
            {"ASGR.apf", "anims/gloria/freakout_grabtrophy.jan"},
            {"ASGR.apf", "anims/gloria/talkangry1.jan"},
            // Fred Bonaparte (native fred_bonaparte skeleton). The ones in WWMA are all of him sitting at the board.
            {"ASCO.apf", "anims/fred_bonaparte/bona_idle.jan"},
            {"ASCO.apf", "anims/fred_bonaparte/fred_idle.jan"},
            {"WWMA.apf", "anims/fred_bonaparte/fred_lookingaround.jan"},
            {"", "anims/fred_bonaparte/fred_run.jan"},
            {"", "anims/fred_bonaparte/fred_drop_piecea.jan"},
            {"", "anims/fred_bonaparte/fred_stand_b.jan"},
            {"", "anims/fred_bonaparte/fred_talkmeek.jan"},
            {"", "anims/fred_bonaparte/fred_generictalk.jan"},
            // Chloe Barge + Campkids (Maloof, Mikhail, Phoebe, Quentin, Vernon)
            {"CAGP.apf", "anims/campkids/idle01.jan"},
            {"CAGP.apf", "anims/campkids/idle02.jan"},
            {"CAGP.apf", "anims/campkids/idle03.jan"},
            {"CAKC.apf", "anims/campkids/angry_phoebe.jan"},
            {"CAGP.apf", "anims/campkids/cower01.jan"},
            {"CAKC.apf", "anims/campkids/hideseeklook1.jan"},
            {"CABU.apf", "anims/campkids/crying_maloof.jan"},
            {"CABU.apf", "anims/campkids/dance01.jan"},
            {"CABU.apf", "anims/campkids/dance07.jan"},
            {"CABH.apf", "anims/campkids/drumming_phoebe.jan"},
            {"CABH.apf", "anims/campkids/dj_quentinscratch.jan"},
            // Benny Fideleo (native benny skeleton)
            {"CABH.apf", "anims/benny/breathe.jan"},
            {"CABH.apf", "anims/benny/run.jan"},
            {"CABH.apf", "anims/benny/punch.jan"},
            {"CABH.apf", "anims/benny/psi_react.jan"},
            {"CABH.apf", "anims/benny/fishidle.jan"},
            {"CABU.apf", "anims/benny/talk.jan"},
            {"BBA1.apf", "anims/benny/tked.jan"},
            // El Odio / Matador (native matador skeleton)
            {"BVMA.apf", "anims/matador/matador_a_breathe.jan"},
            {"BVMA.apf", "anims/matador/matador_a_walk.jan"},
            {"BVMA.apf", "anims/matador/capetwirl_appear.jan"},
            {"BVMA.apf", "anims/matador/capeout.jan"},
            {"BVMA.apf", "anims/matador/capein.jan"},
            {"BVMA.apf", "anims/matador/confusion_start.jan"},
            // Napoleon Bonaparte (native napoleon skeleton)
            {"WWMA.apf", "anims/napoleon/nap_stand_game_idle.jan"},
            {"WWMA.apf", "anims/napoleon/nap_stand_game_breathe.jan"},
            {"WWMA.apf", "anims/napoleon/napoleonchair_walk.jan"},
            {"WWMA.apf", "anims/napoleon/firestarting.jan"},
            {"WWMA.apf", "anims/napoleon/napoleon_shoutorders.jan"},
            {"WWMA.apf", "anims/napoleon/damage_standing.jan"},
            // Young Oleander (native kid_coach skeleton)
            {"MCTC.apf", "anims/kid_coach/kidcoach_breathe.jan"},
            {"MCTC.apf", "anims/kid_coach/fly_loop.jan"},
            {"MCTC.apf", "anims/kid_coach/kidcoach_chase_bunny.jan"},
            {"MCTC.apf", "anims/kid_coach/kidcoach_psiblast_reaction.jan"},
            {"MCTC.apf", "anims/kid_coach/kidcoach_talk.jan"},
            // El Cobra (native luchalibre skeleton)
            {"BVWC.apf", "anims/luchalibre/cobraidle1.jan"},
            {"BVWC.apf", "anims/luchalibre/cobrawalk.jan"},
            {"BVWC.apf", "anims/luchalibre/cobramelee1.jan"},
            {"BVWC.apf", "anims/luchalibre/armsraised.jan"},
            {"BVWC.apf", "anims/luchalibre/berserker.jan"},
            // El Tiger (native luchalibre skeleton)
            {"BVWT.apf", "anims/luchalibre/luchalibretigerstance.jan"},
            {"BVWT.apf", "anims/luchalibre/tigerwalk.jan"},
            {"BVWT.apf", "anims/luchalibre/tigerattack1_start.jan"},
            {"BVWT.apf", "anims/luchalibre/tigercrouch.jan"},
            {"BVWT.apf", "anims/luchalibre/tigercrouch_swipe.jan"},
            {"BVWE.apf", "anims/luchalibre/headpunch.jan"},
            // El Dragon (native luchalibre skeleton)
            {"BVWD.apf", "anims/luchalibre/dragonidle1.jan"},
            {"BVWD.apf", "anims/luchalibre/dragonwalk.jan"},
            {"BVWD.apf", "anims/luchalibre/dragonattack_start.jan"},
            {"BVWD.apf", "anims/luchalibre/dragonmelee1.jan"},
            {"BVWD.apf", "anims/luchalibre/luchalibredragonstance.jan"},
            // El Eagle (native luchalibre skeleton)
            {"BVWE.apf", "anims/luchalibre/eagleidle1.jan"},
            {"BVWE.apf", "anims/luchalibre/eaglewalk.jan"},
            {"BVWE.apf", "anims/luchalibre/eagleattack1_start.jan"},
            {"BVWE.apf", "anims/luchalibre/eaglemelee1.jan"},
            // Edgar Teglee (native edgar_teglee skeleton + retargeted walk)
            {"ASCO.apf", "anims/edgar_teglee/edgar_paint_cycle.jan"},
            {"ASCO.apf", "anims/edgar_teglee/edgar_generictalk_standinga.jan"},
            {"ASCO.apf", "anims/edgar_teglee/edgar_dialogue.jan"},
            {"ASCO.apf", "anims/edgar_teglee/edgar_paint_to_posea.jan"},
            // The Butcher (native butcher skeleton)
            {"MCBB.apf", "anims/butcher/butcher_breathe.jan"},
            {"MCBB.apf", "anims/butcher/walk.jan"},
            {"MCBB.apf", "anims/butcher/cleaverpulloutofground.jan"},
            {"MCBB.apf", "anims/butcher/sliceholeintent.jan"},
            {"MCBB.apf", "anims/butcher/butcher_death.jan"},
            {"MCBB.apf", "anims/butcher/butcher_bellylaugh.jan"},
            // Crispin Whytehead (native orderly skeleton)
            {"ASCO.apf", "anims/orderly/ord_pose.jan"},
            {"ASCO.apf", "anims/orderly/ord_run.jan"},
            {"ASCO.apf", "anims/orderly/ord_walk.jan"},
            {"ASCO.apf", "anims/orderly/ord_onemoment.jan"},
            {"ASCO.apf", "anims/orderly/ord_kick_game.jan"},
            {"ASCO.apf", "anims/orderly/crispin_psiblast_reaction.jan"},
            {"ASCO.apf", "anims/orderly/ord_taunt.jan"},
            // Becky (native becky skeleton)
            {"THCW.apf", "anims/becky/breath_pose01.jan"},
            {"THCW.apf", "anims/becky/walk_loop.jan"},
            {"THMS.apf", "anims/becky/flail_loop.jan"},
            {"THCW.apf", "anims/becky/gesture01.jan"},
            {"THCW.apf", "anims/becky/gesture02.jan"},
            {"THMS.apf", "anims/becky/flinch.jan"},
            {"THCW.apf", "anims/becky/breakdown.jan"},
            // Jasper Rolls (native jasper skeleton)
            {"THCW.apf", "anims/jasper/breathidle.jan"},
            {"THCW.apf", "anims/jasper/breathidle_2.jan"},
            {"THFB.apf", "anims/jasper/flyidle.jan"},
            {"THFB.apf", "anims/jasper/falling.jan"},
            {"THFB.apf", "anims/jasper/shoot.jan"},
            {"", "anims/jasper/confusion.jan"},
            {"THCW.apf", "anims/jasper/talk_angry.jan"},
            {"THFB.apf", "anims/jasper/impact.jan"},
            // The Phantom (native phantom skeleton + retargeted walk)
            {"THCW.apf", "anims/phantom/phantom_breathe.jan"},
            {"THCW.apf", "anims/phantom/blocklight_loop.jan"},
            {"THCW.apf", "anims/phantom/phantomattack.jan"},
            {"THCW.apf", "anims/phantom/deflect.jan"},
            {"THCW.apf", "anims/phantom/thbv001pt.jan"},
            // Den Mother (native denmother skeleton + retargeted walk)
            {"MMDM.apf", "anims/denmother/dm_combatidle.jan"},
            {"MMDM.apf", "anims/denmother/combat_talkidle.jan"},
            {"MMDM.apf", "anims/denmother/jump_loop.jan"},
            {"MMDM.apf", "anims/denmother/jump_end.jan"},
            {"MMDM.apf", "anims/denmother/dm_throwgodseye.jan"},
            {"MMDM.apf", "anims/denmother/dm_damage.jan"},
            {"MMDM.apf", "anims/denmother/talk2.jan"},
            // Rainbow Squirt (native rainbow_squirts skeleton)
            {"MMI1.apf", "anims/rainbow_squirts/idle1.jan"},
            {"MMI1.apf", "anims/rainbow_squirts/idle2.jan"},
            {"MMI1.apf", "anims/rainbow_squirts/walk.jan"},
            {"MMDM.apf", "anims/rainbow_squirts/jumpfromwindow.jan"},
            {"MMDM.apf", "anims/rainbow_squirts/snipe.jan"},
            {"MMI1.apf", "anims/rainbow_squirts/psireaction_combined.jan"},
            {"MMI1.apf", "anims/rainbow_squirts/whisper.jan"},
            // Kochamara / Ultra Coach (native ultracoach skeleton)
            {"LOCB.apf", "anims/ultracoach/ultracoachbreathe.jan"},
            {"LOCB.apf", "anims/ultracoach/ultracoachshufflefwd.jan"},
            {"LOCB.apf", "anims/ultracoach/ultracoachflycycle.jan"},
            {"LOCB.apf", "anims/ultracoach/ultracoachkick.jan"},
            {"LOCB.apf", "anims/ultracoach/kungfuposea.jan"},
            {"LOCB.apf", "anims/ultracoach/kungfuposeb.jan"},
            {"LOCB.apf", "anims/ultracoach/ultracoachdamaged.jan"},
            // Knife Thrower (native knifethrower skeleton)
            {"MCTC.apf", "anims/knifethrower/breathe_idle.jan"},
            {"MCTC.apf", "anims/knifethrower/scratch_head_idle.jan"},
            {"MCTC.apf", "anims/knifethrower/walk.jan"},
            {"MCTC.apf", "anims/knifethrower/kickattack.jan"},
            {"MCTC.apf", "anims/knifethrower/attack.jan"},
            {"MCTC.apf", "anims/knifethrower/damagefront.jan"},
            {"MCTC.apf", "anims/knifethrower/coughupsword.jan"},
            // Augustus Aquato / Evil Dad (native razdad skeleton + retargeted walk)
            {"MCBB.apf", "anims/razdad/evildad_breathe.jan"},
            {"MCBB.apf", "anims/razdad/evildad_lookaround.jan"},
            {"MCBB.apf", "anims/razdad/evildad_jump_loop.jan"},
            {"MCBB.apf", "anims/razdad/evildad_jump_end.jan"},
            {"MCBB.apf", "anims/razdad/evildad_juggle_throw.jan"},
            {"MCBB.apf", "anims/razdad/evildad_juggle_loop.jan"},
            {"MCBB.apf", "anims/razdad/evildad_unfold.jan"},
            // Meat Circus Demon Bunny (native bunnydemon skeleton)
            {"MCTC.apf", "anims/bunnydemon/idle.jan"},
            {"MCTC.apf", "anims/bunnydemon/flamingrun.jan"},
            {"MCTC.apf", "anims/bunnydemon/airspin_loop.jan"},
            {"MCBB.apf", "anims/bunnydemon/attack.jan"},
            {"MCTC.apf", "anims/bunnydemon/damagefront.jan"},
            {"MCBB.apf", "anims/bunnydemon/taunt.jan"},
            // Burly Censor (native censor1l burly skeleton)
            {"BVRB.apf", "anims/censor1l/burly_idle.jan"},
            {"BVRB.apf", "anims/censor1l/burly_walk.jan"},
            {"BVRB.apf", "anims/censor1l/burly_jumpup_start.jan"},
            {"BVRB.apf", "anims/censor1l/burly_jumpup_end.jan"},
            {"BVRB.apf", "anims/censor1l/burly_overheadattack.jan"},
            {"BVRB.apf", "anims/censor1l/burly_damagefront.jan"},
            {"BVRB.apf", "anims/censor1l/burly_scold.jan"},
            // Bulldog Painter (native streetpainters skeleton)
            {"BVRB.apf", "anims/streetpainters/breath.jan"},
            {"BVRB.apf", "anims/streetpainters/idle2.jan"},
            {"BVES.apf", "anims/streetpainters/run_bulldog.jan"},
            {"BVRB.apf", "anims/streetpainters/paint_bulldog_jump.jan"},
            {"BVRB.apf", "anims/streetpainters/recommend1.jan"},
            {"BVRB.apf", "anims/streetpainters/psiblast_reaction.jan"},
            {"BVRB.apf", "anims/streetpainters/paint_loop1.jan"},
            // Hearty Knight (native ww_pieces skeleton)
            {"WWMA.apf", "anims/ww_pieces/idle.jan"},
            {"WWMA.apf", "anims/ww_pieces/walk.jan"},
            {"WWMA.apf", "anims/ww_pieces/hop.jan"},
            {"WWMA.apf", "anims/ww_pieces/fight_loop.jan"},
            {"ASCO.apf", "anims/ww_pieces/wobble.jan"},
            {"WWMA.apf", "anims/ww_pieces/talk1.jan"},
            {"CAKC.apf", "anims/campkids/elka_comehere.jan"},
            {"CAGP.apf", "anims/bear/idle.jan"},
            {"CAGP.apf", "anims/bear/run.jan"},
            {"CAGP.apf", "anims/bear/jump_loop.jan"},
            {"CAGP.apf", "anims/bear/meleeattack1.jan"},
            {"CAGP.apf", "anims/bear/flinch.jan"},
            {"CAGP.apf", "anims/bear/swipeup.jan"},
            {"CAGP.apf", "anims/bear/jump_end.jan"},
            {"CAGP.apf", "anims/cougar/idle.jan"},
            {"CAGP.apf", "anims/cougar/walk.jan"},
            {"CAGP.apf", "anims/cougar/attack.jan"},
            {"CAGP.apf", "anims/cougar/damagefront.jan"},
            {"CAGP.apf", "anims/cougar/confusion.jan"},
            {"", "anims/squirrel/confusion.jan"},
            {"", "anims/thistles/confusionreaction.jan"},
            {"", "anims/harpies/harpiesscreamprep.jan"},
            {"BVRB.apf", "anims/bull/idle1.jan"},
            {"BVRB.apf", "anims/bull/run.jan"},
            {"BVRB.apf", "anims/bull/jump.jan"},
            {"BVRB.apf", "anims/bull/charge.jan"},
            {"BVRB.apf", "anims/bull/idle2.jan"},
            {"BVRB.apf", "anims/bull/damagedwhilerunning.jan"},
            {"BVRB.apf", "anims/bull/hoofing.jan"},
            {"LLLL.apf", "anims/lungfish/lungfishposea_breathe.jan"},
            {"LLLL.apf", "anims/lungfish/lungfishwalk.jan"},
            {"LLLL.apf", "anims/lungfish/lungfish_hthattack.jan"},
            {"LLLL.apf", "anims/lungfish/debrisdamage.jan"},
            {"LLLL.apf", "anims/lungfish/blowair.jan"},
            {"SACU.apf", "anims/megacensor/idle.jan"},
            {"SACU.apf", "anims/megacensor/run.jan"},
            {"SACU.apf", "anims/megacensor/attack_slow.jan"},
            {"SACU.apf", "anims/megacensor/rage.jan"},
            {"SACU.apf", "anims/megacensor/laugh.jan"},
            {"CAGP.apf", "anims/squirrel/sq_stand_breathe.jan"},
            {"CAGP.apf", "anims/squirrel/sq_run.jan"},
            {"CAGP.apf", "anims/squirrel/punch_reaction.jan"},
            {"CAGP.apf", "anims/squirrel/sq_sit_breathe.jan"},
            {"CAGP.apf", "anims/squirrel/sq_take_damage.jan"},
            {"CAGP.apf", "anims/squirrel/sq_sit_to_stand.jan"},
            {"CAGP.apf", "anims/salamander/idle.jan"},
            {"CAGP.apf", "anims/salamander/run.jan"},
            {"BVMA.apf", "anims/flamencodancer/fldancer_breathe.jan"},
            {"BVMA.apf", "anims/flamencodancer/fldancer_dance.jan"},
            {"BVMA.apf", "anims/flamencodancer/cheerleader_cheer.jan"},
            {"BVMA.apf", "anims/flamencodancer/fldancer_throwrose.jan"},
            {"BVES.apf", "anims/flamencodancer/lampita_cry.jan"},
            {"SACU.apf", "anims/censor2l/idle.jan"},
            {"SACU.apf", "anims/censor2l/run.jan"},
            {"SACU.apf", "anims/censor2l/jump_loop.jan"},
            {"SACU.apf", "anims/censor2l/shoot_attack.jan"},
            {"SACU.apf", "anims/censor2l/staggerfront.jan"},
            {"SACU.apf", "anims/censor2l/clipboardsweep.jan"},
            {"SACU.apf", "anims/censor2l/jump_end.jan"},
            {"SACU.apf", "anims/censor1l/melee4.jan"},
            {"ASLB.apf", "anims/pokeylope/pokeylope_idle.jan"},
            {"ASLB.apf", "anims/pokeylope/pokeylope_walk.jan"},
            {"ASLB.apf", "anims/pokeylope/pokeylope_flail.jan"},
            {"ASLB.apf", "anims/pokeylope/pokeylopelookatcake.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_psireact.jan"},
            {"MMI2.apf", "anims/boyd/boydchalk_rant02.jan"},
            {"MMI2.apf", "anims/boyd/idle2.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_idle.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_strut.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_psi_float.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_cheering.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_chillin.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_psi_react.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_dee_lite_dance_loop.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_psi_float_landing.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_cheering_extended.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_bubble_taunt.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_swinging_arms_loop.jan"},
            {"MIFL.apf", "anims/milladancers/dancer_groovin.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfcmini_idle.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfcmini_run.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfcmini_freedom.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfcmini_talk2.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/idle1.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfc_run_policeman.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/zealot_jump.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/zealot_pointr.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/zealot_breathe.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfc_tumble.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/zealot_talk.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/idle1_woman.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfc_run_woman.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfc_tumble_woman.jan"},
            {"LOMA.apf", "anims/lungfish_citizens/lfc_run.jan"},
            {"THMS.apf", "anims/hounds/houndidle.jan"},
            {"THMS.apf", "anims/hounds/houndrun.jan"},
            {"THMS.apf", "anims/hounds/houndattack.jan"},
            {"THMS.apf", "anims/hounds/hounddamagefront.jan"},
            {"THMS.apf", "anims/hounds/fireblast_loop.jan"},
            {"THMS.apf", "anims/thistles/thistleidle.jan"},
            {"THMS.apf", "anims/thistles/thistlewalk.jan"},
            {"THMS.apf", "anims/thistles/act1_loop.jan"},
            {"THMS.apf", "anims/thistles/thistlebasicmelee.jan"},
            {"THMS.apf", "anims/thistles/thistledizzy.jan"},
            {"THMS.apf", "anims/thistles/thistletalk.jan"},
            {"THMS.apf", "anims/thistles/act2_loop.jan"},
            {"THMS.apf", "anims/thistles/act3_loop.jan"},
            {"THMS.apf", "anims/flowers/breathe.jan"},
            {"THMS.apf", "anims/flowers/flowwalk2.jan"},
            {"THMS.apf", "anims/flowers/act1_loop.jan"},
            {"THMS.apf", "anims/flowers/flowtalk2.jan"},
            {"THMS.apf", "anims/flowers/flowerflinch.jan"},
            {"THMS.apf", "anims/flowers/flowdance2.jan"},
            {"THMS.apf", "anims/flowers/flowtalk.jan"},
            {"THMS.apf", "anims/flowers/act2_loop.jan"},
            {"THMS.apf", "anims/flowers/act3_loop.jan"},
            {"THMS.apf", "anims/puppies/idle.jan"},
            {"THMS.apf", "anims/puppies/puppiesprance.jan"},
            {"THMS.apf", "anims/puppies/puppieslick.jan"},
            {"THMS.apf", "anims/puppies/flinch.jan"},
            {"THMS.apf", "anims/harpies/harpiesflying.jan"},
            {"THMS.apf", "anims/harpies/harpiesyankuploop.jan"},
            {"THMS.apf", "anims/harpies/harpiesshoot.jan"},
            {"THMS.apf", "anims/harpies/harpiesdropdownprep.jan"},
            {"THMS.apf", "anims/harpies/harpiesscreamloop.jan"},
            {"THMS.apf", "anims/birdies/flying.jan"},
            {"THMS.apf", "anims/birdies/flinch.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/idlea.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/walk.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/shoot.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/flincha_start.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/retreat.jan"},
            {"MIFL.apf", "anims/demon/demon_breathe_arms.jan"},
            {"MIFL.apf", "anims/demon/demon_walk_fwd.jan"},
            {"MIFL.apf", "anims/demon/demon_attack_arms.jan"},
            {"MMI1.apf", "anims/demon/censor_take_damage_arms.jan"},
            {"MIFL.apf", "anims/demon/demon_arms_out.jan"},
            {"ASUP.apf", "anims/as_rat/idle.jan"},
            {"ASUP.apf", "anims/as_rat/run.jan"},
            {"ASUP.apf", "anims/as_rat/confusion.jan"},
            {"ASUP.apf", "anims/as_rat/invisiblereaction.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/alert_idle.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/jump.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/bunnyfly_loop.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/pickupidle_eartwitch.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/confusion.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/eartwitch_idle.jan"},
            {"MCTC.apf", "anims/meatcircus_bunny/fly_land.jan"},
            {"CABH.apf", "anims/seagull/lookaround01.jan"},
            {"CABH.apf", "anims/seagull/walk.jan"},
            {"CABH.apf", "anims/seagull/fly.jan"},
            {"CABH.apf", "anims/seagull/peckfish.jan"},
            {"CABH.apf", "anims/seagull/confusion_loop.jan"},
            {"CABH.apf", "anims/seagull/lookaround02.jan"},
            {"CABH.apf", "anims/seagull/land.jan"},
            {"ASLB.apf", "anims/crows/stand.jan"},
            {"ASLB.apf", "anims/crows/hop.jan"},
            {"ASLB.apf", "anims/crows/fly_loop.jan"},
            {"ASLB.apf", "anims/crows/peckingground.jan"},
            {"ASLB.apf", "anims/crows/alarmed.jan"},
            {"ASLB.apf", "anims/crows/lookaround.jan"},
            {"ASLB.apf", "anims/crows/fly_end.jan"},
            // Emote Wheel gestures (see emote_tables.h)
            {"BBA1.apf", "anims/campkids/talk_hand_rt.jan"},
            {"CABU.apf", "anims/campkids/laugh01.jan"},
            {"CABH.apf", "anims/campkids/yes.jan"},
            {"CABU.apf", "anims/lili/lilia_talk01.jan"},
            {"BBA1.apf", "anims/dogen/talk.jan"},
            {"BBA1.apf", "anims/dogen/cower1.jan"},
            {"CABU.apf", "anims/dogen/hatadjust.jan"},
            {"ASCO.apf", "anims/sasha/sashagesture2.jan"},
            {"ASCO.apf", "anims/sasha/sashagesture3.jan"},
            {"ASCO.apf", "anims/sasha/sasha_talk.jan"},
            {"CABU.apf", "anims/sasha/gesture_concerned.jan"},
            {"ASCO.apf", "anims/milla/milla_talk.jan"},
            {"MIFL.apf", "anims/milla/milla_danceloop03.jan"},
            {"MIFL.apf", "anims/milla/milla_danceloop02.jan"},
            {"CABH.apf", "anims/janitor/talk1.jan"},
            {"CABU.apf", "anims/janitor/talk_brandishfistrt.jan"},
            {"CABH.apf", "anims/janitor/talk_loop.jan"},
            {"CABH.apf", "anims/janitor/point_janitor.jan"},
            {"CABH_NIGHT.apf", "anims/janitor/a_headnod_scout.jan"},
            {"BBA1.apf", "anims/coach/coach_talk.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_rant01.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_talk01.jan"},
            {"CABH.apf", "anims/bobby/talk_point.jan"},
            {"BBA1.apf", "anims/bobby/a_taunt02.jan"},
            {"CABH.apf", "anims/bobby/cower.jan"},
            {"ASCO.apf", "anims/shegore/poseb_talk1.jan"},
            {"ASCO.apf", "anims/shegore/poseb_talk2.jan"},
            {"MMDM.apf", "anims/gman/signwave.jan"},
            {"MMI1.apf", "anims/gman/flowersguitar.jan"},
            {"MMI1.apf", "anims/gman/phonetalk.jan"},
            {"ASGR.apf", "anims/gloria/gloriaidlewave.jan"},
            {"ASGR.apf", "anims/gloria/gloriaidlebow.jan"},
            {"ASCO.apf", "anims/gloria/talkangry2.jan"},
            {"ASCO.apf", "anims/fred_bonaparte/fred_talkconfident.jan"},
            {"ASCO.apf", "anims/fred_bonaparte/bona_beingfrench.jan"},
            {"ASCO.apf", "anims/fred_bonaparte/fred_shout_orders.jan"},
            {"CABH.apf", "anims/benny/scared.jan"},
            {"WWMA.apf", "anims/napoleon/talk1_loop.jan"},
            {"WWMA.apf", "anims/napoleon/talk3_loop.jan"},
            {"WWMA.apf", "anims/napoleon/talk2_loop.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_talka.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_idle_scared.jan"},
            {"MCBB.apf", "anims/kid_coach/kidcoach_talkb.jan"},
            {"BVWC.apf", "anims/luchalibre/talk1.jan"},
            {"BVWC.apf", "anims/luchalibre/victory_loop.jan"},
            {"BVWC.apf", "anims/luchalibre/victory_loop2.jan"},
            {"BVWC.apf", "anims/luchalibre/talk2.jan"},
            {"BVWC.apf", "anims/luchalibre/talk3.jan"},
            {"BVES.apf", "anims/edgar_teglee/happylook_talk.jan"},
            {"BVES.apf", "anims/edgar_teglee/happylook.jan"},
            {"BVES.apf", "anims/edgar_teglee/edgar_psiblast_reaction_standing.jan"},
            {"ASCO.apf", "anims/orderly/crispin_generic_talka.jan"},
            {"ASCO.apf", "anims/orderly/crispin_generic_talkb.jan"},
            {"THCW.apf", "anims/becky/gesture03.jan"},
            {"THCW.apf", "anims/becky/gesture04.jan"},
            {"THCW.apf", "anims/jasper/talk_calm.jan"},
            {"MMI1.apf", "anims/rainbow_squirts/rnbwsqrt_talk.jan"},
            {"LOCB.apf", "anims/ultracoach/ultracoachspeak1.jan"},
            {"LOCB.apf", "anims/ultracoach/ultracoachpowerup_loop.jan"},
            {"MCBB.apf", "anims/razdad/evildad_talk.jan"},
            {"MCBB.apf", "anims/razdad/evildadcartwheel_loop.jan"},
            {"MCBB.apf", "anims/razdad/evildad_talka.jan"},
            {"MCBB.apf", "anims/razdad/evildad_talkb.jan"},
            {"BVRB.apf", "anims/streetpainters/gesture01.jan"},
            {"BVES.apf", "anims/streetpainters/gesture03.jan"},
            {"BVRB.apf", "anims/streetpainters/talk.jan"},
            {"BVRB.apf", "anims/streetpainters/gesture05.jan"},
            {"BVRB.apf", "anims/streetpainters/gesture07.jan"},
            {"WWMA.apf", "anims/ww_pieces/talk.jan"},
            {"WWMA.apf", "anims/ww_pieces/talk2.jan"},
            {"WWMA.apf", "anims/ww_pieces/talk3.jan"},
            {"BVES.apf", "anims/bull/wave.jan"},
            {"NIMP.apf", "anims/lungfish/lungfishb_roar.jan"},
            {"BVES.apf", "anims/matador/matador_talk.jan"},
            // Fitting animations for characters that had none for an action. Files marked "" are in no level's list
            {"ASUP.apf", "anims/as_rat/explode.jan"},
            {"ASUP.apf", "anims/as_rat/tk.jan"},
            {"THMS.apf", "anims/birdies/firestarting.jan"},
            {"", "anims/birdies/flyingchirping.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_boyd_bottlethrow.jan"},
            {"MMDM.apf", "anims/boyd/boydmilkcrate/asmi_boyd_breathe_loop.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_boyd_freeze.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_boyd_walk.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_confusion.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_firestarting.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_flinch.jan"},
            {"", "anims/boyd/boydmilkcrate/asmi_tk.jan"},
            {"", "anims/boyd/boydmilkcrate/throwcocktail.jan"},
            {"CABH.apf", "anims/cougar/tk_loop.jan"},
            {"MMI1.apf", "anims/gman/rollingpinhit.jan"},
            {"MMI1.apf", "anims/gman/tk_loop.jan"},
            {"THFB.apf", "anims/hounds/tk.jan"},
            {"CABU.apf", "anims/janitor/a_viola_scout.jan"},
            {"BVWC.apf", "anims/luchalibre/luchalibretakedamage.jan"},
            {"LLLL.apf", "anims/lungfish/swim.jan"},
            {"LOCB.apf", "anims/lungfish_citizens/lfcmini_talk.jan"},
            {"THCW.apf", "anims/phantom/blocklight_end.jan"},
            {"THCW.apf", "anims/phantom/blocklight_start.jan"},
            {"", "anims/pokeylope/pokeylope_chewing.jan"},
            {"", "anims/pokeylope/pokeylopebrainless.jan"},
            {"ASCO.apf", "anims/pokeylope/tk_fail.jan"},
            {"", "anims/puppies/jumpon.jan"},
            {"MMI1.apf", "anims/rainbow_squirts/knock.jan"},
            {"CAGP.apf", "anims/salamander/swim.jan"},
            {"CAGP.apf", "anims/squirrel/pushed_loop.jan"},
            {"BVRB.apf", "anims/streetpainters/gesture04.jan"},
            {"LOCB.apf", "anims/ultracoach/kungfuposec_idle.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/tk_loop.jan"},
            // Emote Wheel animations for the emotes that had none
            {"", "anims/dartnew/dartidle01.jan"},
            {"", "anims/dartnew/idle_bowandwave.jan"},
            {"CAKC.apf", "anims/campkids/elka_comehere.jan"},
            {"CAGP.apf", "anims/bear/exhausted_loop.jan"},
            {"CAGP.apf", "anims/bear/tk_loop.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_confused.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_talk02.jan"},
            {"ASGR.apf", "anims/boyd/boydchalk_talk03.jan"},
            {"", "anims/bull/dazed.jan"},
            {"BVMA.apf", "anims/bull/gettingspeared.jan"},
            {"BVES.apf", "anims/bull/hindlegstand.jan"},
            {"BVES.apf", "anims/bull/rearup.jan"},
            {"MCTC.apf", "anims/bunnydemon/confusion.jan"},
            {"MCTC.apf", "anims/bunnydemon/hityourself_loop.jan"},
            {"MCTC.apf", "anims/bunnydemon/spawn.jan"},
            {"MCBB.apf", "anims/butcher/kneebendpain_loop.jan"},
            {"MCBB.apf", "anims/butcher/stomp.jan"},
            {"", "anims/butcher/talk.jan"},
            {"BVRB.apf", "anims/censor1l/confusion.jan"},
            {"BVRB.apf", "anims/censor1l/inspection_lf.jan"},
            {"", "anims/censor1l/inspection_rt.jan"},
            {"BVRB.apf", "anims/censor1l/jumpup_loop.jan"},
            {"", "anims/censor1l/kamikazespin.jan"},
            {"BVRB.apf", "anims/censor1l/receiveorders.jan"},
            {"BVRB.apf", "anims/censor2l/confused.jan"},
            {"", "anims/censor2l/giveordersattack.jan"},
            {"", "anims/censor2l/giveordersinspect.jan"},
            {"BVRB.apf", "anims/censor2l/inspection1.jan"},
            {"", "anims/censor2l/inspection2.jan"},
            {"", "anims/coach/coach_point_yell_l.jan"},
            {"", "anims/coach/coach_point_yell_r.jan"},
            {"", "anims/coach/coach_psi_confusion.jan"},
            {"", "anims/crows/jarfascination.jan"},
            {"ASCO.apf", "anims/crows/stand_flap.jan"},
            {"MIFL.apf", "anims/demon/demon_rise.jan"},
            {"MIFL.apf", "anims/demon/demon_shock.jan"},
            {"", "anims/demon/demon_walk_arms.jan"},
            {"", "anims/denmother/dm_backflip.jan"},
            {"", "anims/denmother/talk1.jan"},
            {"", "anims/dogen/celebrate.jan"},
            {"", "anims/dogen/talk_hand_lf.jan"},
            {"CABH.apf", "anims/dogen/treemad.jan"},
            {"BVES.apf", "anims/edgar_teglee/edgarshakeheadloop.jan"},
            {"THMS.apf", "anims/flowers/flowerfirestarting.jan"},
            {"", "anims/fred_bonaparte/fred_generictalk_b.jan"},
            {"MMI1.apf", "anims/gman/flowersgrieve.jan"},
            {"MMI1.apf", "anims/gman/plungertrumpet.jan"},
            {"MMI2.apf", "anims/gman/riflecuddle.jan"},
            {"MMI1.apf", "anims/gman/rollingpinwall.jan"},
            {"THFB.apf", "anims/harpies/confusion.jan"},
            {"", "anims/harpies/harpiesflyingshreiking.jan"},
            {"", "anims/harpies/harpyflying.jan"},
            {"THFB.apf", "anims/hounds/attackself.jan"},
            {"THFB.apf", "anims/hounds/invisiblereaction.jan"},
            {"CABH.apf", "anims/janitor/a_startled_scout.jan"},
            {"THFB.apf", "anims/jasper/injured.jan"},
            {"MCTC.apf", "anims/knifethrower/confusion.jan"},
            {"MCTC.apf", "anims/knifethrower/tk.jan"},
            {"", "anims/lobato/lobatotauntedbyshegor.jan"},
            {"", "anims/lungfish/lungfish_shake_out.jan"},
            {"", "anims/lungfish/lungfish_smdam.jan"},
            {"LOCB.apf", "anims/lungfish_citizens/heartattack.jan"},
            {"", "anims/lungfish_citizens/backaway1.jan"},
            {"", "anims/lungfish_citizens/talkidle1_loop.jan"},
            {"", "anims/lungfish_citizens/zealot_levitate_flycycle.jan"},
            {"LOCB.apf", "anims/lungfish_citizens/zealot_pointl.jan"},
            {"BVES.apf", "anims/matador/confusion_loop.jan"},
            {"", "anims/matador/matador_a_sweepcapeslash.jan"},
            {"SACU.apf", "anims/megacensor/rip.jan"},
            {"SACU.apf", "anims/megacensor/walk.jan"},
            {"MIFL.apf", "anims/milla/milla_psi_confusion.jan"},
            {"", "anims/milla/milla_psi_move.jan"},
            {"WWMA.apf", "anims/napoleon/shocked.jan"},
            {"", "anims/phantom/phantomactivate.jan"},
            {"", "anims/pokeylope/approach.jan"},
            {"ASCO.apf", "anims/pokeylope/cake_reaction.jan"},
            {"", "anims/pokeylope/kissedbyshegor.jan"},
            {"THMS.apf", "anims/puppies/firestarting.jan"},
            {"THMS.apf", "anims/puppies/tk.jan"},
            {"", "anims/rainbow_squirts/rnbwsqrt_jump_a.jan"},
            {"CAGP.apf", "anims/salamander/walk.jan"},
            {"", "anims/sasha/sashapose2.jan"},
            {"CABH.apf", "anims/seagull/tk.jan"},
            {"", "anims/shegore/shegortauntlobato.jan"},
            {"", "anims/squirrel/eatnut.jan"},
            {"CAGP.apf", "anims/squirrel/squirrel_admireacorn.jan"},
            {"", "anims/squirrel/treeclimb.jan"},
            {"BVRB.apf", "anims/streetpainters/gesture06.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/confusion.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/invisiblereaction.jan"},
            {"WWMA.apf", "anims/ww_walkingcannon/standshoot.jan"},
        };

        std::unordered_map<std::string, std::vector<std::string>> anims_by_apf;
        for (const auto& a : kAnims) {
            anims_by_apf[a.apf_name].push_back(a.anim_path);
        }

        std::vector<std::uint8_t> buf;
        std::unordered_set<std::string> missing_anims;
        for (const auto& kv : anims_by_apf) {
            std::vector<std::uint8_t> apf;
            const bool loaded_apf = !kv.first.empty() && detail::read_file_bytes(pack_dir / kv.first, apf);
            if (!loaded_apf && !kv.first.empty() && std::filesystem::exists(pack_dir / kv.first, ec)) anims_copied = false;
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
                                static_cast<std::streamsize>(ait->second.pkg_size)) &&
                    detail::write_file_bytes(out_anim, buf.data(), buf.size())) {
                    ++stats.anims_written;
                } else {
                    anims_copied = false;
                }
            }
        }
        // Fallback scan across all .apf files if any anim wasn't in its primary .apf (handles regional/port variants)
        if (!missing_anims.empty()) {
            for (const auto& entry : std::filesystem::directory_iterator(pack_dir, ec)) {
                if (missing_anims.empty()) break;
                if (!entry.is_regular_file() || entry.path().extension() != ".apf") continue;
                std::vector<std::uint8_t> apf;
                if (!detail::read_file_bytes(entry.path(), apf)) {
                    anims_copied = false;
                    continue;
                }
                const auto idx = detail::index_apf_anims(apf);
                for (auto it = missing_anims.begin(); it != missing_anims.end();) {
                    auto ait = idx.find(*it);
                    if (ait != idx.end()) {
                        buf.resize(ait->second.pkg_size);
                        pkg_in.clear();
                        pkg_in.seekg(static_cast<std::streamoff>(ait->second.pkg_offset), std::ios::beg);
                        if (pkg_in.read(reinterpret_cast<char*>(buf.data()),
                                        static_cast<std::streamsize>(ait->second.pkg_size)) &&
                            detail::write_file_bytes(work_resource_dir / *it, buf.data(), buf.size())) {
                            ++stats.anims_written;
                        } else {
                            anims_copied = false;
                        }
                        it = missing_anims.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }
        // Animations that no level lists are still in the game's package
        if (!missing_anims.empty()) {
            for (const auto& kv : detail::find_pkg_files(pkg_in, missing_anims)) {
                buf.resize(kv.second.pkg_size);
                pkg_in.clear();
                pkg_in.seekg(static_cast<std::streamoff>(kv.second.pkg_offset), std::ios::beg);
                if (pkg_in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size())) &&
                    detail::write_file_bytes(work_resource_dir / kv.first, buf.data(), buf.size())) {
                    ++stats.anims_written;
                } else {
                    anims_copied = false;
                }
            }
        }
        // Synthesize skeleton-exact, character-space retargeted walk/jump .jan files for
        // characters whose native folders have no walk/run animation (Lili, Sasha, Milla, Coach).
        // ESkelAnim::Create() requires exact root name and joint count equality with the target .plb.
        struct RetargetJob {
            const char* target_idle_rel;
            const char* src_idle_rel;
            const char* src_motion_rel;
            const char* out_rel;
        };
        static constexpr RetargetJob kRetargets[] = {
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan",      "anims/campkids/run01.jan",       "anims/lili/psycoop_walk.jan"},
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan",      "anims/campkids/jumpjoy01.jan",   "anims/lili/psycoop_jump.jan"},
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan",      "anims/campkids/dance01.jan", "anims/lili/psycoop_dance.jan"},
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan",      "anims/campkids/angry_phoebe.jan", "anims/lili/psycoop_taunt.jan"},
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan",      "anims/campkids/laugh01.jan", "anims/lili/psycoop_laugh.jan"},
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan",      "anims/campkids/cower01.jan", "anims/lili/psycoop_cower.jan"},
            {"anims/sasha/sasha_idle1.jan",   "anims/janitor/idle1_janitor.jan", "anims/janitor/walk_scout.jan",   "anims/sasha/psycoop_walk.jan"},
            {"anims/milla/idle01.jan",        "anims/janitor/idle1_janitor.jan", "anims/janitor/walk_scout.jan",   "anims/milla/psycoop_walk.jan"},
            {"anims/coach/coach_breathe.jan", "anims/kid_coach/kidcoach_idle.jan","anims/kid_coach/kidcoach_run.jan","anims/coach/psycoop_walk.jan"},
            {"anims/edgar_teglee/edgar_generictalk_standinga.jan", "anims/janitor/idle1_janitor.jan", "anims/janitor/walk_scout.jan", "anims/edgar_teglee/psycoop_walk.jan"},
            {"anims/phantom/phantom_breathe.jan", "anims/janitor/idle1_janitor.jan", "anims/janitor/walk_scout.jan", "anims/phantom/psycoop_walk.jan"},
            {"anims/denmother/dm_combatidle.jan", "anims/janitor/idle1_janitor.jan", "anims/janitor/walk_scout.jan", "anims/denmother/psycoop_walk.jan"},
            {"anims/razdad/evildad_breathe.jan", "anims/janitor/idle1_janitor.jan", "anims/janitor/walk_scout.jan", "anims/razdad/psycoop_walk.jan"},
            {"anims/orderly/ord_pose.jan", "anims/janitor/idle1_janitor.jan", "anims/janitor/fordtk.jan", "anims/orderly/psycoop_jump.jan"},
            // Emotes from the campers, for characters whose arms, legs and spine have the same joint names
            {"anims/campkids/breathe.jan", "anims/dartnew/dartidle01.jan", "anims/dartnew/idle_bowandwave.jan", "anims/campkids/psycoop_wave.jan"},
            {"anims/dogen/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/dogen/psycoop_dance.jan"},
            {"anims/dogen/idle1.jan", "anims/dartnew/dartidle01.jan", "anims/dartnew/idle_bowandwave.jan", "anims/dogen/psycoop_wave.jan"},
            {"anims/dogen/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/dogen/psycoop_follow.jan"},
            {"anims/dogen/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/dogen/psycoop_laugh.jan"},
            {"anims/benny/breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/talk_hand_rt.jan", "anims/benny/psycoop_wave.jan"},
            {"anims/benny/breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/jumpjoy01.jan", "anims/benny/psycoop_jump.jan"},
            {"anims/benny/breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/benny/psycoop_dance.jan"},
            {"anims/benny/breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/benny/psycoop_laugh.jan"},
            {"anims/sasha/sasha_idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/sasha/psycoop_dance.jan"},
            {"anims/janitor/idle1_janitor.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/janitor/psycoop_dance.jan"},
            {"anims/coach/coach_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/coach/psycoop_dance.jan"},
            {"anims/boyd/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/boyd/psycoop_dance.jan"},
            {"anims/shegore/posea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/shegore/psycoop_dance.jan"},
            {"anims/lobato/lobatoposea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/lobato/psycoop_dance.jan"},
            {"anims/edgar_teglee/edgar_generictalk_standinga.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/edgar_teglee/psycoop_dance.jan"},
            {"anims/orderly/ord_pose.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/orderly/psycoop_dance.jan"},
            {"anims/orderly/ord_pose.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/orderly/psycoop_laugh.jan"},
            {"anims/matador/matador_a_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/matador/psycoop_dance.jan"},
            {"anims/kid_coach/kidcoach_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/kid_coach/psycoop_dance.jan"},
            {"anims/kid_coach/kidcoach_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/jumpjoy01.jan", "anims/kid_coach/psycoop_jump.jan"},
            {"anims/kid_coach/kidcoach_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/kid_coach/psycoop_laugh.jan"},
            {"anims/butcher/butcher_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/butcher/psycoop_dance.jan"},
            {"anims/rainbow_squirts/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/rainbow_squirts/psycoop_dance.jan"},
            {"anims/rainbow_squirts/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/rainbow_squirts/psycoop_laugh.jan"},
            {"anims/ultracoach/ultracoachbreathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance07.jan", "anims/ultracoach/psycoop_dance.jan"},
            {"anims/denmother/dm_combatidle.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/denmother/psycoop_dance.jan"},
            {"anims/denmother/dm_combatidle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/denmother/psycoop_laugh.jan"},
            {"anims/streetpainters/breath.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/streetpainters/psycoop_dance.jan"},
            {"anims/becky/breath_pose01.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/becky/psycoop_dance.jan"},
            {"anims/bobby/b_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/bobby/psycoop_dance.jan"},
            {"anims/gloria/gloriatalka.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/gloria/psycoop_dance.jan"},
            {"anims/fred_bonaparte/bona_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/fred_bonaparte/psycoop_dance.jan"},
            {"anims/napoleon/nap_stand_game_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/napoleon/psycoop_dance.jan"},
            {"anims/jasper/breathidle.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/jasper/psycoop_dance.jan"},
            {"anims/phantom/phantom_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/phantom/psycoop_dance.jan"},
            {"anims/knifethrower/breathe_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/dance01.jan", "anims/knifethrower/psycoop_dance.jan"},
            {"anims/bobby/b_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/bobby/psycoop_laugh.jan"},
            {"anims/jasper/breathidle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/jasper/psycoop_laugh.jan"},
            {"anims/jasper/breathidle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/jasper/psycoop_cower.jan"},
            {"anims/phantom/phantom_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/phantom/psycoop_laugh.jan"},
            {"anims/phantom/phantom_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/phantom/psycoop_cower.jan"},
            {"anims/knifethrower/breathe_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/knifethrower/psycoop_laugh.jan"},
            {"anims/knifethrower/breathe_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/knifethrower/psycoop_cower.jan"},
            {"anims/sasha/sasha_idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/sasha/psycoop_laugh.jan"},
            {"anims/gloria/gloriatalka.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/gloria/psycoop_laugh.jan"},
            {"anims/gloria/gloriatalka.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/gloria/psycoop_cower.jan"},
            {"anims/fred_bonaparte/bona_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/fred_bonaparte/psycoop_laugh.jan"},
            {"anims/fred_bonaparte/bona_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/fred_bonaparte/psycoop_cower.jan"},
            {"anims/napoleon/nap_stand_game_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/napoleon/psycoop_laugh.jan"},
            {"anims/janitor/idle1_janitor.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/janitor/psycoop_laugh.jan"},
            {"anims/janitor/idle1_janitor.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/janitor/psycoop_cower.jan"},
            {"anims/coach/coach_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/coach/psycoop_laugh.jan"},
            {"anims/coach/coach_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/coach/psycoop_cower.jan"},
            {"anims/boyd/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/boyd/psycoop_laugh.jan"},
            {"anims/boyd/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/boyd/psycoop_cower.jan"},
            {"anims/lobato/lobatoposea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/lobato/psycoop_laugh.jan"},
            {"anims/lobato/lobatoposea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/lobato/psycoop_cower.jan"},
            {"anims/edgar_teglee/edgar_generictalk_standinga.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/edgar_teglee/psycoop_laugh.jan"},
            {"anims/edgar_teglee/edgar_generictalk_standinga.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/edgar_teglee/psycoop_cower.jan"},
            {"anims/shegore/posea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/shegore/psycoop_cower.jan"},
            {"anims/shegore/posea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/shegore/psycoop_laugh.jan"},
            {"anims/streetpainters/breath.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/streetpainters/psycoop_cower.jan"},
            {"anims/streetpainters/breath.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/streetpainters/psycoop_laugh.jan"},
            {"anims/becky/breath_pose01.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/becky/psycoop_cower.jan"},
            {"anims/becky/breath_pose01.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/becky/psycoop_laugh.jan"},
            {"anims/ultracoach/ultracoachbreathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/ultracoach/psycoop_cower.jan"},
            {"anims/ultracoach/ultracoachbreathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/ultracoach/psycoop_laugh.jan"},
            {"anims/denmother/dm_combatidle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/denmother/psycoop_cower.jan"},
            {"anims/butcher/butcher_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/butcher/psycoop_cower.jan"},
            {"anims/orderly/ord_pose.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/orderly/psycoop_cower.jan"},
            {"anims/matador/matador_a_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/matador/psycoop_laugh.jan"},
            {"anims/matador/matador_a_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/matador/psycoop_cower.jan"},
            {"anims/kid_coach/kidcoach_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/kid_coach/psycoop_cower.jan"},
            {"anims/napoleon/nap_stand_game_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/napoleon/psycoop_cower.jan"},
            {"anims/milla/meditate.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/milla/psycoop_laugh.jan"},
            {"anims/milla/meditate.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/milla/psycoop_cower.jan"},
            {"anims/sasha/sasha_idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/sasha/psycoop_cower.jan"},
            {"anims/gman/arrestsequence_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/gman/psycoop_laugh.jan"},
            {"anims/gman/arrestsequence_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/gman/psycoop_cower.jan"},
            {"anims/luchalibre/cobraidle1.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/luchalibre/psycoop_laugh.jan"},
            {"anims/luchalibre/cobraidle1.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/luchalibre/psycoop_cower.jan"},
            {"anims/censor1l/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/censor1l/psycoop_laugh.jan"},
            {"anims/censor1l/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/censor1l/psycoop_cower.jan"},
            {"anims/censor2l/idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/censor2l/psycoop_laugh.jan"},
            {"anims/censor2l/idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/censor2l/psycoop_cower.jan"},
            {"anims/milladancers/dancer_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/laugh01.jan", "anims/milladancers/psycoop_laugh.jan"},
            {"anims/milladancers/dancer_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/milladancers/psycoop_cower.jan"},
            {"anims/rainbow_squirts/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/rainbow_squirts/psycoop_cower.jan"},
            // Follow gestures use the same target skeletons as the dance retargets above.
            {"anims/lili/lili_waitcycle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/lili/psycoop_follow.jan"},
            {"anims/benny/breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/benny/psycoop_follow.jan"},
            {"anims/sasha/sasha_idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/sasha/psycoop_follow.jan"},
            {"anims/janitor/idle1_janitor.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/janitor/psycoop_follow.jan"},
            {"anims/coach/coach_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/coach/psycoop_follow.jan"},
            {"anims/boyd/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/boyd/psycoop_follow.jan"},
            {"anims/shegore/posea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/shegore/psycoop_follow.jan"},
            {"anims/lobato/lobatoposea_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/lobato/psycoop_follow.jan"},
            {"anims/edgar_teglee/edgar_generictalk_standinga.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/edgar_teglee/psycoop_follow.jan"},
            {"anims/orderly/ord_pose.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/orderly/psycoop_follow.jan"},
            {"anims/matador/matador_a_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/matador/psycoop_follow.jan"},
            {"anims/kid_coach/kidcoach_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/kid_coach/psycoop_follow.jan"},
            {"anims/butcher/butcher_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/butcher/psycoop_follow.jan"},
            {"anims/rainbow_squirts/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/rainbow_squirts/psycoop_follow.jan"},
            {"anims/ultracoach/ultracoachbreathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/ultracoach/psycoop_follow.jan"},
            {"anims/denmother/dm_combatidle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/denmother/psycoop_follow.jan"},
            {"anims/streetpainters/breath.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/streetpainters/psycoop_follow.jan"},
            {"anims/becky/breath_pose01.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/becky/psycoop_follow.jan"},
            // Characters with distinct skeletons use their own idle as the retarget base.
            {"anims/milla/meditate.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/milla/psycoop_follow.jan"},
            {"anims/bobby/b_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/bobby/psycoop_follow.jan"},
            {"anims/gloria/gloriatalka.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/gloria/psycoop_follow.jan"},
            {"anims/fred_bonaparte/bona_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/fred_bonaparte/psycoop_follow.jan"},
            {"anims/napoleon/nap_stand_game_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/napoleon/psycoop_follow.jan"},
            {"anims/jasper/breathidle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/jasper/psycoop_follow.jan"},
            {"anims/phantom/phantom_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/phantom/psycoop_follow.jan"},
            {"anims/knifethrower/breathe_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/knifethrower/psycoop_follow.jan"},
            {"anims/razdad/evildad_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/razdad/psycoop_follow.jan"},
            {"anims/boyd/boydmilkcrate/asmi_boyd_breathe_loop.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/boyd/boydmilkcrate/psycoop_follow.jan"},
            // Shared rigs for the lucha characters and dancers each need one retarget.
            {"anims/gman/arrestsequence_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/gman/psycoop_follow.jan"},
            {"anims/censor2l/idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/censor2l/psycoop_follow.jan"},
            {"anims/flamencodancer/fldancer_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/flamencodancer/psycoop_follow.jan"},
            {"anims/luchalibre/cobraidle1.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/luchalibre/psycoop_follow.jan"},
            {"anims/milladancers/dancer_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/milladancers/psycoop_follow.jan"},
            // Shared censor and distinct theater plant rigs.
            {"anims/censor1l/idle1.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/censor1l/psycoop_follow.jan"},
            {"anims/megacensor/idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/megacensor/psycoop_follow.jan"},
            {"anims/thistles/thistletalk.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/thistles/psycoop_follow.jan"},
            {"anims/flowers/flowtalk.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/flowers/psycoop_follow.jan"},
            {"anims/lungfish_citizens/lfcmini_idle.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/lungfish_citizens/psycoop_mini_follow.jan"},
            {"anims/lungfish_citizens/zealot_breathe.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/lungfish_citizens/psycoop_male_follow.jan"},
            {"anims/lungfish_citizens/idle1_woman.jan", "anims/campkids/breathe.jan", "anims/campkids/elka_comehere.jan", "anims/lungfish_citizens/psycoop_woman_follow.jan"},
            // The Lungfish lady has one more joint than her neighbors, so their animations don't fit her as they are
            {"anims/lungfish_citizens/idle1_woman.jan", "anims/lungfish_citizens/zealot_breathe.jan", "anims/lungfish_citizens/zealot_jump.jan", "anims/lungfish_citizens/psycoop_woman_jump.jan"},
            {"anims/lungfish_citizens/idle1_woman.jan", "anims/lungfish_citizens/zealot_breathe.jan", "anims/lungfish_citizens/zealot_pointr.jan", "anims/lungfish_citizens/psycoop_woman_point.jan"},
            {"anims/lungfish_citizens/idle1_woman.jan", "anims/lungfish_citizens/zealot_breathe.jan", "anims/lungfish_citizens/zealot_talk.jan", "anims/lungfish_citizens/psycoop_woman_talk.jan"},
        };
        for (const auto& job : kRetargets) {
            const auto out_path = work_resource_dir / job.out_rel;
            if (std::filesystem::is_regular_file(out_path, ec) &&
                std::filesystem::file_size(out_path, ec) > 64 && !ec) {
                continue;
            }
            std::vector<std::uint8_t> tgt_b, src_i, src_m, retargeted;
            if (detail::read_file_bytes(work_resource_dir / job.target_idle_rel, tgt_b) &&
                detail::read_file_bytes(work_resource_dir / job.src_idle_rel, src_i) &&
                detail::read_file_bytes(work_resource_dir / job.src_motion_rel, src_m) &&
                detail::retarget_xajp_anim(tgt_b, src_i, src_m, retargeted) &&
                detail::write_file_bytes(out_path, retargeted.data(), retargeted.size())) {
                ++stats.anims_written;
            } else {
                anims_copied = false;
            }
        }
        // Animations of only the upper body or head, completed with the character's idle animation
        struct MergeJob {
            const char* full_rel;
            const char* partial_rel;
            const char* out_rel;
        };
        static constexpr MergeJob kMerges[] = {
            {"anims/dogen/idle1.jan", "anims/dogen/punch_priority.jan", "anims/dogen/psycoop_punch.jan"},
            {"anims/bobby/b_breathe.jan", "anims/bobby/talk_point.jan", "anims/bobby/psycoop_point.jan"},
            {"anims/campkids/breathe.jan", "anims/campkids/yes.jan", "anims/campkids/psycoop_yes.jan"},
        };
        for (const auto& job : kMerges) {
            const auto out_path = work_resource_dir / job.out_rel;
            if (std::filesystem::is_regular_file(out_path, ec) &&
                std::filesystem::file_size(out_path, ec) > 64 && !ec) continue;
            std::vector<std::uint8_t> full, partial, merged;
            if (detail::read_file_bytes(work_resource_dir / job.full_rel, full) &&
                detail::read_file_bytes(work_resource_dir / job.partial_rel, partial) &&
                detail::merge_partial_xajp_anim(full, partial, merged) &&
                detail::write_file_bytes(out_path, merged.data(), merged.size())) {
                ++stats.anims_written;
            } else {
                anims_copied = false;
            }
        }
    }

    // Write marker only once all core character meshes AND retargeted walk animations are verified on disk
    const bool has_meshes =
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "lili.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "sasha.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "milla.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "coach.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bobbyziltch.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "benny.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "matador.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "napoleon.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bv_raz.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "kidcoach.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "luchalibre_cobra.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "butcher.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "fredbonaparte_tshirt.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "luchalibre_tiger.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "luchalibre_dragon.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "luchalibre_eagle.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "edgarteglee.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "crispenwhitehead.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "becky.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "sheegor.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "jasper.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "phantom.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "denmother.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "rainbowsquirt.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "ultracoach.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "knifethrower.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "razdad_evil.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bunnydemon.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "burlycensor.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bvpainterbulldog.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "ww_heartyknight.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "milka.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "chops.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "elka.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bear.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "cougar.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bull.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "lungfish.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "megacensor.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "squirrel.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "salamander.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bvpaintercollie.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bvpainterdalmation.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "bvpainterstbernard.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "flamencodancer.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "censorlevel2.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "censorsuicide.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "pokeylope.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "milkman_andmilkcrate.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "dancera.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "dancerb.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "dancerd.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "dancere.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "lfcminizealot.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "lowrezlfcpoliceman.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "lowrezlfcwoman.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "lowrezlfctophat.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "hound.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "thistle.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "flower.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "puppies.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "harpie.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "birdie.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "ww_bucketofsnails.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "ww_carpenter.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "ww_militia.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "ww_soldier.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "walkingcannon.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "demon.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "as_rat.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "meatcircus_bunny.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "seagull.plb", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "characters" / "crow.plb", ec);
    const bool has_anims =
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "dogen" / "psycoop_wave.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "dogen" / "psycoop_follow.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "campkids" / "psycoop_wave.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "lili" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "lili" / "psycoop_jump.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "sasha" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "milla" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "coach" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "fred_bonaparte" / "fred_run.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "edgar_teglee" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "phantom" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "denmother" / "psycoop_walk.jan", ec) &&
        std::filesystem::is_regular_file(work_resource_dir / "anims" / "razdad" / "psycoop_walk.jan", ec);
    if (has_meshes && has_anims && anims_copied) {
        const std::string tag = "brain-tumbler-multiplayer-character-cache-v38\n";
        detail::write_file_bytes(marker, reinterpret_cast<const std::uint8_t*>(tag.data()), tag.size());
    }
    return stats;
}

} // namespace psycoop
