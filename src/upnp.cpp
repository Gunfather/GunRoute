// GunRoute - IP real do ISP por UPnP IGD (SSDP + SOAP GetExternalIPAddress)
#include "upnp.h"
#include "platform.h"
#include "socks.h"
#include "util.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifndef _WIN32
#include <arpa/inet.h>
#endif

namespace {

bool IsPublicIpv4(const std::string& s) {
    int v[4] = {0, 0, 0, 0}, n = 0, cur = 0;
    bool digit = false;
    for (char ch : s) {
        if (ch >= '0' && ch <= '9') {
            cur = cur * 10 + (ch - '0');
            if (cur > 255) return false;
            digit = true;
        } else if (ch == '.') {
            if (!digit || n >= 3) return false;
            v[n++] = cur; cur = 0; digit = false;
        } else {
            return false;
        }
    }
    if (!digit || n != 3) return false;
    v[3] = cur;
    if (v[0] == 0 || v[0] == 10 || v[0] == 127 || v[0] >= 224) return false;
    if (v[0] == 192 && v[1] == 168) return false;
    if (v[0] == 172 && v[1] >= 16 && v[1] <= 31) return false;
    if (v[0] == 169 && v[1] == 254) return false;
    if (v[0] == 100 && v[1] >= 64 && v[1] <= 127) return false; // CGNAT
    return true;
}

std::string Between(const std::string& s, const std::string& a, const std::string& b, size_t from = 0) {
    size_t p = s.find(a, from);
    if (p == std::string::npos) return "";
    p += a.size();
    size_t e = s.find(b, p);
    if (e == std::string::npos) return "";
    return s.substr(p, e - p);
}

// Extrai o valor de um cabecalho HTTP (case-insensitive) de uma resposta.
std::string HeaderVal(const std::string& resp, const std::string& name) {
    std::string low = Lower(resp);
    std::string key = Lower(name) + ":";
    size_t p = 0;
    while ((p = low.find(key, p)) != std::string::npos) {
        // tem de estar no inicio de uma linha
        if (p == 0 || low[p - 1] == '\n' || (p >= 2 && low[p - 2] == '\r' && low[p - 1] == '\n')) {
            size_t v = p + key.size();
            size_t e = low.find("\r\n", v);
            if (e == std::string::npos) e = low.find('\n', v);
            if (e == std::string::npos) e = low.size();
            return Trim(resp.substr(v, e - v));
        }
        p += key.size();
    }
    return "";
}

bool ParseUrl(const std::string& url, std::string* host, uint16_t* port, std::string* path) {
    std::string rest;
    if (url.rfind("http://", 0) == 0) rest = url.substr(7);
    else if (url.rfind("HTTP://", 0) == 0) rest = url.substr(7);
    else return false;
    size_t slash = rest.find('/');
    std::string hp = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    *path = (slash == std::string::npos) ? "/" : rest.substr(slash);
    size_t colon = hp.rfind(':');
    if (colon != std::string::npos) {
        *host = hp.substr(0, colon);
        int p = atoi(hp.c_str() + colon + 1);
        *port = (p > 0 && p < 65536) ? (uint16_t)p : (uint16_t)80;
    } else {
        *host = hp;
        *port = 80;
    }
    return !host->empty();
}

bool LocalHttpGet(const std::string& url, const std::string& extraHeaders, const std::string& postBody,
                  std::string* out, int timeoutMs) {
    std::string host, path;
    uint16_t port = 80;
    if (!ParseUrl(url, &host, &port, &path)) return false;
    socket_t s = TcpConnect(host, port, timeoutMs);
    if (s == SOCK_INVALID) return false;
    std::string req;
    if (postBody.empty()) {
        req = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
              "\r\nUser-Agent: GunRoute/1.0 UPnP/1.0\r\nAccept: */*\r\nConnection: close\r\n" + extraHeaders + "\r\n";
    } else {
        req = "POST " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
              "\r\nUser-Agent: GunRoute/1.0 UPnP/1.0\r\nAccept: */*\r\nConnection: close\r\n" +
              extraHeaders + "Content-Length: " + std::to_string(postBody.size()) + "\r\n\r\n" + postBody;
    }
    bool ok = SendAll(s, req.data(), req.size());
    std::string resp;
    if (ok) {
        SetSocketTimeout(s, timeoutMs, timeoutMs);
        char buf[4096];
        for (;;) {
            int n = (int)recv(s, buf, sizeof(buf), 0);
            if (n <= 0) break;
            resp.append(buf, (size_t)n);
            if (resp.size() > 65536) break;
        }
    }
    CloseSocket(s);
    if (resp.empty()) return false;
    size_t he = resp.find("\r\n\r\n");
    *out = (he == std::string::npos) ? resp : resp.substr(he + 4);
    return true;
}

} // namespace

