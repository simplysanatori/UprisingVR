// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QTcpSocket>
#include <QThread>
#include <QUdpSocket>
#include "common/logging/log.h"
#include "uprising_vr/rooms/router.h"
#include "uprising_vr/rooms/router_words.h"

namespace UprisingVr::Rooms {

namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
constexpr std::size_t kMostHttp = 128 * 1024;

int Left(Clock::time_point end) {
    return static_cast<int>(
        std::max<int64_t>(0, std::chrono::duration_cast<milliseconds>(end - Clock::now()).count()));
}

/// How a port was opened: enough to ask again and to give it back.
struct Way {
    enum { None, Pcp, Pmp, Upnp } kind = None;
    Words::Nonce nonce{};
    Words::Service service;
    uint32_t own = 0;
    Words::Opened opened;
    bool for_good = false;
};

/// This device's address on the way to that one. Sends nothing, only asks this device.
uint32_t OwnAddress(uint32_t to) {
    QUdpSocket socket;
    socket.connectToHost(QHostAddress{to ? to : Neighbours{}.call}, 9);
    return socket.waitForConnected(500) ? socket.localAddress().toIPv4Address() : 0;
}

class Asker {
public:
    Asker(const Neighbours& where, uint16_t port, uint32_t lease, std::function<bool()> stopped)
        : where_(where), port_(port), lease_(lease), stopped_(std::move(stopped)) {}

    /// Through whichever works. `state` says how it went.
    Way Open(PortState& state) {
        state = PortState::NoRouter;
        for (const auto by : {&Asker::ByPcp, &Asker::ByPmp, &Asker::ByUpnp}) {
            if (stopped_()) {
                break;
            }
            if (auto way = (this->*by)(state)) {
                tried_ = {};
                return *way;
            }
            // It may be open though its yes got lost.
            if (tried_.kind != Way::None) {
                Asker{where_, port_, lease_, [] { return false; }}.Release(tried_);
                tried_ = {};
            }
        }
        return {};
    }

    /// The same again, before its time is over.
    bool Again(Way& way) {
        PortState state{};
        switch (way.kind) {
        case Way::Pcp:
            return Pcp(way, way.opened.port, state);
        case Way::Pmp:
            return Pmp(way, way.opened.port, state);
        case Way::Upnp:
            return Upnp(way, way.opened.port, state);
        default:
            return false;
        }
    }

    void Release(const Way& way) {
        int error = 0;
        switch (way.kind) {
        case Way::Pcp:
            Ask(Words::PcpMap(way.nonce, way.own, port_, 0, 0), 2);
            break;
        case Way::Pmp:
            Ask(Words::PmpMap(port_, 0, 0), 2);
            break;
        case Way::Upnp:
            Soap(way.service, "DeletePortMapping", Words::DeleteArguments(way.opened.port), error);
            break;
        default:
            break;
        }
    }

    uint32_t Own(uint32_t to) const {
        return where_.own ? where_.own : OwnAddress(to);
    }

private:
    std::vector<uint8_t> Ask(const Words::Bytes& question, int tries) {
        if (!where_.gateway) {
            return {};
        }
        QUdpSocket socket;
        const QHostAddress router{where_.gateway};
        socket.connectToHost(router, where_.pmp_port); // so only his answers come in
        if (!socket.waitForConnected(500)) {
            return {};
        }
        int wait = 250;
        for (int i = 0; i < tries && !stopped_(); ++i, wait *= 2) {
            socket.write(reinterpret_cast<const char*>(question.data()),
                         static_cast<qint64>(question.size()));
            const auto end = Clock::now() + milliseconds(wait);
            while (Left(end) > 0 && !stopped_()) {
                if (!socket.waitForReadyRead(std::min(Left(end), 50))) {
                    continue;
                }
                std::vector<uint8_t> answer(1500);
                const qint64 size = socket.read(reinterpret_cast<char*>(answer.data()), 1500);
                if (size >= 4) {
                    answer.resize(static_cast<std::size_t>(size));
                    return answer;
                }
            }
        }
        return {};
    }

