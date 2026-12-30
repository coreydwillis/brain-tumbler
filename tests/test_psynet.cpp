#include "net/packet.h"
#include "net/psynet.h"
#include "net/relay_server.h"
#include <array>
#include <cstdio>
#include <thread>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed: %s\n", #x); return 1; } } while (0)

int main(int argc, char**) {
    using namespace std::chrono_literals;
    const bool relay_only = argc > 1;
    RelayServer relay;
    REQUIRE(relay.start(0));
    Endpoint ep{"127.0.0.1",relay.local_port()};
    UdpTransport sockets[3];
    PsyNet links[3];
    for (auto& socket:sockets) REQUIRE(socket.bind(0));
    const std::string registration = "PSYRELAY1|REGISTER3|TEST|1|16|coop|CAMA|Raz|1|0|My camp|" + std::string(psycoop::kGameId) + "|" + std::to_string(psycoop::kProtocolVersion);
    REQUIRE(sockets[0].send_to(ep,{registration.begin(),registration.end()}));
    REQUIRE(links[0].start(sockets[0],ep,"TEST",true));
    std::this_thread::sleep_for(10ms);
    relay.poll_once();
    UdpTransport browser;
    REQUIRE(browser.bind(0));
    auto list = [&](const std::string& cmd) {
        browser.send_to(ep,{cmd.begin(),cmd.end()});
        for (int i=0;i<100;i++) {
            relay.poll_once();
            ReceivedDatagram reply;
            if (browser.poll_receive(reply)) return std::string(reply.payload.begin(),reply.payload.end());
            std::this_thread::sleep_for(1ms);
        }
        return std::string{};
    };
    const std::string challenge = list("PSYRELAY1|LIST3|" + std::string(psycoop::kGameId));
    const std::string prefix = "PSYRELAY1|LIST_CHALLENGE|";
    REQUIRE(challenge.starts_with(prefix));
    REQUIRE(list("PSYRELAY1|LIST3|" + std::string(psycoop::kGameId) + "|" + challenge.substr(prefix.size()))
            .starts_with("PSYRELAY1|LOBBY|TEST|0.0.0.0|27777|"));
    {
        ReceivedDatagram list_end;
        bool got_end = false;
        for (int i=0;i<100 && !got_end;i++) {
            relay.poll_once();
            if (browser.poll_receive(list_end)) got_end = true;
            else std::this_thread::sleep_for(1ms);
        }
        REQUIRE(got_end && std::string(list_end.payload.begin(),list_end.payload.end())=="PSYRELAY1|LIST_END|1");
    }
    // Player 1 joins with the host's fingerprint from an invite; player 2 joins by code alone.
    const std::string host_fp = links[0].fingerprint();
    REQUIRE(host_fp.size()==16);
    REQUIRE(links[1].start(sockets[1],ep,"TEST",false,host_fp));
    REQUIRE(links[2].start(sockets[2],ep,"TEST",false));

    const auto receive = [](UdpTransport& socket, PsyNet& link, ReceivedDatagram& d) {
        while (socket.poll_receive(d)) {
            const std::string text(d.payload.begin(), d.payload.end());
            const std::string prefix = "PSYRELAY1|LIST_CHALLENGE|";
            if (text.rfind(prefix, 0) == 0) {
                link.set_join_token(text.substr(prefix.size()));
                link.request();
                continue;
            }
            return true;
        }
        return false;
    };
    bool sent[3]{}, received[3]{};
    Endpoint remote[3];
    int deliveries = 0;
    auto pump = [&]() {
        relay.poll_once();
        for (int i=0;i<3;++i) {
            ReceivedDatagram d;
            while (receive(sockets[i], links[i], d)) {
                if (d.payload.size()>22 && d.payload[4]=='D') {
                    auto corrupt = d.payload;
                    corrupt.back() ^= 1;
                    links[i].input(corrupt);
                }
                links[i].input(d.payload);
                links[i].input(d.payload); // duplicate must not deliver twice
            }
            links[i].tick();
        }
        std::this_thread::sleep_for(5ms);
    };
    for (int tick=0;tick<1200;++tick) {
        pump();
        for (int i=1;i<=2;++i) {
            auto peer = links[i].host_address();
            if (peer.port && !sent[i]) {
                links[i].send(peer,{uint8_t(i)});
                sent[i]=true;
            }
        }
        ReceivedDatagram d;
        while (links[0].poll(d)) {
            REQUIRE(d.payload.size()==1 && (d.payload[0]==1 || d.payload[0]==2));
            ++deliveries;
            remote[d.payload[0]]=d.from;
            links[0].send(d.from,d.payload);
            links[0].accept(d.from);
        }
        for (int i=1;i<=2;++i) while (links[i].poll(d)) {
            REQUIRE(!received[i] && d.payload.size()==1 && d.payload[0]==i);
            links[i].accept(d.from);
            received[i]=true;
        }
        if (received[1] && received[2] && (relay_only ||
            (links[1].using_ice() && links[2].using_ice() && links[0].using_ice()))) break;
    }
    REQUIRE(deliveries==2 && received[1] && received[2]);
    REQUIRE(!(remote[1]==remote[2]));
    REQUIRE(links[1].host_verified() && !links[1].pin_mismatch());
    REQUIRE(!links[2].host_verified() && links[2].fingerprint()==host_fp);
    {
        // A pin that doesn't match the host's key is refused, and no link forms.
        UdpTransport other_socket;
        PsyNet other;
        REQUIRE(other_socket.bind(0));
        REQUIRE(other.start(other_socket,ep,"TEST",false,"2222-2222-2222-2222"));
        for (int i=0;i<100 && !other.pin_mismatch();++i) {
            pump();
            ReceivedDatagram d;
            while (receive(other_socket, other, d)) other.input(d.payload);
            other.tick();
            if (i % 10 == 9) other.request();
        }
        REQUIRE(other.pin_mismatch() && !other.host_address().port && !other.host_verified());
    }
    for (auto& link:links) REQUIRE(link.using_ice()!=relay_only);
    if (!relay_only) relay.stop();
    REQUIRE(links[1].send(links[1].host_address(),{41},false)==(relay_only ? PsyNet::Sent::Held : PsyNet::Sent::Direct));
    if (!relay_only) {
        ReceivedDatagram direct;
        for (int i=0;i<100 && !links[0].poll(direct);++i) pump();
        REQUIRE(direct.payload.size()==1 && direct.payload[0]==41);
    }
    links[1].send(links[1].host_address(),{42});
    ReceivedDatagram result;
    for (int i=0;i<100 && !links[0].poll(result);++i) pump();
    REQUIRE(result.from==remote[1] && result.payload==std::vector<uint8_t>{42});
}
