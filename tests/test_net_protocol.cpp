#include "net/serializer.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace psycoop;

    // 1. Round-trip PlayerState snapshot
    PlayerState expected{};
    expected.position = Vec3{123.5f, -45.25f, 999.75f};
    expected.velocity = Vec3{1.0f, 2.0f, -3.5f};
    expected.rotation_deg = Vec3{0.0f, 180.0f, 15.0f};
    expected.anim_id = 42;
    expected.anim_frame = 12.75f;
    expected.active_psi_power = kPsiLevitation | kPsiPyrokinesis;
    expected.health = 85;
    expected.max_health = 100;
    expected.character = CharacterId::SashaNein;
    expected.in_cutscene = true;

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::PlayerSnapshot, 3, 0});
    w.write_player_state(expected);
    w.finalize_header();

    PacketReader r(w.bytes().data(), w.bytes().size());
    PacketHeader hdr = r.read_header();
    PlayerState actual = r.read_player_state();

    assert(r.ok());
    assert(r.remaining() == 0);
    assert(hdr.type == PacketType::PlayerSnapshot);
    assert(hdr.sender_global_index == 3);
    assert(std::fabs(actual.position.x - expected.position.x) < 1e-4f);
    assert(std::fabs(actual.position.y - expected.position.y) < 1e-4f);
    assert(std::fabs(actual.position.z - expected.position.z) < 1e-4f);
    assert(actual.anim_id == 42);
    assert(actual.active_psi_power == (kPsiLevitation | kPsiPyrokinesis));
    assert(actual.character == CharacterId::SashaNein);
    assert(actual.in_cutscene);

    // 2. Round-trip SyncChange + SavedProgression
    SyncChange expected_change{"round_state", std::string("HIDING"), 7};
    SavedProgression expected_saved{kPsiLevitation | kPsiTelekinesis, 25, 450, 0x0Fu};

    PacketWriter w2;
    w2.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::SyncTableDelta, 0, 0});
    w2.write_sync_change(expected_change);
    w2.write_saved(expected_saved);
    w2.finalize_header();

    PacketReader r2(w2.bytes().data(), w2.bytes().size());
    PacketHeader hdr2 = r2.read_header();
    SyncChange actual_change = r2.read_sync_change();
    SavedProgression actual_saved = r2.read_saved();

    assert(r2.ok());
    assert(hdr2.type == PacketType::SyncTableDelta);
    assert(actual_change.key == "round_state");
    assert(actual_change.revision == 7);
    assert(std::get<std::string>(actual_change.value) == "HIDING");
    assert(actual_saved.unlocked_powers == expected_saved.unlocked_powers);
    assert(actual_saved.psi_rank == 25);
    assert(actual_saved.arrowheads == 450);

    std::cout << "All test_net_protocol assertions passed!\n";
    return 0;
}