    std::optional<std::string> Http(const Endpoint& host, const std::string& question, int& code) {
        code = -1;
        QTcpSocket socket;
        socket.connectToHost(QHostAddress{host.address}, host.port);
        const auto end = Clock::now() + milliseconds(3000);
        while (socket.state() != QAbstractSocket::ConnectedState && Left(end) > 0 && !stopped_()) {
            if (socket.waitForConnected(100)) {
                break;
            }
            if (socket.state() == QAbstractSocket::UnconnectedState) {
                return std::nullopt;
            }
        }
        if (socket.state() != QAbstractSocket::ConnectedState) {
            return std::nullopt;
        }
        socket.write(question.data(), static_cast<qint64>(question.size()));
        std::string answer;
        while (Left(end) > 0 && !stopped_() && answer.size() < kMostHttp) {
            socket.waitForReadyRead(std::min(Left(end), 50));
            const QByteArray more = socket.readAll();
            answer.append(more.constData(), static_cast<std::size_t>(more.size()));
            if (more.isEmpty() && socket.state() != QAbstractSocket::ConnectedState) {
                break;
            }
            // Some keep the line open though they're asked not to.
            if (answer.find("Content-Length") != std::string::npos ||
                answer.find("content-length") != std::string::npos ||
                answer.find("CONTENT-LENGTH") != std::string::npos) {
                if (auto whole = Words::ReadHttp(answer, code)) {
                    return whole;
                }
            }
        }
        return Words::ReadHttp(answer, code);
    }

    std::optional<std::string> Soap(const Words::Service& service, std::string_view action,
                                    const std::string& arguments, int& error) {
        int code = -1;
        const auto body =
            Http(service.control.host, Words::SoapPost(service, action, arguments), code);
        error = body && code == 200 ? 0 : -1;
        if (body && code != 200) {
            const auto said = Words::Tag(*body, "errorCode");
            error = said ? std::atoi(said->c_str()) : code;
            error = error ? error : -1;
        }
        return error == 0 ? body : std::nullopt;
    }

    std::optional<Way> ByPcp(PortState& state) {
        Way way{Way::Pcp};
        std::random_device random;
        std::ranges::generate(way.nonce, [&random] { return static_cast<uint8_t>(random()); });
        way.own = Own(where_.gateway);
        return Pcp(way, port_, state) ? std::optional{way} : std::nullopt;
    }
    bool Pcp(Way& way, uint16_t outside, PortState& state) {
        const auto answer = Ask(Words::PcpMap(way.nonce, way.own, port_, outside, lease_), 3);
        const Words::Reply reply = Words::ReadPcpMap(answer, way.nonce, port_);
        silent_ = answer.empty();
        if (reply.code > 0) {
            state = PortState::Refused;
        } else if (!answer.empty() || stopped_()) {
            tried_ = way;
        }
        if (reply.code != 0 || !reply.opened->address || !reply.opened->port) {
            return false;
        }
        way.opened = *reply.opened;
        return true;
    }

    std::optional<Way> ByPmp(PortState& state) {
        if (silent_) {
            return std::nullopt; // the same port was silent just now
        }
        Way way{Way::Pmp};
        way.own = Own(where_.gateway);
        return Pmp(way, port_, state) ? std::optional{way} : std::nullopt;
    }
    bool Pmp(Way& way, uint16_t outside, PortState& state) {
        const auto address = Words::ReadPmpAddress(Ask(Words::PmpAddress(), 3));
        if (address.code > 0) {
            state = PortState::Refused;
        }
        if (address.code != 0 || !address.opened->address) {
            return false;
        }
        const auto map = Words::ReadPmpMap(Ask(Words::PmpMap(port_, outside, lease_), 3), port_);
        if (map.code > 0) {
            state = PortState::Refused;
        } else if (map.code != 0) {
            tried_ = way;
        }
        if (map.code != 0 || !map.opened->port) {
            return false;
        }
        way.opened = {address.opened->address, map.opened->port, map.opened->seconds};
        return true;
    }

