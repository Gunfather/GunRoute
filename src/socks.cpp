#include "socks.h"
#include <cstring>
#include <cstdio>

void CloseSocket(socket_t& s) {
    SockClose(s);
}

void SetSocketTimeout(socket_t s, int recvMs, int sendMs) {
#ifdef _WIN32
    DWORD r = (DWORD)recvMs, w = (DWORD)sendMs;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&r, sizeof(r));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&w, sizeof(w));
#else
    timeval r, w;
    r.tv_sec = recvMs / 1000;
    r.tv_usec = (recvMs % 1000) * 1000;
    w.tv_sec = sendMs / 1000;
    w.tv_usec = (sendMs % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &r, sizeof(r));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &w, sizeof(w));
#endif
}

static void SetNonBlocking(socket_t s, bool nb) {
#ifdef _WIN32
    u_long v = nb ? 1 : 0;
    ioctlsocket(s, FIONBIO, &v);
#else
    int fl = fcntl(s, F_GETFL, 0);
    if (fl < 0) return;
    if (nb) fl |= O_NONBLOCK; else fl &= ~O_NONBLOCK;
    fcntl(s, F_SETFL, fl);
#endif
}

int SelectReadSock(socket_t s, int timeoutMs) {
    if (s == SOCK_INVALID) return -1;
    fd_set rf;
    FD_ZERO(&rf);
    FD_SET(s, &rf);
    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
    int r = select(0, &rf, nullptr, nullptr, &tv);
#else
    int r = select(s + 1, &rf, nullptr, nullptr, &tv);
#endif
    if (r < 0) {
#ifndef _WIN32
        if (errno == EINTR) return 0;
#endif
        return -1;
    }
    return (r > 0 && FD_ISSET(s, &rf)) ? 1 : 0;
}

int SelectPair(socket_t a, socket_t b, bool& aReady, bool& bReady, int timeoutMs) {
    aReady = false;
    bReady = false;
    fd_set rf;
    FD_ZERO(&rf);
    if (a != SOCK_INVALID) FD_SET(a, &rf);
    if (b != SOCK_INVALID) FD_SET(b, &rf);
    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
    int r = select(0, &rf, nullptr, nullptr, &tv);
#else
    int mx = (a > b ? a : b);
    int r = select(mx + 1, &rf, nullptr, nullptr, &tv);
    if (r < 0 && errno == EINTR) r = 0;
#endif
    if (r <= 0) return r;
    if (a != SOCK_INVALID && FD_ISSET(a, &rf)) aReady = true;
    if (b != SOCK_INVALID && FD_ISSET(b, &rf)) bReady = true;
    return r;
}

static bool ConnectWithTimeout(socket_t s, const sockaddr* addr, int addrLen, int timeoutMs) {
    SetNonBlocking(s, true);
    int r = connect(s, addr, addrLen);
    if (r == 0) {
        SetNonBlocking(s, false);
        return true;
    }
#ifdef _WIN32
    int e = WSAGetLastError();
    if (e != WSAEWOULDBLOCK && e != WSAEINPROGRESS && e != WSAEINTR) {
        SetNonBlocking(s, false);
        return false;
    }
#else
    int e = errno;
    if (e != EINPROGRESS && e != EWOULDBLOCK && e != EINTR) {
        SetNonBlocking(s, false);
        return false;
    }
#endif
    fd_set wf, ef;
    FD_ZERO(&wf);
    FD_ZERO(&ef);
    FD_SET(s, &wf);
    FD_SET(s, &ef);
    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
    int sr = select(0, nullptr, &wf, &ef, &tv);
#else
    int sr = select(s + 1, nullptr, &wf, &ef, &tv);
#endif
    int soerr = -1;
#ifdef _WIN32
    int sl = sizeof(soerr);
    if (sr > 0) getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&soerr, &sl);
#else
    socklen_t sl = sizeof(soerr);
    if (sr > 0) getsockopt(s, SOL_SOCKET, SO_ERROR, &soerr, &sl);
#endif
    SetNonBlocking(s, false);
    return sr > 0 && soerr == 0;
}

