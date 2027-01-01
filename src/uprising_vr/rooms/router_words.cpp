// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <charconv>
#include "uprising_vr/rooms/router_words.h"

namespace UprisingVr::Rooms::Words {

namespace {

void Put(Bytes& to, uint32_t v, int bytes) {
    for (int i = bytes - 1; i >= 0; --i) {
        to.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
}
uint32_t Get(std::span<const uint8_t> from, std::size_t at, int bytes) { // sizes are checked before
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) {
        v = (v << 8) | from[at + i];
    }
    return v;
}
void PutV4(Bytes& to, uint32_t address) { // as PCP writes one, ::ffff:1.2.3.4
    to.insert(to.end(), 10, 0);
    Put(to, 0xFFFF, 2);
    Put(to, address, 4);
}

char Small(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}
std::string Small(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) { return Small(c); });
    return out;
}
std::string_view Trim(std::string_view text) {
    const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!text.empty() && blank(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && blank(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

/// A header's value in what looks like HTTP, by its name in small letters.
std::optional<std::string_view> Header(std::string_view head, std::string_view name) {
    while (!head.empty()) {
        const auto end = head.find('\n');
        const std::string_view line = head.substr(0, end);
        head = end == std::string_view::npos ? std::string_view{} : head.substr(end + 1);
        const auto colon = line.find(':');
        if (colon != std::string_view::npos && Small(Trim(line.substr(0, colon))) == name) {
            return Trim(line.substr(colon + 1));
        }
    }
    return std::nullopt;
}

int Status(std::string_view answer) {
    if (Small(answer.substr(0, 5)) != "http/") {
        return -1;
    }
    const auto space = answer.find(' ');
    int code = -1;
    if (space != std::string_view::npos && space + 4 <= answer.size()) {
        std::from_chars(answer.data() + space + 1, answer.data() + space + 4, code);
    }
    return code;
}

} // namespace

Bytes PcpMap(const Nonce& nonce, uint32_t own, uint16_t inside, uint16_t outside,
             uint32_t seconds) {
    Bytes out{2, 1, 0, 0}; // version, MAP
    Put(out, seconds, 4);
    PutV4(out, own);
    out.insert(out.end(), nonce.begin(), nonce.end());
    Put(out, 17u << 24, 4); // UDP
    Put(out, inside, 2);
    Put(out, outside, 2);
    PutV4(out, 0);
    return out;
}

Reply ReadPcpMap(std::span<const uint8_t> answer, const Nonce& nonce, uint16_t inside) {
    Reply reply;
    if (answer.size() >= 4 && answer[0] == 0) { // an older one's "unsupported version"
        reply.only_older = true;
        return reply;
    }
    if (answer.size() < 60 || answer[0] != 2 || answer[1] != 0x81 ||
        !std::equal(nonce.begin(), nonce.end(), answer.begin() + 24) || answer[36] != 17 ||
        Get(answer, 40, 2) != inside) {
        // Its no may come without the rest.
        if (answer.size() >= 24 && answer[0] == 2 && answer[1] == 0x81 && answer[3] != 0) {
            reply.code = answer[3];
        }
        return reply;
    }
    reply.code = answer[3];
    const bool v4 =
        Get(answer, 44, 4) == 0 && Get(answer, 48, 4) == 0 && Get(answer, 52, 4) == 0xFFFF;
    if (reply.code == 0) {
        reply.opened = Opened{v4 ? Get(answer, 56, 4) : 0,
                              static_cast<uint16_t>(Get(answer, 42, 2)), Get(answer, 4, 4)};
    }
    return reply;
}

Bytes PmpAddress() {
    return {0, 0};
}

Reply ReadPmpAddress(std::span<const uint8_t> answer) {
    Reply reply;
    if (answer.size() < 4 || answer[0] != 0 || answer[1] != 128) {
        return reply;
    }
    const int code = static_cast<int>(Get(answer, 2, 2));
    if (code != 0 || answer.size() >= 12) {
        reply.code = code;
    }
    if (reply.code == 0) {
        reply.opened = Opened{Get(answer, 8, 4), 0, 0};
    }
    return reply;
}

Bytes PmpMap(uint16_t inside, uint16_t outside, uint32_t seconds) {
    Bytes out{0, 1, 0, 0}; // version, UDP
    Put(out, inside, 2);
    Put(out, outside, 2);
    Put(out, seconds, 4);
    return out;
}

Reply ReadPmpMap(std::span<const uint8_t> answer, uint16_t inside) {
    Reply reply;
    if (answer.size() < 4 || answer[0] != 0 || answer[1] != 129) {
        return reply;
    }
    const int code = static_cast<int>(Get(answer, 2, 2));
    if (code != 0) {
        reply.code = code;
    } else if (answer.size() >= 16 && Get(answer, 8, 2) == inside) {
        reply.code = 0;
        reply.opened = Opened{0, static_cast<uint16_t>(Get(answer, 10, 2)), Get(answer, 12, 4)};
    }
    return reply;
}

std::optional<Url> ReadUrl(std::string_view text) {
    text = Trim(text);
    if (Small(text.substr(0, 7)) != "http://" || text.size() > 1024 ||
        std::ranges::any_of(text, [](char c) { return c <= ' ' || c == 127; })) {
        return std::nullopt;
    }
    text.remove_prefix(7);
    const auto slash = text.find('/');
    std::string_view host = text.substr(0, slash);
    Url url{{0, 80}, slash == std::string_view::npos ? "/" : std::string{text.substr(slash)}};
    if (const auto colon = host.find(':'); colon != std::string_view::npos) {
        const std::string_view port = host.substr(colon + 1);
        uint32_t v = 0;
        const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), v);
        if (error != std::errc{} || end != port.data() + port.size() || v == 0 || v > 65535) {
            return std::nullopt;
        }
        url.host.port = static_cast<uint16_t>(v);
        host = host.substr(0, colon);
    }
    const auto address = ReadAddress(host);
    if (!address) {
        return std::nullopt;
    }
    url.host.address = *address;
    return url;
}

