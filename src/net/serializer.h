#pragma once

#include "net/packet.h"
#include "sync/entity_sync.h"
#include "sync/sync_table.h"
#include "sync/sync_types.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace psycoop {

class PacketWriter {
public:
    void write_u8(std::uint8_t v) { buf_.push_back(v); }

    void write_u16(std::uint16_t v) {
        buf_.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        buf_.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    }

    void write_u32(std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            buf_.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
        }
    }

    void write_u64(std::uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            buf_.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
        }
    }

    void write_i64(std::int64_t v) { write_u64(static_cast<std::uint64_t>(v)); }

    void write_f32(float v) {
        std::uint32_t bits = 0;
        static_assert(sizeof(float) == sizeof(std::uint32_t));
        std::memcpy(&bits, &v, sizeof(bits));
        write_u32(bits);
    }

    void write_f64(double v) {
        std::uint64_t bits = 0;
        static_assert(sizeof(double) == sizeof(std::uint64_t));
        std::memcpy(&bits, &v, sizeof(bits));
        write_u64(bits);
    }

    void write_bool(bool v) { write_u8(v ? 1u : 0u); }

    void write_string(const std::string& s) {
        const std::uint16_t len = static_cast<std::uint16_t>(s.size() > 1024 ? 1024 : s.size());
        write_u16(len);
        buf_.insert(buf_.end(), s.begin(), s.begin() + len);
    }

    void write_vec3(const Vec3& v) {
        write_f32(v.x);
        write_f32(v.y);
        write_f32(v.z);
    }

    void write_header(const PacketHeader& h) {
        write_u16(h.magic);
        write_u8(h.protocol_version);
        write_u8(static_cast<std::uint8_t>(h.type));
        write_u8(h.sender_global_index);
        write_u16(h.payload_size);
    }

    void write_player_state(const PlayerState& s) {
        write_vec3(s.position);
        write_vec3(s.velocity);
        write_vec3(s.rotation_deg);
        write_u32(s.anim_id);
        write_f32(s.anim_frame);
        write_string(s.anim_name);
        write_u32(s.active_psi_power);
        write_u16(s.health);
        write_u16(s.max_health);
        write_u16(static_cast<std::uint16_t>(s.character));
        write_bool(s.in_cutscene);
    }

    void write_saved(const SavedProgression& p) {
        write_u32(p.unlocked_powers);
        write_u16(p.psi_rank);
        write_u16(p.arrowheads);
        write_u16(p.psi_cards);
        write_u16(p.psi_cores);
        write_u16(p.cobwebs);
        write_u32(p.unlocked_minds_mask);
        write_u32(p.collected_brains_mask);
        write_u32(p.scavenger_items_mask);
    }

    void write_entity_state(const EntityState& e) {
        write_u32(e.entity_id);
        write_string(e.level_code);
        write_vec3(e.position);
        write_vec3(e.rotation_deg);
        write_u16(e.health);
        write_u32(e.flags);
        write_u32(e.revision);
        write_string(e.entity_name);
    }

    void write_npc_sync_entry(const NpcSyncEntry& n) {
        write_string(n.entity_name);
        write_vec3(n.position);
        write_f32(n.yaw);
        write_string(n.anim_name);
    }

    void write_sync_change(const SyncChange& c) {
        write_string(c.key);
        write_u64(c.revision);
        write_u8(static_cast<std::uint8_t>(c.value.index()));
        if (std::holds_alternative<bool>(c.value)) {
            write_bool(std::get<bool>(c.value));
        } else if (std::holds_alternative<std::int64_t>(c.value)) {
            write_i64(std::get<std::int64_t>(c.value));
        } else if (std::holds_alternative<double>(c.value)) {
            write_f64(std::get<double>(c.value));
        } else if (std::holds_alternative<std::string>(c.value)) {
            write_string(std::get<std::string>(c.value));
        }
    }

    // Finalizes payload_size in header (bytes 5..6)
    void finalize_header() {
        if (buf_.size() < 7) {
            return;
        }
        const std::size_t raw_payload = buf_.size() - 7;
        const std::uint16_t payload = (raw_payload > 65535u) ? 65535u : static_cast<std::uint16_t>(raw_payload);
        buf_[5] = static_cast<std::uint8_t>(payload & 0xFFu);
        buf_[6] = static_cast<std::uint8_t>((payload >> 8) & 0xFFu);
    }

    const std::vector<std::uint8_t>& bytes() const { return buf_; }

private:
    std::vector<std::uint8_t> buf_;
};