bool UpnpGetExternalIp(std::string* ipOut) {
    if (!ipOut) return false;
    // 1) Descoberta SSDP: procura IGD (InternetGatewayDevice / WANIPConnection / WANPPPConnection)
    socket_t u = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (u == SOCK_INVALID) return false;
    int yes = 1;
    setsockopt(u, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof(yes));
    SetSocketTimeout(u, 400, 400);

    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(1900);
    inet_pton(AF_INET, "239.255.255.250", &dst.sin_addr);

    const char* searches[] = {
        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n",
        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:2\r\n\r\n",
        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: urn:schemas-upnp-org:service:WANIPConnection:1\r\n\r\n",
        "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: urn:schemas-upnp-org:service:WANPPPConnection:1\r\n\r\n",
    };
    std::vector<std::string> locations;
    for (const char* m : searches) {
        sendto(u, m, (int)strlen(m), 0, (sockaddr*)&dst, sizeof(dst));
    }
    unsigned long long deadline = NowMs() + 2200;
    while (NowMs() < deadline && locations.size() < 6) {
        int rem = (int)(deadline - NowMs());
        if (rem <= 0) break;
        if (SelectReadSock(u, rem < 300 ? rem : 300) <= 0) continue;
        char buf[2048];
        sockaddr_in from{};
#ifdef _WIN32
        int fl = sizeof(from);
#else
        socklen_t fl = sizeof(from);
#endif
        int n = (int)recvfrom(u, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fl);
        if (n <= 0) continue;
        buf[n] = 0;
        std::string resp(buf, (size_t)n);
        std::string loc = HeaderVal(resp, "LOCATION");
        if (!loc.empty()) {
            bool dup = false;
            for (const auto& l : locations) if (l == loc) { dup = true; break; }
            if (!dup) locations.push_back(loc);
        }
    }
    CloseSocket(u);

    // 2) Para cada descricao, ler o XML e encontrar o controlURL do servico WAN*Connection
    for (const std::string& loc : locations) {
        std::string xml;
        if (!LocalHttpGet(loc, "", "", &xml, 2500)) continue;
        static const char* svcs[] = {
            "urn:schemas-upnp-org:service:WANIPConnection:2",
            "urn:schemas-upnp-org:service:WANIPConnection:1",
            "urn:schemas-upnp-org:service:WANPPPConnection:1",
        };
        for (const char* svc : svcs) {
            size_t p = xml.find(svc);
            if (p == std::string::npos) continue;
            // controlURL normalmente vem depois do serviceType no mesmo <service>
            std::string ctl;
            size_t q = xml.find("<controlURL>", p);
            if (q != std::string::npos) {
                size_t q2 = xml.find("</controlURL>", q);
                if (q2 != std::string::npos) ctl = Trim(xml.substr(q + 12, q2 - (q + 12)));
            }
            if (ctl.empty()) continue;
            std::string ctlUrl;
            if (ctl.rfind("http://", 0) == 0) ctlUrl = ctl;
            else {
                size_t scheme = loc.find("://");
                size_t slash = loc.find('/', scheme == std::string::npos ? 0 : scheme + 3);
                std::string base = (slash == std::string::npos) ? loc : loc.substr(0, slash);
                if (ctl[0] == '/') ctlUrl = base + ctl;
                else {
                    size_t lastSlash = loc.rfind('/');
                    ctlUrl = loc.substr(0, lastSlash + 1) + ctl;
                }
            }
            std::string body =
                "<?xml version=\"1.0\"?>\r\n"
                "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
                "<u:GetExternalIPAddress xmlns:u=\"";
            body += svc;
            body += "\"></u:GetExternalIPAddress></s:Body></s:Envelope>";
            std::string hdr = "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"";
            hdr += svc;
            hdr += "#GetExternalIPAddress\"\r\n";
            std::string out;
            if (!LocalHttpGet(ctlUrl, hdr, body, &out, 2500)) continue;
            std::string ip = Between(out, "<NewExternalIPAddress>", "</NewExternalIPAddress>");
            ip = Trim(ip);
            if (IsPublicIpv4(ip)) {
                *ipOut = ip;
                return true;
            }
        }
    }
    return false;
}