    /// Everybody in the home network who says he opens ports, the known router first.
    std::vector<Words::Url> Found() {
        std::vector<Words::Url> found;
        QUdpSocket socket;
        const uint32_t own = Own(where_.gateway ? where_.gateway : where_.call);
        if (!own || !socket.bind(QHostAddress{own}, 0)) {
            return found;
        }
        for (const QNetworkInterface& one : QNetworkInterface::allInterfaces()) {
            for (const QNetworkAddressEntry& entry : one.addressEntries()) {
                if (entry.ip().toIPv4Address() == own) {
                    socket.setMulticastInterface(one); // into this network and no other
                }
            }
        }
        const QHostAddress all{where_.call};
        for (int i = 0; i < 2 && !stopped_() && found.empty(); ++i) {
            for (const char* target : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                                       "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
                                       "urn:schemas-upnp-org:service:WANIPConnection:1"}) {
                const std::string call = Words::Search(target);
                socket.writeDatagram(call.data(), static_cast<qint64>(call.size()), all,
                                     where_.call_port);
            }
            auto end = Clock::now() + milliseconds(2200);
            while (Left(end) > 0 && !stopped_()) {
                if (!socket.waitForReadyRead(std::min(Left(end), 50))) {
                    continue;
                }
                while (socket.hasPendingDatagrams()) {
                    char answer[2048];
                    QHostAddress from;
                    const qint64 size = socket.readDatagram(answer, sizeof(answer), &from);
                    const auto url =
                        size > 0 ? Words::ReadFound({answer, static_cast<std::size_t>(size)})
                                 : std::nullopt;
                    // He can only name himself, and nobody outside a home network is asked.
                    if (!url || url->host.address != from.toIPv4Address() ||
                        !IsShared(url->host.address) ||
                        std::ranges::any_of(found, [&url](const Words::Url& known) {
                            return known.host == url->host && known.path == url->path;
                        })) {
                        continue;
                    }
                    if (found.size() < 4) {
                        found.push_back(*url);
                    }
                    if (url->host.address == where_.gateway) { // no need for the others
                        std::swap(found.front(), found.back());
                        end = Clock::now();
                    }
                }
            }
        }
        return found;
    }

    std::optional<Way> ByUpnp(PortState& state) {
        for (const Words::Url& url : Found()) {
            if (stopped_()) {
                break;
            }
            int code = -1;
            const auto xml =
                Http(url.host,
                     "GET " + url.path + " HTTP/1.1\r\nHost: " + AddressText(url.host.address) +
                         ":" + std::to_string(url.host.port) + "\r\nConnection: close\r\n\r\n",
                     code);
            const auto service = xml && code == 200 ? Words::FindService(*xml, url) : std::nullopt;
            if (!service) {
                continue;
            }
            Way way{Way::Upnp};
            way.service = *service;
            way.own = Own(url.host.address);
            if (Upnp(way, port_, state)) {
                return way;
            }
        }
        return std::nullopt;
    }
    bool Upnp(Way& way, uint16_t outside, PortState& state) {
        int error = 0;
        const auto address = Soap(way.service, "GetExternalIPAddress", "", error);
        const auto said = address ? Words::Tag(*address, "NewExternalIPAddress") : std::nullopt;
        const auto outer = said ? ReadAddress(*said) : std::nullopt;
        if (error > 0) {
            state = PortState::Refused;
        }
        if (!outer || !*outer) {
            return false;
        }
        std::minstd_rand random{std::random_device{}()};
        for (int i = 0; i < 5 && !stopped_(); ++i) {
            // Some routers would just take it from another device in the house.
            const auto there = Soap(way.service, "GetSpecificPortMappingEntry",
                                    Words::DeleteArguments(outside), error);
            const auto client = there ? Words::Tag(*there, "NewInternalClient") : std::nullopt;
            if (client && !client->empty() && *client != AddressText(way.own)) {
                state = PortState::Refused;
                outside = static_cast<uint16_t>(20000 + random() % 40000);
                continue;
            }
            const auto add = [&](uint32_t seconds) {
                way.opened = {*outer, outside, seconds};
                tried_ = way;
                return Soap(way.service, "AddPortMapping",
                            Words::AddArguments(way.own, port_, outside, seconds), error)
                    .has_value();
            };
            bool done = add(way.for_good ? 0 : lease_);
            if (!done && error == 725) { // only without an end
                way.for_good = true;
                done = add(0);
            }
            if (done) {
                return true;
            }
            if (error > 0) {
                tried_ = {}; // a clear no
            }
            state = PortState::Refused;
            if (error != 718) { // somebody else in the house has this one
                break;
            }
            outside = static_cast<uint16_t>(20000 + random() % 40000);
        }
        return false;
    }

