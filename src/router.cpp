// GunRoute - proxy local HTTP + SOCKS5 com cadeia Tor / proxy
#include "router.h"
#include "socks.h"
#include <algorithm>
#include <cstdio>

namespace {

const int kTorTimeoutMs = 12000;
const int kProxyTimeoutMs = 10000;

std::string LowerAscii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

bool ParseHostPort(const std::string& in, uint16_t defaultPort, std::string* host, uint16_t* port) {
    std::string s = Trim(in);
    if (s.empty()) return false;
    if (s[0] == '[') {
        size_t close = s.find(']');
        if (close == std::string::npos) return false;
        *host = s.substr(1, close - 1);
        if (close + 1 < s.size() && s[close + 1] == ':') {
            int p = atoi(s.c_str() + close + 2);
            if (p <= 0 || p > 65535) return false;
            *port = (uint16_t)p;
        } else {
            *port = defaultPort;
        }
        return !host->empty();
    }
    size_t colon = s.rfind(':');
    if (colon == std::string::npos) {
        *host = s;
        *port = defaultPort;
        return true;
    }
    // mais do que um ':' sem chaves => IPv6 nu, sem porta
    if (s.find(':') != colon) {
        *host = s;
        *port = defaultPort;
        return true;
    }
    int p = atoi(s.c_str() + colon + 1);
    if (p <= 0 || p > 65535) return false;
    *host = s.substr(0, colon);
    *port = (uint16_t)p;
    return !host->empty();
}

std::string FirstLine(const std::string& s) {
    size_t e = s.find("\r\n");
    if (e == std::string::npos) e = s.find('\n');
    if (e == std::string::npos) return s;
    return s.substr(0, e);
}

bool SendResp(socket_t s, const char* msg) {
    return SendAll(s, msg, strlen(msg));
}

} // namespace

Router::Router() {}

Router::~Router() { Stop(); }

void Router::SetRoute(const Route& r) {
    std::lock_guard<std::mutex> lk(routeMx_);
    route_ = r;
}

void Router::SetFailCallback(FailFn cb) {
    std::lock_guard<std::mutex> lk(cbMx_);
    failCb_ = cb;
}

void Router::ResetStats() {
    stats_.up = 0;
    stats_.down = 0;
    stats_.conns = 0;
    stats_.failures = 0;
}

void Router::Register(socket_t s) {
    std::lock_guard<std::mutex> lk(socksMx_);
    activeSocks_.insert(s);
}

void Router::Unregister(socket_t s) {
    std::lock_guard<std::mutex> lk(socksMx_);
    activeSocks_.erase(s);
}

bool Router::Start(int httpPort, int socksPort, bool bindAll, std::wstring* err) {
    if (running_.load()) return true;
    in_addr bindAddr{};
    bindAddr.s_addr = bindAll ? htonl(INADDR_ANY) : htonl(INADDR_LOOPBACK);
    auto makeListen = [&](int port, socket_t* out) -> bool {
        socket_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == SOCK_INVALID) return false;
        int yes = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr = bindAddr;
        a.sin_port = htons((u_short)port);
        if (bind(s, (sockaddr*)&a, sizeof(a)) != 0) {
            SockClose(s);
            return false;
        }
        if (listen(s, SOMAXCONN) != 0) {
            SockClose(s);
            return false;
        }
        *out = s;
        return true;
    };
    if (!makeListen(httpPort, &httpListen_)) {
        if (err) *err = TrW(L"Nao foi possivel abrir a porta HTTP local ", L"Could not open the local HTTP port ") + std::to_wstring(httpPort) + TrW(L" (talvez ja esteja em uso).", L" (it may already be in use).");
        return false;
    }
    if (!makeListen(socksPort, &socksListen_)) {
        SockClose(httpListen_);
        if (err) *err = TrW(L"Nao foi possivel abrir a porta SOCKS local ", L"Could not open the local SOCKS port ") + std::to_wstring(socksPort) + TrW(L" (talvez ja esteja em uso).", L" (it may already be in use).");
        return false;
    }
    running_.store(true);
    httpThread_ = std::thread(&Router::AcceptLoop, this, httpListen_, true);
    socksThread_ = std::thread(&Router::AcceptLoop, this, socksListen_, false);
    std::string host = bindAll ? "0.0.0.0" : "127.0.0.1";
    Log("Router: listeners ativos em " + host + ":" + std::to_string(httpPort) + " (HTTP) e " + host + ":" + std::to_string(socksPort) + " (SOCKS5)");
    return true;
}

