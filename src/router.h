// GunRoute - proxy local (HTTP 8080 + SOCKS5 1080) com cadeia configuravel
// Perfis:
//   0 Anonimo   : Tor -> destino (sem proxy, fail-closed)
//   1 Portugal  : proxy HTTP PT -> destino (direto, SEM Tor)
//   2 Rotativo  : Tor -> proxy HTTP mundial -> destino (fail-closed)
#pragma once
#include "util.h"
#include "proxypool.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>

struct Route {
    int profile = 0;            // 0 Anonimo, 1 Portugal, 2 Rotativo
    bool useProxy = false;      // true nos perfis Portugal e Rotativo
    bool proxyDirect = false;   // true no perfil Portugal (sem Tor)
    ProxyInfo proxy;            // proxy escolhido (quando useProxy)
    std::string torUser;        // credenciais SOCKS da sessao (IsolateSOCKSAuth)
    std::string torPass;
    int torSocksPort = 0;       // porta SOCKS local do Tor (0 = indisponivel)
};

struct RouterStats {
    std::atomic<uint64_t> up{0};
    std::atomic<uint64_t> down{0};
    std::atomic<uint64_t> conns{0};
    std::atomic<uint64_t> failures{0};
    std::atomic<int> active{0};
};

class Router {
public:
    // tag = proxy que falhou (vazio se a falha nao for atribuivel ao proxy)
    using FailFn = std::function<void(const std::string& tag)>;

    Router();
    ~Router();

    void SetRoute(const Route& r);
    Route route() const { return route_; }

    bool Start(int httpPort, int socksPort, bool bindAll, std::wstring* err);
    void Stop();
    bool running() const { return running_.load(); }

    void ResetStats();
    void SetFailCallback(FailFn cb);
    const RouterStats& stats() const { return stats_; }

private:
    void AcceptLoop(socket_t ls, bool isHttp);
    void HandleHttp(socket_t c);
    void HandleSocks(socket_t c);
    bool OpenUpstream(const Route& r, const std::string& host, uint16_t port, socket_t* out, std::string* err);
    void Register(socket_t s);
    void Unregister(socket_t s);

    Route route_;
    mutable std::mutex routeMx_;
    std::atomic<bool> running_{false};
    socket_t httpListen_ = SOCK_INVALID;
    socket_t socksListen_ = SOCK_INVALID;
    std::thread httpThread_;
    std::thread socksThread_;
    std::mutex socksMx_;
    std::set<socket_t> activeSocks_;
    RouterStats stats_;
    FailFn failCb_;
    std::mutex cbMx_;
};