    Neighbours where_;
    uint16_t port_;
    uint32_t lease_;
    std::function<bool()> stopped_;
    Way tried_; ///< asked for, with no clear answer
    bool silent_ = true;
};

} // namespace

uint32_t Gateway() {
#if defined(__linux__) && !defined(__ANDROID__) // closed to apps there
    std::ifstream routes{"/proc/net/route"};
    std::string line;
    std::getline(routes, line); // names
    uint32_t best = 0, metric = 0xFFFFFFFF;
    while (std::getline(routes, line)) {
        std::istringstream words{line};
        std::string device;
        uint32_t to = 0, gateway = 0, flags = 0, users = 0, mask = 0;
        int64_t rest = 0, cost = 0;
        words >> device >> std::hex >> to >> gateway >> flags >> std::dec >> rest >> users >>
            cost >> std::hex >> mask;
        if (!words || to != 0 || mask != 0 || !(flags & 2) || cost >= metric) {
            continue;
        }
        metric = static_cast<uint32_t>(cost);
        const auto* b = reinterpret_cast<const uint8_t*>(&gateway); // in the network's order
        best = uint32_t{b[0]} << 24 | uint32_t{b[1]} << 16 | uint32_t{b[2]} << 8 | b[3];
    }
    return best;
#else
    return 0;
#endif
}

struct RouterPort::Job {
    std::shared_ptr<Job> before; ///< he may still be giving the same port back
    std::atomic<bool> done{false};
    uint16_t port = 0;
    uint32_t lease = kLease;
    Neighbours where;
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<bool> stop{false};
    PortAnswer answer{PortState::Asking};
};

RouterPort::RouterPort() = default;

RouterPort::~RouterPort() {
    Close(3000);
}

PortAnswer RouterPort::Get() const {
    std::shared_ptr<Job> job;
    {
        std::lock_guard lock(mutex_);
        job = job_;
    }
    if (!job) {
        return {};
    }
    std::lock_guard lock(job->mutex);
    return job->answer;
}

void RouterPort::Open(uint16_t port, const Neighbours& where) {
    Close(0);
    auto job = std::make_shared<Job>();
    job->before = std::move(last_);
    job->answer.port = port;
    job->port = port;
    job->where = where;
    job->lease = lease;
    {
        std::lock_guard lock(mutex_);
        job_ = std::move(job);
    }
    thread_.reset(QThread::create([job = job_] {
        Run(job);
        job->done = true;
    }));
    thread_->start();
}

void RouterPort::Close(int wait_ms) {
    if (!job_) {
        return;
    }
    {
        std::lock_guard lock(job_->mutex);
        job_->stop = true;
    }
    job_->wake.notify_all();
    if (thread_->wait(static_cast<unsigned long>(wait_ms))) {
        thread_.reset();
    } else {
        // He'll be done in a few seconds, and only his own job is his.
        QObject::connect(thread_.get(), &QThread::finished, thread_.get(), &QObject::deleteLater);
        (void)thread_.release();
    }
    std::lock_guard lock(mutex_);
    last_ = std::move(job_);
}