void Router::Stop() {
    if (!running_.exchange(false)) return;
    // acorda os accept loops
    if (httpListen_ != SOCK_INVALID) { shutdown(httpListen_, SD_BOTH); }
    if (socksListen_ != SOCK_INVALID) { shutdown(socksListen_, SD_BOTH); }
    if (httpThread_.joinable()) httpThread_.join();
    if (socksThread_.joinable()) socksThread_.join();
    SockClose(httpListen_);
    SockClose(socksListen_);
    // forca as ligacoes ativas a terminar (shutdown; o handler faz o close)
    {
        std::lock_guard<std::mutex> lk(socksMx_);
        for (socket_t s : activeSocks_) shutdown(s, SD_BOTH);
    }
    for (int i = 0; i < 30 && stats_.active.load() > 0; ++i) SleepMs(100);
    Log("Router: listeners parados");
}

void Router::AcceptLoop(socket_t ls, bool isHttp) {
    while (running_.load()) {
        int sr = SelectReadSock(ls, 300);
        if (!running_.load()) break;
        if (sr <= 0) continue;
        sockaddr_in ca{};
#ifdef _WIN32
        int cl = sizeof(ca);
#else
        socklen_t cl = sizeof(ca);
#endif
        socket_t c = accept(ls, (sockaddr*)&ca, &cl);
        if (c == SOCK_INVALID) continue;
        int nodelay = 1;
        setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char*)&nodelay, sizeof(nodelay));
        Register(c);
        std::thread([this, c, isHttp]() {
            if (isHttp) HandleHttp(c);
            else HandleSocks(c);
            Unregister(c);
            socket_t cs = c;
            SockClose(cs);
        }).detach();
    }
}

bool Router::OpenUpstream(const Route& r, const std::string& host, uint16_t port, socket_t* out, std::string* err) {
    socket_t up = SOCK_INVALID;
    auto failProxy = [&](const std::string& tag) {
        FailFn cb;
        {
            std::lock_guard<std::mutex> lk(cbMx_);
            cb = failCb_;
        }
        if (cb && !tag.empty()) cb(tag);
    };

    if (r.useProxy) {
        // .onion (servicos ocultos): so o proprio Tor resolve e chega la; o proxy HTTP
        // gratuito nao consegue. Encaminha-se directamente pelo Tor, sem proxy.
        std::string lh = Lower(host);
        if (lh.size() > 6 && lh.compare(lh.size() - 6, 6, ".onion") == 0) {
            if (r.torSocksPort <= 0) {
                if (err) *err = "Tor indisponivel para .onion";
                return false;
            }
            std::string e;
            up = SocksConnectRaw("127.0.0.1", (uint16_t)r.torSocksPort, r.torUser, r.torPass,
                                 host, port, kTorTimeoutMs, &e);
            if (up == SOCK_INVALID) {
                if (err) *err = "Tor nao ligou ao .onion: " + e;
                return false;
            }
            *out = up;
            return true;
        }
        if (r.proxy.host.empty() || r.proxy.port == 0) {
            if (err) *err = "sem proxy valido";
            return false; // fail-closed
        }
        if (r.proxyDirect) {
            // Perfil Portugal: Proton VPN -> proxy PT -> destino (sem Tor)
            up = TcpConnect(r.proxy.host, r.proxy.port, 12000);
            if (up == SOCK_INVALID) {
                if (err) *err = "ligacao direta ao proxy falhou";
                failProxy(r.proxy.Tag());
                return false;
            }
        } else {
            // Perfil Rotativo: Tor -> proxy mundial -> destino
            if (r.torSocksPort <= 0) {
                if (err) *err = "Tor indisponivel";
                return false;
            }
            std::string e;
            up = SocksConnectRaw("127.0.0.1", (uint16_t)r.torSocksPort, r.torUser, r.torPass,
                                 r.proxy.host, r.proxy.port, kTorTimeoutMs, &e);
            if (up == SOCK_INVALID) {
                if (err) *err = "Tor nao ligou ao proxy: " + e;
                failProxy(r.proxy.Tag());
                return false;
            }
        }
        std::string e;
        if (!HttpProxyTunnel(up, host, port, kProxyTimeoutMs, &e)) {
            CloseSocket(up);
            if (err) *err = "proxy recusou CONNECT: " + e;
            failProxy(r.proxy.Tag());
            return false;
        }
    } else {
        // Perfil Anonimo: Tor -> destino
        if (r.torSocksPort <= 0) {
            if (err) *err = "Tor indisponivel";
            return false;
        }
        std::string e;
        up = SocksConnectRaw("127.0.0.1", (uint16_t)r.torSocksPort, r.torUser, r.torPass,
                             host, port, kTorTimeoutMs, &e);
        if (up == SOCK_INVALID) {
            if (err) *err = "Tor nao ligou ao destino: " + e;
            failProxy("");
            return false;
        }
    }
    *out = up;
    return true;
}