std::string Search(std::string_view target) {
    return "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\n"
           "MX: 2\r\nST: " +
           std::string{target} + "\r\n\r\n";
}

std::optional<Url> ReadFound(std::string_view answer) {
    if (Status(answer) != 200) {
        return std::nullopt;
    }
    const auto location = Header(answer, "location");
    return location ? ReadUrl(*location) : std::nullopt;
}

std::optional<std::string> ReadHttp(std::string_view answer, int& code) {
    code = Status(answer);
    const auto end = answer.find("\r\n\r\n");
    if (code < 0 || end == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view head = answer.substr(0, end);
    std::string_view body = answer.substr(end + 4);
    if (const auto how = Header(head, "transfer-encoding"); how && Small(*how) == "chunked") {
        std::string whole;
        for (;;) {
            const auto line = body.find("\r\n");
            uint32_t size = 0;
            if (line == std::string_view::npos ||
                std::from_chars(body.data(), body.data() + line, size, 16).ec != std::errc{}) {
                return std::nullopt;
            }
            body.remove_prefix(line + 2);
            if (size == 0) {
                return whole;
            }
            if (size > body.size() || body.size() - size < 2) {
                return std::nullopt;
            }
            whole += body.substr(0, size);
            body.remove_prefix(size + 2);
        }
    }
    if (const auto said = Header(head, "content-length")) {
        std::size_t size = 0;
        if (std::from_chars(said->data(), said->data() + said->size(), size).ec != std::errc{} ||
            size > body.size()) {
            return std::nullopt;
        }
        body = body.substr(0, size);
    }
    return std::string{body};
}

std::optional<std::string> Tag(std::string_view xml, std::string_view tag) {
    for (std::size_t at = 0; (at = xml.find('<', at)) != std::string_view::npos; ++at) {
        const auto close = xml.find('>', at);
        if (close == std::string_view::npos) {
            return std::nullopt;
        }
        std::string_view name = xml.substr(at + 1, close - at - 1);
        const bool empty = name.ends_with('/');
        name = name.substr(0, name.find_first_of(" \t\r\n/"));
        if (const auto colon = name.find(':'); colon != std::string_view::npos) {
            name.remove_prefix(colon + 1);
        }
        if (name != tag || xml[at + 1] == '/') {
            continue;
        }
        if (empty) {
            return std::string{};
        }
        const auto end = xml.find("</", close);
        // Only text can be between them.
        if (end == std::string_view::npos || xml.find('<', close) != end) {
            return std::nullopt;
        }
        return std::string{Trim(xml.substr(close + 1, end - close - 1))};
    }
    return std::nullopt;
}

std::optional<Service> FindService(std::string_view xml, const Url& from) {
    std::optional<Service> best;
    int rank = 0;
    for (std::size_t at = 0; (at = xml.find("<service>", at)) != std::string_view::npos;) {
        const auto end = xml.find("</service>", at);
        if (end == std::string_view::npos) {
            break;
        }
        const std::string_view one = xml.substr(at, end - at);
        at = end;
        const auto type = Tag(one, "serviceType");
        auto control = Tag(one, "controlURL");
        if (!type || !control || control->empty()) {
            continue;
        }
        const int here = *type == "urn:schemas-upnp-org:service:WANIPConnection:2"    ? 3
                         : *type == "urn:schemas-upnp-org:service:WANIPConnection:1"  ? 2
                         : *type == "urn:schemas-upnp-org:service:WANPPPConnection:1" ? 1
                                                                                      : 0;
        for (std::size_t a; (a = control->find("&amp;")) != std::string::npos;) {
            control->replace(a, 5, "&");
        }
        std::optional<Url> url;
        if (Small(control->substr(0, 7)) == "http://") {
            url = ReadUrl(*control);
        } else {
            url = ReadUrl("http://" + AddressText(from.host.address) + ":" +
                          std::to_string(from.host.port) + (control->front() == '/' ? "" : "/") +
                          *control);
        }
        if (here <= rank || !url || url->host.address != from.host.address) {
            continue;
        }
        rank = here;
        best = Service{*type, *url};
    }
    return best;
}

std::string SoapPost(const Service& service, std::string_view action, std::string_view arguments) {
    const std::string name{action};
    const std::string body =
        "<?xml version=\"1.0\"?>\r\n"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
        name + " xmlns:u=\"" + service.type + "\">" + std::string{arguments} + "</u:" + name +
        "></s:Body></s:Envelope>\r\n";
    return "POST " + service.control.path +
           " HTTP/1.1\r\nHost: " + AddressText(service.control.host.address) + ":" +
           std::to_string(service.control.host.port) +
           "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + service.type + "#" +
           name + "\"\r\nContent-Length: " + std::to_string(body.size()) +
           "\r\nConnection: close\r\n\r\n" + body;
}

std::string AddArguments(uint32_t own, uint16_t inside, uint16_t outside, uint32_t seconds) {
    return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(outside) +
           "</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>" +
           std::to_string(inside) + "</NewInternalPort><NewInternalClient>" + AddressText(own) +
           "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Uprising VR"
           "</NewPortMappingDescription><NewLeaseDuration>" +
           std::to_string(seconds) + "</NewLeaseDuration>";
}

std::string DeleteArguments(uint16_t outside) {
    return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(outside) +
           "</NewExternalPort><NewProtocol>UDP</NewProtocol>";
}

} // namespace UprisingVr::Rooms::Words