socket_t TcpConnect(const std::string& host, uint16_t port, int timeoutMs) {
    addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    char portStr[16];
    snprintf(portStr, sizeof(portStr), "%u", (unsigned)port);
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), portStr, &hints, &res) != 0 || !res) return SOCK_INVALID;
    socket_t s = SOCK_INVALID;
    for (addrinfo* ai = res; ai; ai = ai->ai_next) {
        s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == SOCK_INVALID) continue;
        if (ConnectWithTimeout(s, ai->ai_addr, (int)ai->ai_addrlen, timeoutMs)) break;
        SockClose(s);
        s = SOCK_INVALID;
    }
    freeaddrinfo(res);
    return s;
}

bool SendAll(socket_t s, const void* data, size_t len) {
    const char* p = (const char*)data;
    size_t sent = 0;
    while (sent < len) {
        int chunk = (int)((len - sent) > 65536 ? 65536 : (len - sent));
#ifdef _WIN32
        int n = send(s, p + sent, chunk, 0);
#else
        ssize_t n = send(s, p + sent, (size_t)chunk, 0);
#endif
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}

bool RecvExact(socket_t s, void* data, size_t len) {
    char* p = (char*)data;
    size_t got = 0;
    while (got < len) {
#ifdef _WIN32
        int n = recv(s, p + got, (int)(len - got), 0);
#else
        ssize_t n = recv(s, p + got, len - got, 0);
#endif
        if (n <= 0) return false;
        got += (size_t)n;
    }
    return true;
}

bool Socks5Handshake(socket_t s, const std::string& user, const std::string& pass,
                     const std::string& host, uint16_t port, int timeoutMs, std::string* err) {
    auto fail = [&](const std::string& m) {
        if (err) *err = m;
        return false;
    };
    SetSocketTimeout(s, timeoutMs, timeoutMs);
    unsigned char buf[600];
    bool useAuth = !user.empty();
    size_t n = 0;
    buf[n++] = 0x05;
    if (useAuth) {
        buf[n++] = 0x02;
        buf[n++] = 0x00;
        buf[n++] = 0x02;
    } else {
        buf[n++] = 0x01;
        buf[n++] = 0x00;
    }
    if (!SendAll(s, buf, n)) return fail("falha a enviar saudacao SOCKS5");
    unsigned char rep[2];
    if (!RecvExact(s, rep, 2)) return fail("sem resposta SOCKS5");
    if (rep[0] != 0x05) return fail("versao SOCKS5 invalida");
    if (rep[1] == 0xFF) return fail("metodo SOCKS5 recusado");
    if (rep[1] == 0x02) {
        if (!useAuth || user.size() > 255 || pass.size() > 255) return fail("autenticacao SOCKS5 pedida sem credenciais");
        std::string auth;
        auth.push_back((char)0x01);
        auth.push_back((char)user.size());
        auth += user;
        auth.push_back((char)pass.size());
        auth += pass;
        if (!SendAll(s, auth.data(), auth.size())) return fail("falha a enviar autenticacao SOCKS5");
        unsigned char ar[2];
        if (!RecvExact(s, ar, 2)) return fail("sem resposta de autenticacao SOCKS5");
        if (ar[1] != 0x00) return fail("autenticacao SOCKS5 recusada");
    } else if (rep[1] != 0x00) {
        return fail("metodo SOCKS5 nao suportado");
    }

    // pedido CONNECT
    std::string req;
    req.push_back((char)0x05);
    req.push_back((char)0x01);
    req.push_back((char)0x00);
    in_addr a4;
    in6_addr a6;
    if (inet_pton(AF_INET, host.c_str(), &a4) == 1) {
        req.push_back((char)0x01);
        req.append((const char*)&a4, 4);
    } else if (inet_pton(AF_INET6, host.c_str(), &a6) == 1) {
        req.push_back((char)0x04);
        req.append((const char*)&a6, 16);
    } else {
        if (host.empty() || host.size() > 255) return fail("host invalido");
        req.push_back((char)0x03);
        req.push_back((char)host.size());
        req.append(host);
    }
    req.push_back((char)((port >> 8) & 0xFF));
    req.push_back((char)(port & 0xFF));
    if (!SendAll(s, req.data(), req.size())) return fail("falha a enviar pedido SOCKS5");
    unsigned char hdr[4];
    if (!RecvExact(s, hdr, 4)) return fail("sem resposta ao CONNECT SOCKS5");
    if (hdr[0] != 0x05) return fail("resposta SOCKS5 invalida");
    if (hdr[1] != 0x00) {
        char b[64];
        snprintf(b, sizeof(b), "SOCKS5 recusou a ligacao (codigo %u)", (unsigned)hdr[1]);
        return fail(b);
    }
    size_t addrLen = 0;
    if (hdr[3] == 0x01) addrLen = 4;
    else if (hdr[3] == 0x04) addrLen = 16;
    else if (hdr[3] == 0x03) {
        unsigned char l = 0;
        if (!RecvExact(s, &l, 1)) return fail("resposta SOCKS5 truncada");
        addrLen = l;
    } else {
        return fail("ATYP SOCKS5 invalido");
    }
    std::string rest(addrLen + 2, '\0');
    if (!RecvExact(s, &rest[0], rest.size())) return fail("resposta SOCKS5 truncada");
    SetSocketTimeout(s, 0, 0);
    return true;
}

socket_t SocksConnectRaw(const std::string& proxyHost, uint16_t proxyPort,
                         const std::string& user, const std::string& pass,
                         const std::string& destHost, uint16_t destPort,
                         int timeoutMs, std::string* err) {
    socket_t s = TcpConnect(proxyHost, proxyPort, timeoutMs);
    if (s == SOCK_INVALID) {
        if (err) *err = "nao foi possivel ligar ao proxy SOCKS " + proxyHost + ":" + std::to_string(proxyPort);
        return SOCK_INVALID;
    }
    if (!Socks5Handshake(s, user, pass, destHost, destPort, timeoutMs, err)) {
        CloseSocket(s);
        return SOCK_INVALID;
    }
    return s;
}

bool ReadHttpHeader(socket_t s, std::string& header, std::string& leftover, int timeoutMs, size_t maxBytes) {
    header.clear();
    leftover.clear();
    SetSocketTimeout(s, timeoutMs, timeoutMs);
    char buf[4096];
    size_t pos = std::string::npos;
    while (header.size() < maxBytes) {
#ifdef _WIN32
        int n = recv(s, buf, sizeof(buf), 0);
#else
        ssize_t n = recv(s, buf, sizeof(buf), 0);
#endif
        if (n <= 0) return false;
        header.append(buf, (size_t)n);
        size_t p1 = header.find("\r\n\r\n");
        size_t p2 = header.find("\n\n");
        if (p1 != std::string::npos) {
            pos = p1 + 4;
            break;
        }
        if (p2 != std::string::npos) {
            pos = p2 + 2;
            break;
        }
    }
    if (pos == std::string::npos) return false;
    leftover = header.substr(pos);
    header.resize(pos);
    return true;
}

bool HttpProxyTunnel(socket_t s, const std::string& host, uint16_t port, int timeoutMs, std::string* err) {
    char line[600];
    std::string hp = host + ":" + std::to_string((unsigned)port);
    snprintf(line, sizeof(line),
             "CONNECT %s HTTP/1.1\r\nHost: %s\r\nProxy-Connection: Keep-Alive\r\nUser-Agent: Mozilla/5.0\r\n\r\n",
             hp.c_str(), hp.c_str());
    SetSocketTimeout(s, timeoutMs, timeoutMs);
    if (!SendAll(s, line, strlen(line))) {
        if (err) *err = "falha a enviar CONNECT ao proxy";
        return false;
    }
    std::string hdr, extra;
    if (!ReadHttpHeader(s, hdr, extra, timeoutMs, 32768)) {
        if (err) *err = "sem resposta do proxy ao CONNECT";
        return false;
    }
    size_t sp = hdr.find(' ');
    int code = 0;
    if (sp != std::string::npos) code = atoi(hdr.c_str() + sp + 1);
    if (code < 200 || code >= 300) {
        if (err) *err = "proxy recusou CONNECT (HTTP " + std::to_string(code) + ")";
        return false;
    }
    SetSocketTimeout(s, 0, 0);
    return true;
}

bool RecvSome(socket_t s, std::string& out, size_t maxBytes, int timeoutMs, int* got) {
    int sr = SelectReadSock(s, timeoutMs);
    if (sr <= 0) {
        if (got) *got = 0;
        return false;
    }
    std::vector<char> buf(maxBytes);
#ifdef _WIN32
    int n = recv(s, buf.data(), (int)maxBytes, 0);
#else
    ssize_t n = recv(s, buf.data(), maxBytes, 0);
#endif
    if (got) *got = (int)n;
    if (n <= 0) return false;
    out.append(buf.data(), (size_t)n);
    return true;
}