namespace {

void Relay(socket_t client, socket_t remote, std::string initialToRemote,
           std::atomic<uint64_t>& up, std::atomic<uint64_t>& down) {
    if (!initialToRemote.empty()) {
        if (!SendAll(remote, initialToRemote.data(), initialToRemote.size())) return;
        up += initialToRemote.size();
    }
    bool cOpen = true, rOpen = true;
    char buf[16384];
    while (cOpen || rOpen) {
        bool cReady = false, rReady = false;
        int n = SelectPair(cOpen ? client : SOCK_INVALID, rOpen ? remote : SOCK_INVALID,
                           cReady, rReady, 1000);
        if (n < 0) break;
        if (n == 0) continue;
        if (cOpen && cReady) {
            int got = (int)recv(client, buf, sizeof(buf), 0);
            if (got > 0) {
                if (!SendAll(remote, buf, (size_t)got)) break;
                up += (uint64_t)got;
            } else {
                cOpen = false;
                shutdown(remote, SD_SEND);
            }
        }
        if (rOpen && rReady) {
            int got = (int)recv(remote, buf, sizeof(buf), 0);
            if (got > 0) {
                if (!SendAll(client, buf, (size_t)got)) break;
                down += (uint64_t)got;
            } else {
                rOpen = false;
                shutdown(client, SD_SEND);
            }
        }
    }
}

} // namespace