class PacketReader {
public:
    PacketReader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}

    bool ok() const { return ok_; }
    std::size_t remaining() const { return ok_ && pos_ <= size_ ? (size_ - pos_) : 0; }

    std::uint8_t read_u8() {
        if (!ensure(1)) return 0;
        return data_[pos_++];
    }

    std::uint16_t read_u16() {
        if (!ensure(2)) return 0;
        std::uint16_t v = static_cast<std::uint16_t>(data_[pos_]) |
                          (static_cast<std::uint16_t>(data_[pos_ + 1]) << 8);
        pos_ += 2;
        return v;
    }

    std::uint32_t read_u32() {
        if (!ensure(4)) return 0;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v |= static_cast<std::uint32_t>(data_[pos_ + i]) << (i * 8);
        }
        pos_ += 4;
        return v;
    }

    std::uint64_t read_u64() {
        if (!ensure(8)) return 0;
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            v |= static_cast<std::uint64_t>(data_[pos_ + i]) << (i * 8);
        }
        pos_ += 8;
        return v;
    }

    std::int64_t read_i64() { return static_cast<std::int64_t>(read_u64()); }

    float read_f32() {
        std::uint32_t bits = read_u32();
        float v = 0.0f;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }

    double read_f64() {
        std::uint64_t bits = read_u64();
        double v = 0.0;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }

    bool read_bool() { return read_u8() != 0; }

    std::string read_string() {
        const std::uint16_t len = read_u16();
        if (!ok_ || len > 1024 || !ensure(len)) {
            ok_ = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(data_ + pos_), len);
        pos_ += len;
        return s;
    }

    Vec3 read_vec3() {
        Vec3 v;
        v.x = read_f32();
        v.y = read_f32();
        v.z = read_f32();
        return v;
    }

    PacketHeader read_header() {
        PacketHeader h;
        h.magic = read_u16();
        h.protocol_version = read_u8();
        h.type = static_cast<PacketType>(read_u8());
        h.sender_global_index = read_u8();
        h.payload_size = read_u16();
        if (h.magic != 0x5043 || h.protocol_version != kProtocolVersion || h.payload_size > remaining()) {
            ok_ = false;
        } else {
            size_ = pos_ + h.payload_size;
        }
        return h;
    }

    PlayerState read_player_state() {
        PlayerState s;
        s.position = read_vec3();
        s.velocity = read_vec3();
        s.rotation_deg = read_vec3();
        s.anim_id = read_u32();
        s.anim_frame = read_f32();
        s.anim_name = read_string();
        s.active_psi_power = read_u32();
        s.health = read_u16();
        s.max_health = read_u16();
        s.character = static_cast<CharacterId>(read_u16());
        s.in_cutscene = read_bool();
        return s;
    }

    SavedProgression read_saved() {
        SavedProgression p;
        p.unlocked_powers = read_u32();
        p.psi_rank = read_u16();
        p.arrowheads = read_u16();
        p.psi_cards = read_u16();
        p.psi_cores = read_u16();
        p.cobwebs = read_u16();
        p.unlocked_minds_mask = read_u32();
        p.collected_brains_mask = read_u32();
        p.scavenger_items_mask = read_u32();
        return p;
    }

    EntityState read_entity_state() {
        EntityState e;
        e.entity_id = read_u32();
        e.level_code = read_string();
        e.position = read_vec3();
        e.rotation_deg = read_vec3();
        e.health = read_u16();
        e.flags = read_u32();
        e.revision = read_u32();
        if (remaining() >= 2) {
            e.entity_name = read_string();
        }
        return e;
    }

    NpcSyncEntry read_npc_sync_entry() {
        NpcSyncEntry n;
        n.entity_name = read_string();
        n.position = read_vec3();
        n.yaw = read_f32();
        n.anim_name = read_string();
        return n;
    }

    SyncChange read_sync_change() {
        SyncChange c;
        c.key = read_string();
        c.revision = read_u64();
        const std::uint8_t variant_idx = read_u8();
        switch (variant_idx) {
            case 0: c.value = std::monostate{}; break;
            case 1: c.value = read_bool(); break;
            case 2: c.value = read_i64(); break;
            case 3: c.value = read_f64(); break;
            case 4: c.value = read_string(); break;
            default: ok_ = false; break;
        }
        return c;
    }

private:
    bool ensure(std::size_t n) {
        if (!ok_ || pos_ + n > size_) {
            ok_ = false;
            return false;
        }
        return true;
    }

    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace psycoop
