// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Room codes, and opening a port on a router that is made up here, on 127.0.0.1. No test asks a
// real one.

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QUdpSocket>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "network/network.h"
#include "network/verify_user.h"
#include "uprising_vr/rooms/room_code.h"
#include "uprising_vr/rooms/router.h"
#include "uprising_vr/rooms/router_words.h"
#include "uprising_vr/rooms/session.h"

using namespace UprisingVr::Rooms;

namespace {

constexpr uint32_t kHome = 0x7F000001;    // 127.0.0.1
constexpr uint32_t kOutside = 0xCB007107; // 203.0.113.7, an address only for examples

bool Until(const std::function<bool()>& done, int ms = 9000) {
    for (int i = 0; i < ms / 10 && !done(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return done();
}

struct Router {
    // How it is
    bool pcp = false, pmp = false, upnp = false;
    int refuses = 0; ///< PCP's or NAT-PMP's number for its no
    uint32_t outside = kOutside;
    bool only_for_good = false; ///< UPnP: no end to it
    std::string taken_by;       ///< UPnP: 24872 is another device's
    bool chunked = false;
    std::string instead; ///< UPnP: sent for everything asked by HTTP
    int loses = 0;       ///< the first answers don't arrive

    // What it was told
    std::mutex mutex;
    std::map<int, std::string> open; ///< outside port, whose
    int renewed = 0;
    std::vector<uint32_t> times;

    std::atomic<bool> end{false};
    std::atomic<int> udp{0}, call{0}, http{0};
    std::unique_ptr<QThread> thread;

    void Start() {
        thread.reset(QThread::create([this] { Run(); }));
        thread->start();
        REQUIRE(Until([this] { return udp && call && http; }));
    }
    ~Router() {
        end = true;
        if (thread) {
            thread->wait();
        }
    }
    Neighbours Where() const {
        return {kHome, kHome, static_cast<uint16_t>(udp), kHome, static_cast<uint16_t>(call)};
    }
    std::size_t Open() {
        std::lock_guard lock(mutex);
        return open.size();
    }
    void Set(int port, uint32_t seconds, const std::string& whose) {
        std::lock_guard lock(mutex);
        renewed += static_cast<int>(open.count(port));
        open[port] = whose;
        times.push_back(seconds);
    }
    void Forget(int port) {
        std::lock_guard lock(mutex);
        open.erase(port);
    }

    static void Put(QByteArray& to, uint32_t v, int bytes) {
        for (int i = bytes - 1; i >= 0; --i) {
            to.append(static_cast<char>(v >> (8 * i)));
        }
    }
    static uint32_t Get(const QByteArray& from, int at, int bytes) {
        uint32_t v = 0;
        for (int i = 0; i < bytes; ++i) {
            v = (v << 8) | static_cast<uint8_t>(from[at + i]);
        }
        return v;
    }

    QByteArray AnswerUdp(const QByteArray& q) {
        QByteArray a;
        if (q.size() == 60 && q[0] == 2) {
            if (!pcp) { // as RFC 6886 wants it from an older one
                Put(a, 0x00800001, 4);
                Put(a, 5, 4);
                return pmp ? a : QByteArray{};
            }
            const auto inside = static_cast<int>(Get(q, 40, 2));
            const uint32_t seconds = Get(q, 4, 4);
            Put(a, 0x02810000u | static_cast<uint32_t>(refuses), 4);
            Put(a, seconds, 4);
            a += QByteArray(16, 0);
            a += q.mid(24, 16);
            Put(a, static_cast<uint32_t>(inside), 2);
            Put(a, static_cast<uint32_t>(inside + 100), 2);
            a += QByteArray(10, 0) + QByteArray(2, '\xFF');
            Put(a, outside, 4);
            if (!refuses) {
                seconds ? Set(inside + 100, seconds, "pcp") : Forget(inside + 100);
            }
            return a;
        }
        if (!pmp || q.size() < 2 || q[0] != 0) {
            return a;
        }
        if (q[1] == 0) {
            Put(a, 0x00800000, 4);
            Put(a, 5, 4);
            Put(a, outside, 4);
        } else if (q.size() == 12 && q[1] == 1) {
            const auto inside = static_cast<int>(Get(q, 4, 2));
            const uint32_t seconds = Get(q, 8, 4);
            Put(a, 0x00810000u | static_cast<uint32_t>(refuses), 4);
            Put(a, 5, 4);
            Put(a, static_cast<uint32_t>(inside), 2);
            Put(a, static_cast<uint32_t>(inside), 2);
            Put(a, seconds, 4);
            if (!refuses) {
                seconds ? Set(inside, seconds, "pmp") : Forget(inside);
            }
        }
        return a;
    }

    std::string AnswerHttp(const std::string& q) {
        if (!instead.empty()) {
            return instead;
        }
        int code = 200;
        std::string body;
        const auto arg = [&q](const char* name) { return Words::Tag(q, name).value_or(""); };
        const auto no = [&](int number) {
            code = 500;
            body = "<s:Fault><detail><UPnPError><errorCode>" + std::to_string(number) +
                   "</errorCode></UPnPError></detail></s:Fault>";
        };
        if (q.starts_with("GET /rootDesc.xml ")) {
            body = "<root><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:"
                   "Layer3Forwarding:1</serviceType><controlURL>/no</controlURL></service>"
                   "<service>\n<serviceType>urn:schemas-upnp-org:service:WANIPConnection:1"
                   "</serviceType><controlURL>ctl/IPConn?a=1&amp;b=2</controlURL></service>"
                   "</serviceList></device></root>";
        } else if (!q.starts_with("POST /ctl/IPConn?a=1&b=2 ")) {
            code = 404;
        } else if (q.find("#GetExternalIPAddress\"") != std::string::npos) {
            body = "<u:R><NewExternalIPAddress>" + AddressText(outside) +
                   "</NewExternalIPAddress></u:R>";
        } else if (q.find("#GetSpecificPortMappingEntry\"") != std::string::npos) {
            if (arg("NewExternalPort") == "24872" && !taken_by.empty()) {
                body = "<NewInternalClient>" + taken_by + "</NewInternalClient>";
            } else {
                no(714);
            }
        } else if (q.find("#AddPortMapping\"") != std::string::npos) {
            const int seconds = std::stoi(arg("NewLeaseDuration"));
            if (only_for_good && seconds) {
                no(725);
            } else if (arg("NewProtocol") != "UDP" || arg("NewInternalPort") != "24872") {
                no(402);
            } else {
                Set(std::stoi(arg("NewExternalPort")), static_cast<uint32_t>(seconds),
                    arg("NewInternalClient"));
                body = "<ok/>";
            }
        } else if (q.find("#DeletePortMapping\"") != std::string::npos) {
            Forget(std::stoi(arg("NewExternalPort")));
            body = "<ok/>";
        }
        std::string head = "HTTP/1.1 " + std::to_string(code) + " So\r\n";
        if (chunked) {
            char size[16];
            std::snprintf(size, sizeof(size), "%zx", body.size());
            return head + "Transfer-Encoding: chunked\r\n\r\n" + size + "\r\n" + body +
                   "\r\n0\r\n\r\n";
        }
        return head + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    }

    void Run() {
        const QHostAddress home{kHome};
        QUdpSocket port, ear;
        QTcpServer web;
        port.bind(home, 0);
        ear.bind(home, 0);
        web.listen(home, 0);
        udp = port.localPort();
        call = ear.localPort();
        http = web.serverPort();
        const auto each = [this](QUdpSocket& s, const auto& answer) {
            s.waitForReadyRead(5);
            while (s.hasPendingDatagrams()) {
                QByteArray q(2048, 0);
                QHostAddress from;
                quint16 back = 0;
                q.resize(s.readDatagram(q.data(), q.size(), &from, &back));
                const QByteArray a = answer(q);
                if (!a.isEmpty() && loses-- <= 0) {
                    s.writeDatagram(a, from, back);
                }
            }
        };
        while (!end) {
            each(port, [this](const QByteArray& q) { return AnswerUdp(q); });
            each(ear, [this](const QByteArray& q) {
                if (!upnp || !q.startsWith("M-SEARCH")) {
                    return QByteArray{};
                }
                return QByteArray{"HTTP/1.1 200 OK\r\nST: x\r\nLocation: http://127.0.0.1:"} +
                       QByteArray::number(http.load()) + "/rootDesc.xml\r\n\r\n";
            });
            if (web.waitForNewConnection(5)) {
                const std::unique_ptr<QTcpSocket> s{web.nextPendingConnection()};
                std::string q;
                for (int i = 0; i < 100; ++i) {
                    s->waitForReadyRead(10);
                    q += s->readAll().toStdString();
                    int code = 0;
                    const auto head = q.find("\r\n\r\n");
                    if (head != std::string::npos &&
                        (q.starts_with("GET") || q.find("</s:Envelope>") != std::string::npos)) {
                        break;
                    }
                    (void)code;
                }
                const std::string a = AnswerHttp(q);
                s->write(a.data(), static_cast<qint64>(a.size()));
                s->waitForBytesWritten(200);
                s->disconnectFromHost();
            }
        }
    }
};

PortAnswer Ask(RouterPort& port, const Neighbours& where) {
    port.Open(kRoomPort, where);
    REQUIRE(Until([&port] { return port.Get().state != PortState::Asking; }));
    return port.Get();
}

} // namespace

TEST_CASE("Rooms: a code there and back", "[rooms]") {
    CHECK(MakeCode({0x01020304, kRoomPort}).size() == 9);
    CHECK(MakeCode({0x01020304, 5000}).size() == 14);
    std::mt19937 random{5};
    for (int i = 0; i < 4000; ++i) {
        const Endpoint room{(random() % 0xDFFFFFFF) + 1,
                            i % 2 ? kRoomPort : uint16_t(random() % 65535 + 1)};
        const std::string code = MakeCode(room);
        REQUIRE(ReadCode(code) == room);
        // One wrong letter, and two neighbours swapped.
        for (std::size_t k = 0; k < code.size(); ++k) {
            if (code[k] == '-') {
                continue;
            }
            std::string wrong = code;
            wrong[k] = code[k] == '7' ? 'K' : '7';
            REQUIRE_FALSE(ReadCode(wrong));
            const std::size_t next = k + 1 < code.size() && code[k + 1] == '-' ? k + 2 : k + 1;
            if (next < code.size() && code[next] != code[k]) {
                wrong = code;
                std::swap(wrong[k], wrong[next]);
                REQUIRE_FALSE(ReadCode(wrong));
            }
        }
    }
}

TEST_CASE("Rooms: a code as somebody types it", "[rooms]") {
    const Endpoint room{0xCB007107, kRoomPort};
    const std::string code = MakeCode(room);
    std::string typed;
    for (const char c : code) {
        typed += c == '-' ? std::string{" "} : std::string{static_cast<char>(std::tolower(c))};
    }
    CHECK(ReadCode(typed) == room);
    std::string letters = code; // as it's read out
    std::ranges::replace(letters, '0', 'O');
    std::ranges::replace(letters, '1', 'l');
    CHECK(ReadCode(" " + letters + "\n") == room);
    for (const char* no :
         {"", "K7MX", "192.168.1.20", "U7MX-4Q2P", "K7MX-4Q2P-K7MX-4Q2P", "\xC3\xA9"}) {
        CHECK_FALSE(ReadCode(no));
    }
    CHECK(LooksLikeCode("K7MX-4Q2P"));
    CHECK_FALSE(LooksLikeCode("192.168.1.20"));
    CHECK_FALSE(LooksLikeCode("fe80::1"));
    CHECK_FALSE(LooksLikeCode("room.example.org"));
}

TEST_CASE("Rooms: addresses nobody outside can reach", "[rooms]") {
    for (const char* a : {"10.0.0.1", "192.168.1.5", "172.16.0.1", "172.31.255.255", "100.64.0.1",
                          "100.127.255.255", "169.254.1.1", "127.0.0.1", "0.0.0.0", "192.0.0.4",
                          "224.0.0.1", "255.255.255.255"}) {
        INFO(a);
        CHECK(IsShared(ReadAddress(a).value()));
    }
    for (const char* a : {"203.0.113.7", "172.32.0.1", "100.63.255.255", "100.128.0.0", "11.0.0.1",
                          "192.0.1.1", "192.169.0.1", "223.255.255.255"}) {
        INFO(a);
        CHECK_FALSE(IsShared(ReadAddress(a).value()));
        CHECK(AddressText(*ReadAddress(a)) == a);
    }
    for (const char* a : {"", "1.2.3", "1.2.3.4.5", "1.2.3.256", "a.b.c.d", "1..2.3", "1.2.3.4 "}) {
        CHECK_FALSE(ReadAddress(a));
    }
}

TEST_CASE("Router: PCP opens, keeps and gives back", "[rooms]") {
    Router router;
    router.pcp = true;
    router.loses = 1; // asked again
    router.Start();
    RouterPort port;
    port.lease = 1;
    const PortAnswer answer = Ask(port, router.Where());
    CHECK(answer.state == PortState::Open);
    CHECK(answer.room == Endpoint{kOutside, kRoomPort + 100}); // the port it chose
    CHECK(Until([&router] {
        std::lock_guard l(router.mutex);
        return router.renewed >= 2;
    }));
    CHECK(router.Open() == 1);
    port.Close(3000);
    CHECK(router.Open() == 0);
    CHECK(port.Get().state == PortState::Off);
}

TEST_CASE("Router: NAT-PMP where PCP isn't known", "[rooms]") {
    Router router;
    router.pmp = true;
    router.Start();
    RouterPort port;
    const PortAnswer answer = Ask(port, router.Where());
    CHECK(answer.state == PortState::Open);
    CHECK(answer.room == Endpoint{kOutside, kRoomPort});
    CHECK(router.times == std::vector<uint32_t>{RouterPort::kLease});
    port.Close(3000);
    CHECK(router.Open() == 0);
}

TEST_CASE("Router: UPnP", "[rooms]") {
    Router router;
    router.upnp = true;
    RouterPort port;
    SECTION("the usual") {
        router.Start();
        const PortAnswer answer = Ask(port, router.Where());
        CHECK(answer.state == PortState::Open);
        CHECK(answer.room == Endpoint{kOutside, kRoomPort});
        CHECK_FALSE(answer.for_good);
        CHECK(router.open[kRoomPort] == "127.0.0.1");
    }
    SECTION("it knows no end, and sends its answers in pieces") {
        router.only_for_good = router.chunked = true;
        router.Start();
        const PortAnswer answer = Ask(port, router.Where());
        CHECK(answer.state == PortState::Open);
        CHECK(answer.for_good);
    }
    SECTION("the port is another device's") {
        router.taken_by = "192.168.1.77";
        router.Start();
        const PortAnswer answer = Ask(port, router.Where());
        CHECK(answer.state == PortState::Open);
        CHECK(answer.room.port != kRoomPort);
        CHECK(router.open.count(kRoomPort) == 0);
    }
    port.Close(3000);
    CHECK(router.Open() == 0);
}

TEST_CASE("Router: a no, a shared address and nobody", "[rooms]") {
    Router router;
    RouterPort port;
    SECTION("PCP says no") {
        router.pcp = true;
        router.refuses = 2;
        router.Start();
        CHECK(Ask(port, router.Where()).state == PortState::Refused);
    }
    SECTION("NAT-PMP says no") {
        router.pmp = true;
        router.refuses = 2;
        router.Start();
        CHECK(Ask(port, router.Where()).state == PortState::Refused);
    }
    SECTION("the provider shares one address among customers") {
        router.pcp = true;
        router.outside = 0x64400005; // 100.64.0.5
        router.Start();
        CHECK(Ask(port, router.Where()).state == PortState::Shared);
    }
    SECTION("nobody answers") {
        router.Start();
        CHECK(Ask(port, router.Where()).state == PortState::NoRouter);
    }
    CHECK(Until([&router] { return router.Open() == 0; }));
}

TEST_CASE("Router: answers that make no sense", "[rooms]") {
    std::mt19937 random{9};
    const std::string good = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello";
    int code = 0;
    CHECK(Words::ReadHttp(good, code) == "hello");
    for (const char* no :
         {"", "HTTP/1.1", "HTTP/1.1 200 OK", "HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nhello",
          "HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999999\r\n\r\nx",
          "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nFFFFFFFF\r\nhello",
          "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz"}) {
        INFO(no);
        CHECK_FALSE(Words::ReadHttp(no, code));
    }
    for (const char* no :
         {"https://1.2.3.4/", "http://router/x", "http://1.2.3.4:0/", "ftp://1.2.3.4",
          "http://1.2.3.4:99999/", "http://1.2.3.4/a b", "http://1.2.3.4/a\r\nX: y"}) {
        INFO(no);
        CHECK_FALSE(Words::ReadUrl(no));
    }
    const Words::Url here{{kHome, 5000}, "/d.xml"};
    const auto service = [](const std::string& control) {
        return "<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
               "<controlURL>" +
               control + "</controlURL></service>";
    };
    CHECK(Words::FindService(service("http://127.0.0.1:81/c"), here)->control.host.port == 81);
    CHECK_FALSE(Words::FindService(service("http://9.9.9.9/c"), here)); // only the router itself
    CHECK_FALSE(Words::FindService(service("/a\r\nHost: x"), here));
    CHECK_FALSE(Words::FindService(service(""), here));
    CHECK_FALSE(Words::FindService("<service><serviceType>urn:", here));
    CHECK(Words::Tag("<a><b:New x=\"1\"> 5 </b:New></a>", "New") == "5");
    CHECK_FALSE(Words::Tag("<New><x>5</x></New>", "New"));
    CHECK_FALSE(Words::Tag("<New>5", "New"));

    const Words::Nonce nonce{1, 2, 3};
    const auto yes = [&] { // PCP's
        auto a = Words::PcpMap(nonce, 0, 7, 7, 60);
        a[1] = 0x81;
        a[59] = 1;
        return a;
    }();
    REQUIRE(Words::ReadPcpMap(yes, nonce, 7).code == 0);
    CHECK(Words::ReadPcpMap(yes, nonce, 8).code == -1);
    CHECK(Words::ReadPcpMap(yes, Words::Nonce{9}, 7).code == -1);
    for (std::size_t n = 0; n < yes.size(); ++n) {
        CHECK(Words::ReadPcpMap({yes.data(), n}, nonce, 7).code != 0);
    }
    const Words::Bytes pmp{0, 129, 0, 0, 0, 0, 0, 5, 0, 7, 0, 9, 0, 0, 0, 60};
    REQUIRE(Words::ReadPmpMap(pmp, 7).opened->port == 9);
    CHECK(Words::ReadPmpMap(pmp, 8).code == -1);
    for (std::size_t n = 0; n < pmp.size(); ++n) {
        CHECK(Words::ReadPmpMap({pmp.data(), n}, 7).code != 0);
        CHECK(Words::ReadPmpAddress({pmp.data(), n}).code != 0);
    }
    for (int i = 0; i < 20000; ++i) { // none of this may crash
        std::vector<uint8_t> junk(random() % 80);
        std::string text = random() % 2 ? "HTTP/1.1 200 OK\r\n" : "<service>";
        for (auto& b : junk) {
            b = static_cast<uint8_t>(random());
            text += "<>/:0123 \r\nservicechunkedLocation"[random() % 38];
        }
        (void)Words::ReadPcpMap(junk, nonce, 7);
        (void)Words::ReadPmpMap(junk, 7);
        (void)Words::ReadPmpAddress(junk);
        (void)Words::ReadHttp(text, code);
        (void)Words::ReadFound(text);
        (void)Words::FindService(text, here);
        (void)Words::Tag(text, "service");
        (void)ReadCode(text);
    }
}

TEST_CASE("Router: one that answers with junk is no router", "[rooms]") {
    Router router;
    router.upnp = true;
    router.instead = GENERATE(Catch::Generators::as<std::string>{}, "junk",
                              "HTTP/1.1 200 OK\r\n\r\n<root></root>", "HTTP/1.1 500 No\r\n\r\n");
    router.Start();
    RouterPort port;
    CHECK(Ask(port, router.Where()).state == PortState::NoRouter);
}

TEST_CASE("Router: the room is gone before he has answered", "[rooms]") {
    Router router;
    router.pcp = true;
    router.loses = 2;
    router.Start();
    RouterPort port;
    port.Open(kRoomPort, router.Where());
    CHECK(Until([&router] { return router.Open() == 1; })); // it's open, his yes got lost
    port.Close(3000);
    CHECK(router.Open() == 0);
}

TEST_CASE("Router: a new room right after the last one", "[rooms]") {
    Router router;
    router.pcp = true;
    router.Start();
    RouterPort port;
    for (int i = 0; i < 4; ++i) {
        CHECK(Ask(port, router.Where()).state == PortState::Open);
        port.Close(0); // the page doesn't wait for the router
    }
    CHECK(Ask(port, router.Where()).state == PortState::Open);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(router.Open() == 1); // the last one's end didn't take the new one's port
    port.Close(3000);
    CHECK(router.Open() == 0);
}

TEST_CASE("Router: a run by a test driver asks nobody", "[rooms]") {
    qputenv("AZAHARFRAME_TEST_ROOM", "host:1:1"); // before the first look at it
    REQUIRE(TestDriven());
    OpenRoomPort(kRoomPort);
    CHECK(RoomPort().state == PortState::Untouched);
    CloseRoomPort(100);
    CHECK(RoomPort().state == PortState::Off);
    KeepRoomPortHome(5000); // the switch is Off
    CHECK(RoomPort().state == PortState::Off);
    CHECK(RoomPort().port == 5000);
    CloseRoomPort(0);
    CHECK(RoomPort().port == 0);
}

// Real rooms, on 127.0.0.1 alone.
TEST_CASE("Rooms: without a window I create one, join one and leave", "[rooms]") {
    REQUIRE(Network::Init());
    static std::atomic<int> changes;
    static std::atomic<Fault> lost;
    changes = 0;
    lost = Fault::None;
    Follow([] { ++changes; }, [](Fault why) { lost = why; });
    const auto in = [](std::size_t players) {
        return Until([&] {
            const Session s = Now();
            return s.stage == Stage::In && s.players.size() == players;
        });
    };
    const auto out = [] { return Until([] { return Now().stage == Stage::Out; }); };
    const Me pit{"Pit1", "a", {2, 0, 0, 0, 0, 1}};
    const NewRoom room{"Kid Icarus", 24991, 6, "Kid Icarus: Uprising", 0x0004000000030200};
    CHECK(Now() == Session{});

    REQUIRE(Create(pit, room));
    CHECK_FALSE(Create(pit, room)); // one at a time
    CHECK_FALSE(Leave());
    REQUIRE(in(1));
    Session now = Now();
    CHECK(now.mine);
    CHECK(now.room == "Kid Icarus");
    CHECK(now.places == 6);
    CHECK(now.players == std::vector<std::string>{"Pit1"});
    CHECK(changes > 0);

    Network::RoomMember guest;
    guest.Join("Pit2", "b", "127.0.0.1", room.port, 0, {2, 0, 0, 0, 0, 2});
    CHECK(in(2));
    guest.Leave();
    CHECK(in(1));
    REQUIRE(Leave());
    REQUIRE(out());
    CHECK(Now() == Session{}); // left on purpose: nothing to say
    CHECK(lost == Fault::None);
    CHECK(Network::GetRoom().lock()->GetState() == Network::Room::State::Closed);

    // The same port again, taken by another program now.
    Network::Room theirs;
    REQUIRE(theirs.Create("Theirs", "", "", room.port, "", 2, "Palutena", "", 0,
                          std::make_unique<Network::VerifyUser::NullBackend>()));
    REQUIRE(Create(pit, room));
    REQUIRE(out());
    CHECK(Now().fault == Fault::NotCreated);

    REQUIRE(Join(pit, "127.0.0.1", room.port));
    CHECK(Now().stage == Stage::Joining); // back at once
    REQUIRE(in(1));
    CHECK_FALSE(Now().mine);
    CHECK(Now().fault == Fault::None);
    guest.Join("Pit2", "b", "127.0.0.1", room.port, 0, {2, 0, 0, 0, 0, 2});
    CHECK(in(2));
    theirs.Destroy();
    REQUIRE(out());
    CHECK(Until([] { return Now().fault == Fault::Lost; }));
    CHECK(lost == Fault::Lost);
    guest.Leave();

    // Somebody has my name there; then nobody is there at all.
    REQUIRE(theirs.Create("Theirs", "", "", room.port, "", 6, "Palutena", "", 0,
                          std::make_unique<Network::VerifyUser::NullBackend>()));
    lost = Fault::None;
    guest.Join("Pit1", "b", "127.0.0.1", room.port, 0, {2, 0, 0, 0, 0, 2});
    REQUIRE(Until([&] { return guest.GetState() == Network::RoomMember::State::Joined; }));
    REQUIRE(Join(pit, "127.0.0.1", room.port));
    CHECK(Until([] { return Now().fault == Fault::Name; }));
    guest.Leave();
    theirs.Destroy();
    REQUIRE(Join(pit, "127.0.0.1", room.port));
    CHECK(Until([] { return Now().fault == Fault::NoAnswer; }));
    CHECK(Now().stage == Stage::Out);
    CHECK(lost == Fault::None); // I was in none of the two

    End();
    CHECK_FALSE(Join(pit, "127.0.0.1", room.port));
    Network::Shutdown();
}