void Router::HandleHttp(socket_t c) {
    stats_.active++;
    stats_.conns++;
    bool ok = false;
    Route r;
    {
        std::lock_guard<std::mutex> lk(routeMx_);
        r = route_;
    }
    SetSocketTimeout(c, 30000, 30000);
    std::string header, leftover;
    if (ReadHttpHeader(c, header, leftover, 20000)) {
        std::string line = FirstLine(header);
        // METHOD TARGET HTTP/1.x
        size_t sp1 = line.find(' ');
        size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : line.find(' ', sp1 + 1);
        if (sp1 != std::string::npos && sp2 != std::string::npos) {
            std::string method = line.substr(0, sp1);
            std::string target = line.substr(sp1 + 1, sp2 - sp1 - 1);
            if (method == "CONNECT") {
                std::string host;
                uint16_t port = 0;
                if (!ParseHostPort(target, 443, &host, &port)) {
                    SendResp(c, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                } else {
                    socket_t up = SOCK_INVALID;
                    std::string e;
                    if (!OpenUpstream(r, host, port, &up, &e)) {
                        stats_.failures++;
                        Log("HTTP CONNECT " + target + " falhou: " + e);
                        SendResp(c, "HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    } else {
                        Register(up);
                        SetSocketTimeout(c, 0, 0);
                        SetSocketTimeout(up, 0, 0);
                        if (SendResp(c, "HTTP/1.1 200 Connection Established\r\nProxy-Agent: GunRoute\r\n\r\n")) {
                            Relay(c, up, leftover, stats_.up, stats_.down);
                            ok = true;
                        }
                        Unregister(up);
                        CloseSocket(up);
                    }
                }
            } else {
                // Pedido HTTP simples: alvo em forma absoluta http://host[:port]/caminho
                std::string low = LowerAscii(target);
                if (low.rfind("http://", 0) == 0) {
                    std::string rest = target.substr(7);
                    size_t slash = rest.find('/');
                    std::string hostport = (slash == std::string::npos) ? rest : rest.substr(0, slash);
                    std::string path = (slash == std::string::npos) ? "/" : rest.substr(slash);
                    std::string host;
                    uint16_t port = 0;
                    if (ParseHostPort(hostport, 80, &host, &port)) {
                        size_t eol = header.find('\n');
                        std::string restHdr = (eol == std::string::npos) ? std::string() : header.substr(eol + 1);
                        std::string reqHeader = method + " " + path + " " + line.substr(sp2 + 1) + "\r\n" + restHdr;
                        socket_t up = SOCK_INVALID;
                        std::string e;
                        if (!OpenUpstream(r, host, port, &up, &e)) {
                            stats_.failures++;
                            Log("HTTP " + method + " " + target + " falhou: " + e);
                            SendResp(c, "HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        } else {
                            Register(up);
                            SetSocketTimeout(c, 0, 0);
                            SetSocketTimeout(up, 0, 0);
                            Relay(c, up, reqHeader + leftover, stats_.up, stats_.down);
                            ok = true;
                            Unregister(up);
                            CloseSocket(up);
                        }
                    } else {
                        SendResp(c, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    }
                } else {
                    SendResp(c, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                }
            }
        }
    }
    (void)ok;
    stats_.active--;
}

void Router::HandleSocks(socket_t c) {
    stats_.active++;
    stats_.conns++;
    Route r;
    {
        std::lock_guard<std::mutex> lk(routeMx_);
        r = route_;
    }
    SetSocketTimeout(c, 30000, 30000);
    unsigned char hdr[2];
    if (!RecvExact(c, hdr, 2) || hdr[0] != 5) { stats_.active--; return; }
    int nm = hdr[1];
    std::vector<unsigned char> methods((size_t)nm);
    if (nm <= 0 || !RecvExact(c, methods.data(), (size_t)nm)) { stats_.active--; return; }
    bool noAuth = false;
    for (unsigned char m : methods) if (m == 0) noAuth = true;
    if (!noAuth) {
        unsigned char rep[2] = {5, 0xFF};
        SendAll(c, rep, 2);
        stats_.active--;
        return;
    }
    unsigned char mrep[2] = {5, 0};
    if (!SendAll(c, mrep, 2)) { stats_.active--; return; }

    // pedido: VER CMD RSV ATYP ADDR PORT(2)
    unsigned char req[4];
    if (!RecvExact(c, req, 4) || req[0] != 5) { stats_.active--; return; }
    if (req[1] != 1) {
        unsigned char rep[10] = {5, 7, 0, 1, 0, 0, 0, 0, 0, 0};
        SendAll(c, rep, 10);
        stats_.active--;
        return;
    }
    std::string host;
    if (req[3] == 1) {
        unsigned char ip[4];
        if (!RecvExact(c, ip, 4)) { stats_.active--; return; }
        char b[32];
        snprintf(b, sizeof(b), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        host = b;
    } else if (req[3] == 3) {
        unsigned char len = 0;
        if (!RecvExact(c, &len, 1)) { stats_.active--; return; }
        std::string h(len, '\0');
        if (len > 0 && !RecvExact(c, &h[0], len)) { stats_.active--; return; }
        host = h;
    } else if (req[3] == 4) {
        unsigned char ip[16];
        if (!RecvExact(c, ip, 16)) { stats_.active--; return; }
        char b[64];
        snprintf(b, sizeof(b), "%x:%x:%x:%x:%x:%x:%x:%x",
                 (ip[0] << 8) | ip[1], (ip[2] << 8) | ip[3], (ip[4] << 8) | ip[5], (ip[6] << 8) | ip[7],
                 (ip[8] << 8) | ip[9], (ip[10] << 8) | ip[11], (ip[12] << 8) | ip[13], (ip[14] << 8) | ip[15]);
        host = b;
    } else {
        unsigned char rep[10] = {5, 8, 0, 1, 0, 0, 0, 0, 0, 0};
        SendAll(c, rep, 10);
        stats_.active--;
        return;
    }
    unsigned char pb[2];
    if (!RecvExact(c, pb, 2)) { stats_.active--; return; }
    uint16_t port = (uint16_t)((pb[0] << 8) | pb[1]);

    socket_t up = SOCK_INVALID;
    std::string e;
    if (!OpenUpstream(r, host, port, &up, &e)) {
        stats_.failures++;
        Log("SOCKS5 " + host + ":" + std::to_string(port) + " falhou: " + e);
        unsigned char rep[10] = {5, 1, 0, 1, 0, 0, 0, 0, 0, 0};
        SendAll(c, rep, 10);
        stats_.active--;
        return;
    }
    Register(up);
    SetSocketTimeout(c, 0, 0);
    SetSocketTimeout(up, 0, 0);
    unsigned char rep[10] = {5, 0, 0, 1, 0, 0, 0, 0, 0, 0};
    if (SendAll(c, rep, 10)) Relay(c, up, "", stats_.up, stats_.down);
    Unregister(up);
    CloseSocket(up);
    stats_.active--;
}