void RouterPort::Run(const std::shared_ptr<Job>& job) {
    const auto stopped = [&job] { return job->stop.load(); };
    const auto say = [&job](PortState state, const Way& way = {}) {
        std::lock_guard lock(job->mutex);
        job->answer.state = state;
        job->answer.room = {way.opened.address, way.opened.port};
        job->answer.for_good = way.for_good;
    };
    if (job->before) {
        for (int i = 0; i < 200 && !job->before->done && !stopped(); ++i) {
            QThread::msleep(50);
        }
        job->before.reset();
    }
    Asker asker{job->where, job->port, job->lease, stopped};
    // Giving it back isn't cut short by the stop that asks for it.
    Asker last{job->where, job->port, job->lease, [] { return false; }};

    {
        const uint32_t own = asker.Own(job->where.gateway ? job->where.gateway : job->where.call);
        std::lock_guard lock(job->mutex);
        job->answer.own = own;
    }
    PortState state{};
    Way way = asker.Open(state);
    if (way.kind == Way::None) {
        LOG_INFO(Frontend, "rooms: the router's port isn't open, {}",
                 state == PortState::Refused ? "it says no" : "nobody answers");
        say(state);
        return;
    }
    if (IsShared(way.opened.address)) {
        LOG_INFO(Frontend, "rooms: the router has no address of its own outside");
        last.Release(way);
        say(PortState::Shared);
        return;
    }
    // Neither the address nor the code goes into the log, it may be sent with a report.
    LOG_INFO(Frontend, "rooms: the router opened the port, by {}",
             way.kind == Way::Pcp   ? "PCP"
             : way.kind == Way::Pmp ? "NAT-PMP"
                                    : "UPnP");
    say(PortState::Open, way);
    int missed = 0;
    while (!stopped()) {
        const uint32_t time =
            way.opened.seconds ? std::min(way.opened.seconds, job->lease) : job->lease;
        {
            std::unique_lock lock(job->mutex);
            const auto wait = milliseconds(std::max(1u, time) * (missed ? 125u : 500u));
            if (job->wake.wait_for(lock, wait, stopped)) {
                break;
            }
        }
        if (asker.Again(way)) {
            missed = 0;
            say(PortState::Open, way);
        } else if (!stopped() && ++missed == 4) {
            LOG_WARNING(Frontend, "rooms: the router doesn't keep the port open any more");
            say(PortState::Refused);
            break;
        }
    }
    last.Release(way);
}

bool TestDriven() {
    static const bool driven = [] {
        // What the desktop's test drivers always set (notes/tools/flat.py and mock.py).
        for (const char* name : {"AZAHARFRAME_MARK", "MOCK_XR_TRACE", "AZAHARFRAME_TEST_ROOM"}) {
            if (std::getenv(name)) {
                return true;
            }
        }
        return false;
    }();
    return driven;
}

namespace {
RouterPort g_port;
std::atomic<bool> g_untouched{false};
std::mutex g_home_mutex;
PortAnswer g_home; ///< of a room that no router was asked for
} // namespace

void OpenRoomPort(uint16_t port) {
    const char* const made_up = std::getenv("AZAHARFRAME_TEST_ROUTER");
    g_untouched = TestDriven() && !(made_up && std::string_view{made_up} == "1");
    if (g_untouched) {
        LOG_INFO(Frontend, "rooms: a test run, no router is asked");
        return;
    }
    g_port.Open(port, {.gateway = Gateway()});
}

void KeepRoomPortHome(uint16_t port) {
    const PortAnswer home{.own = OwnAddress(Gateway()), .port = port};
    std::lock_guard lock(g_home_mutex);
    g_home = home;
}

void CloseRoomPort(int wait_ms) {
    g_untouched = false;
    {
        std::lock_guard lock(g_home_mutex);
        g_home = {};
    }
    g_port.Close(wait_ms);
}

PortAnswer RoomPort() {
    if (g_untouched) {
        return {PortState::Untouched};
    }
    const PortAnswer asked = g_port.Get();
    std::lock_guard lock(g_home_mutex);
    return asked.state == PortState::Off ? g_home : asked;
}

} // namespace UprisingVr::Rooms
