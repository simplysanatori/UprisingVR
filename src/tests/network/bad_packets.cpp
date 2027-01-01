// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>
#include <catch2/catch_test_macros.hpp>
#include "core/hle/service/nwm/nwm_uds.h"
#include "core/hle/service/nwm/uds_connection.h"
#include "core/hle/service/nwm/uds_data.h"
#include "enet/enet.h"
#include "network/network.h"
#include "network/packet.h"
#include "network/room.h"
#include "network/room_member.h"

using namespace Network;
using Type = WifiPacket::PacketType;

namespace {

WifiPacket Frame(Type type, std::vector<u8> data) {
    return {type, std::move(data), {}, {}, 11};
}

bool Until(const std::function<bool()>& done, int ms = 3000) {
    for (int i = 0; i < ms / 5 && !done(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

/// Somebody who speaks to a room without being this program.
struct Stranger {
    ENetHost* host = enet_host_create(nullptr, 1, NumChannels, 0, 0);
    ENetPeer* peer = nullptr;
    int heard = 0; ///< wireless packets
    bool refused = false;

    explicit Stranger(u16 port) {
        ENetAddress address{};
        enet_address_set_host(&address, "127.0.0.1");
        address.port = port;
        peer = enet_host_connect(host, &address, NumChannels, 0);
        ENetEvent event{};
        REQUIRE(enet_host_service(host, &event, 2000) > 0);
        REQUIRE(event.type == ENET_EVENT_TYPE_CONNECT);
    }
    ~Stranger() {
        enet_peer_disconnect_now(peer, 0);
        enet_host_destroy(host);
    }
    void Send(const std::vector<u8>& bytes) {
        enet_peer_send(peer, 0,
                       enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_RELIABLE));
        Listen(1);
    }
    void Send(const Packet& packet) {
        const auto* bytes = static_cast<const u8*>(packet.GetData());
        Send(std::vector<u8>(bytes, bytes + packet.GetDataSize()));
    }
    void Listen(int ms) {
        ENetEvent event{};
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        do {
            while (enet_host_service(host, &event, 1) > 0) {
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    heard += event.packet->dataLength > 0 && event.packet->data[0] == IdWifiPacket;
                    enet_packet_destroy(event.packet);
                }
            }
        } while (std::chrono::steady_clock::now() < end);
    }
};

Packet Wireless(const std::vector<u8>& data, u32 said) {
    Packet packet;
    packet << static_cast<u8>(IdWifiPacket) << static_cast<u8>(Type::Data) << static_cast<u8>(11);
    packet << MacAddress{1} << BroadcastMac << said;
    for (const u8 b : data) {
        packet << b;
    }
    return packet;
}

constexpr u16 kPort = 24991;

struct Rooms {
    Room room;
    RoomMember member;
    std::atomic<int> packets{0};
    RoomMember::CallbackHandle<WifiPacket> handle;

    Rooms() {
        REQUIRE(enet_initialize() == 0);
        REQUIRE(room.Create("Test Room", "", "127.0.0.1", kPort, "", 4, "Host", "", 0,
                            std::make_unique<VerifyUser::NullBackend>()));
        handle = member.BindOnWifiPacketReceived([this](const WifiPacket&) { ++packets; });
        member.Join("Host", "hash", "127.0.0.1", kPort);
        REQUIRE(Until([this] { return member.GetState() == RoomMember::State::Moderator; }));
    }
    ~Rooms() {
        member.Unbind(handle);
        if (member.IsConnected()) {
            member.Leave();
        }
        room.Destroy();
        enet_deinitialize();
    }
};

} // namespace

TEST_CASE("Rooms: a packet can't ask for more than it brought", "[rooms]") {
    Packet packet;
    packet << static_cast<u32>(0xFFFFFFFF) << static_cast<u8>(7);
    std::vector<u8> data;
    packet >> data;
    CHECK(data.empty());
    CHECK_FALSE(static_cast<bool>(packet));

    Packet words;
    words << std::vector<std::string>{"one", ""};
    std::vector<std::string> back;
    words >> back;
    CHECK(static_cast<bool>(words));
    CHECK(back == std::vector<std::string>{"one", ""});
}

TEST_CASE("Rooms: broken wireless frames are told from good ones", "[rooms]") {
    using namespace Service::NWM;
    const std::vector<u8> payload(100, 3);
    auto good = GenerateDataPayload(payload, 1, 2, 1, 0);
    CHECK(IsWellFormed(Frame(Type::Data, good)));
    for (std::size_t n = 0; n < good.size(); ++n) {
        INFO(n);
        CHECK_FALSE(IsWellFormed(Frame(Type::Data, {good.begin(), good.begin() + n})));
    }

    NodeList nodes(6);
    for (u16 i = 0; i < 3; ++i) {
        nodes[i].network_node_id = i + 1;
    }
    auto logoff = GenerateEAPoLLogoffFrame({}, 2, nodes, 6, 3);
    CHECK(IsWellFormed(Frame(Type::Data, logoff)));
    CHECK_FALSE(IsWellFormed(Frame(Type::Data, {logoff.begin(), logoff.end() - 1})));
    logoff[sizeof(LLCHeader) + offsetof(EAPoLLogoffPacket, max_nodes)] = 200;
    CHECK_FALSE(IsWellFormed(Frame(Type::Data, logoff)));
    nodes[4].network_node_id = 0x4000; // outside the list
    CHECK_FALSE(IsWellFormed(Frame(Type::Data, GenerateEAPoLLogoffFrame({}, 2, nodes, 6, 3))));

    const auto start = GenerateEAPoLStartFrame(1, ConnectionType::Client, nodes[0]);
    CHECK(IsWellFormed(Frame(Type::Data, start)));
    CHECK_FALSE(IsWellFormed(Frame(Type::Data, {start.begin(), start.begin() + 12})));

    CHECK(IsWellFormed(
        Frame(Type::Authentication, GenerateAuthenticationFrame(AuthenticationSeq::SEQ1))));
    CHECK_FALSE(IsWellFormed(Frame(Type::Authentication, {1, 2})));
    CHECK(IsWellFormed(Frame(Type::AssociationResponse,
                             GenerateAssocResponseFrame(AssocStatus::Successful, 1, 5))));
    CHECK_FALSE(IsWellFormed(Frame(Type::AssociationResponse, {})));
    CHECK(IsWellFormed(Frame(Type::Deauthentication, {})));
    CHECK_FALSE(IsWellFormed(Frame(static_cast<Type>(77), std::vector<u8>(900))));

    std::vector<u8> map(8 + 2 * 8);
    map[0] = 2;
    CHECK(IsWellFormed(Frame(Type::NodeMap, map)));
    map[0] = 3;
    CHECK_FALSE(IsWellFormed(Frame(Type::NodeMap, map)));
    std::fill_n(map.begin(), 8, u8{0xFF});
    CHECK_FALSE(IsWellFormed(Frame(Type::NodeMap, map)));
    CHECK_FALSE(IsWellFormed(Frame(Type::NodeMap, {1, 0, 0})));
}

TEST_CASE("Rooms: a stranger's packets do nothing", "[rooms]") {
    Rooms rooms;
    Stranger stranger(kPort);
    // Not in the room: nothing of his is passed on.
    stranger.Send(Wireless({1, 2, 3}, 3));
    // Packets that break off, or are nothing.
    for (u8 id = 0; id < 40; ++id) {
        stranger.Send({id});
        stranger.Send({id, 0, 0, 0, 200, 5});
        stranger.Send({id, 0xFF, 0xFF, 0xFF, 0xFF, 1, 2, 3, 4, 5, 6, 7, 8});
    }
    stranger.Send(std::vector<u8>{});
    stranger.Listen(100);
    CHECK(rooms.packets == 0);
    CHECK(rooms.room.GetRoomMemberList().size() == 1);
    CHECK(rooms.member.GetState() == RoomMember::State::Moderator);

    // He joins as anybody would, and once is enough.
    Packet join;
    join << static_cast<u8>(IdJoinRequest) << std::string{"Stranger"} << std::string{"other"};
    join << NoPreferredMac << network_version << std::string{} << std::string{};
    stranger.Send(join);
    stranger.Send(join);
    stranger.Listen(50);
    CHECK(rooms.room.GetRoomMemberList().size() == 2);
    stranger.Send(Wireless({1, 2, 3}, 3));
    CHECK(Until([&] { return rooms.packets == 1; }));
    // One that says more than it brings is passed on by the room and dropped by the player.
    stranger.Send(Wireless({1, 2, 3}, 0xFFFFFFF0));
    stranger.Send(Wireless({1}, 1));
    CHECK(Until([&] { return rooms.packets == 2; }));
    CHECK(rooms.member.IsConnected());
}

TEST_CASE("Rooms: what is sent goes out at once", "[rooms]") {
    Rooms rooms;
    Stranger stranger(kPort);
    Packet join;
    join << static_cast<u8>(IdJoinRequest) << std::string{"Stranger"} << std::string{"other"};
    join << NoPreferredMac << network_version << std::string{} << std::string{};
    stranger.Send(join);
    stranger.Listen(50);
    // From a thread of its own, as the console sends. It took 8 ms on average before.
    double sum = 0;
    for (int i = 0; i < 40; ++i) {
        stranger.Listen(7); // not in step with the member's loop
        const int before = stranger.heard;
        const auto t = std::chrono::steady_clock::now();
        rooms.member.SendWifiPacket({Type::Beacon, {1, 2, 3}, {}, BroadcastMac, 11});
        for (int k = 0; k < 100 && stranger.heard == before; ++k) {
            stranger.Listen(0);
        }
        sum +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    }
    INFO(sum / 40);
    CHECK(stranger.peer->packetThrottleDeceleration == 0); // the room has told him
    CHECK(stranger.heard == 40);
    CHECK(sum / 40 < 4.0);
}

TEST_CASE("Rooms: joining works after a room's answer came too late", "[rooms]") {
    REQUIRE(enet_initialize() == 0);
    ENetAddress address{ENET_HOST_ANY, kPort + 1};
    ENetHost* const room = enet_host_create(&address, 4, NumChannels, 0, 0);
    REQUIRE(room);
    std::atomic<bool> answers{false}, end{false};
    std::atomic<int> came{0};
    std::thread thread([&] {
        while (!end) {
            ENetEvent event{};
            if (answers && enet_host_service(room, &event, 5) > 0) {
                came += event.type == ENET_EVENT_TYPE_CONNECT;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    {
        RoomMember member;
        member.Join("Friend", "other", "127.0.0.1", kPort + 1);
        CHECK(member.GetState() == RoomMember::State::Idle);
        answers = true; // to the first try, which nobody waits for any more
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        member.Join("Friend", "other", "127.0.0.1", kPort + 1);
        CHECK(member.GetState() == RoomMember::State::Joining);
        CHECK(Until([&] { return came == 1; }));
        member.Leave();
    }
    end = true;
    thread.join();
    enet_host_destroy(room);
    enet_deinitialize();
}
