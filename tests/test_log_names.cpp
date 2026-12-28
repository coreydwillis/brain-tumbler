// Names, chat and room codes stay out of the log
#include "core/log_names.h"

#include <cassert>
#include <iostream>

int main() {
    using psycoop::LogNames;

    LogNames names;
    assert(names.clean("[multiplayer] Corey joined the game!") == "[multiplayer] Corey joined the game!");
    names.add_player("Corey");
    names.add_player("Raz");
    names.add_player("Raz the Great");
    names.add_player("Corey");
    names.add_player("");
    names.add_player("Player 2");   // the name of someone who didn't pick one
    names.add_player("Host");
    names.add_room("MY-ROOM_1");

    // The same number each time, in any case, and the longest name
    assert(names.clean("[multiplayer] Corey joined the game!") == "[multiplayer] Player 1 joined the game!");
    assert(names.clean("[multiplayer] Banned corey (3)") == "[multiplayer] Banned Player 1 (3)");
    assert(names.clean("[multiplayer] Warped to Raz the Great's Team Checkpoint!") == "[multiplayer] Warped to Player 3's Team Checkpoint!");
    assert(names.clean("[multiplayer] Raz tagged Corey.") == "[multiplayer] Player 2 tagged Player 1.");
    assert(names.clean("[multiplayer] Player 2 and Host") == "[multiplayer] Player 2 and Host");
    assert(names.clean("[mod] hello Corey") == "[mod] hello Player 1");

    // Only whole words
    names.add_player("a");
    assert(names.clean("[multiplayer] Loading a level") == "[multiplayer] Loading Player 4 level");
    assert(names.clean("[multiplayer] Coreys razor") == "[multiplayer] Coreys razor");

    // Names in other letters, and with signs at the ends
    names.add_player("Žofie");
    names.add_player("[x]");
    assert(names.clean("[multiplayer] Žofie left") == "[multiplayer] Player 5 left");
    assert(names.clean("[multiplayer] Arrived beside [x]!") == "[multiplayer] Arrived beside Player 6!");

    assert(names.clean("[multiplayer] Connecting to PsyNet 2 room MY-ROOM_1") == "[multiplayer] Connecting to PsyNet 2 room (room code)");

    // A name that looks like the start of our own lines doesn't change that start
    names.add_player("multiplayer");
    assert(names.clean("[multiplayer] Hosting") == "[multiplayer] Hosting");

    names.add_player("Player 5551234567");
    assert(names.clean("[multiplayer] Player 5551234567 left") == "[multiplayer] Player 8 left");

    // Chat
    assert(names.clean("[Corey] my number is 555") == "[Player 1] (left out)");
    assert(names.clean("[corey] my number is 555") == "[Player 1] (left out)");
    assert(names.clean("[Host] my number is 555") == "[Host] (left out)");
    assert(names.clean("[Player 2] my number is 555") == "[Player 2] (left out)");
    assert(names.clean("[Raz the Great] hi") == "[Player 3] (left out)");
    assert(names.clean("[[x]] hi") == "[Player 6] (left out)");
    assert(names.clean("[Whisper to Raz] secret") == "[Whisper] (left out)");
    assert(names.clean("[Whisper from Raz] secret") == "[Whisper] (left out)");
    assert(names.clean("[server] > /w Raz secret") == "[server] (left out)");

    // The first names still go after many others came
    for (int i = 0; i < 2000; ++i) names.add_player("filler" + std::to_string(i));
    names.add_player("Lili");
    assert(names.clean("[multiplayer] Lili left").find("Lili") == std::string::npos);
    assert(names.clean("[multiplayer] Corey left") == "[multiplayer] Player 1 left");

    // Someone who fills the list with names doesn't get it to grow without end, and no name gets in the log then
    for (int i = 2000; i < 6000; ++i) names.add_player("filler" + std::to_string(i));
    names.add_player("Milla");
    assert(names.clean("[multiplayer] Milla left").find("Milla") == std::string::npos);
    assert(names.clean("[multiplayer] Corey left").find("Corey") == std::string::npos);

    std::cout << "[OK] test_log_names\n";
}
