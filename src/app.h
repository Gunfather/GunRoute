// GunRoute - estado da aplicacao, configuracao e orquestracao da cadeia
#pragma once
#include "util.h"
#include "router.h"
#include "torcontrol.h"
#include "proxypool.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

struct Config {
    int profile = 0;          // 0 Anonimo/Mundial, 1 Portugal, 2 Rotativo, 3 Ultra anonimato
    int lang = 0;             // 0 automatico, 1 Portugues, 2 English
    int vpn = 0;              // escolha do utilizador: 0 Proton VPN, 1 Outra VPN, 2 Sem VPN
    int proxyMode = 0;        // escolha do utilizador: 0 Automatico (listas gratis), 1 Manual
    std::string proxyManual;  // "host:porta" quando proxyMode == 1
    int httpPort = 8080;
    int socksPort = 1080;
    int torSocksPort = 19050;
    int torControlPort = 19051;
    int rotationMinutes = 5;  // Rotativo
    bool autostart = false;
    bool systemProxy = true;  // configurar o proxy HTTP do sistema enquanto ligado
    bool bindAll = false;     // escutar em 0.0.0.0 (acesso LAN/WSL2); por defeito loopback apenas

    void Load();
    void Save() const;
};

enum AppState {
    ST_DISCONNECTED = 0,
    ST_CONNECTING = 1,
    ST_CONNECTED = 2,
    ST_ERROR = 3,
};

struct UiSnapshot {
    AppState state = ST_DISCONNECTED;
    int profile = 0;
    int lang = 0;
    int vpn = 0;
    int proxyMode = 0;
    std::wstring proxyManual;
    int bootstrap = 0;
    std::wstring stage;
    std::wstring error;
    std::wstring exitIp;
    std::wstring exitCountry;
    std::wstring exitCc;
    std::wstring exitProvider;
    std::wstring realIp;
    bool realIpKnown = false;
    bool realIpIsVpn = false; // true: ainda nao conhecemos o IP real do ISP, so o da VPN
    bool protonDetected = false;
    bool anyVpnDetected = false;
    int proxyCount = 0;
    int proxyCountPT = 0;
    int httpPort = 8080;
    int socksPort = 1080;
    int torSocksPort = 19050;
    int torControlPort = 19051;
    int rotationMinutes = 5;
    bool autostart = false;
    bool systemProxy = true;
    bool bindAll = false;
    long long connectedAt = 0;
    uint64_t up = 0;
    uint64_t down = 0;
    uint64_t conns = 0;
    uint64_t failures = 0;
    int active = 0;
    bool torRunning = false;
    std::wstring proxyTag;
    std::wstring entryProxyTag;
    std::wstring vpnIp;
    std::wstring torExitIp;
};

class App {
public:
    using NotifyFn = std::function<void(const std::wstring& title, const std::wstring& msg)>;

    bool Init();
    void Shutdown();

    Config config() const;
    void ApplyConfig(const Config& c);

    void Connect();
    void Disconnect();
    void Toggle();
    void Rotate();
    void SelectProfile(int profile);
    void RefreshRealIp();

    UiSnapshot Snapshot() const;
    void Tick();
    void SetNotify(NotifyFn cb);

    static std::wstring LogPath();
    static std::wstring ConfigPath();

private:
    void DoConnect(int gen);
    void DoRotate(bool fromFailure, const std::string& failedTag, int gen);
    void Post(std::function<void()> fn);
    void WorkerLoop();
    void SetStage(int gen, const std::wstring& stage, int bootstrap);
    void FailConnect(int gen, const std::wstring& msg, bool stopChain);
    void OnRouterFail(const std::string& tag);
    void FetchRealIp();
    bool DetectProton();
    bool DetectAnyVpn();
    void ApplyAutostart(bool on);
    void ApplySystemProxy(bool on);
    bool QueryExitInfo(const Route& r, std::wstring* ip, std::wstring* cc, std::wstring* isp);
    std::wstring ChooseProvider(int profile) const;

    mutable std::mutex stMx_;
    AppState state_ = ST_DISCONNECTED;
    int gen_ = 0;
    int bootstrap_ = 0;
    std::wstring stage_;
    std::wstring error_;
    std::wstring exitIp_, exitCountry_, exitCc_, exitProvider_;
    std::wstring realIp_;
    bool realIpKnown_ = false;
    std::wstring vpnIp_;
    bool vpnIpKnown_ = false;
    long long realIpAt_ = 0;
    bool protonDetected_ = false;
    bool anyVpnDetected_ = false;
    long long connectedAt_ = 0;
    std::wstring proxyTag_;
    std::wstring entryTag_;
    std::wstring torExitIp_;
    bool torRunning_ = false;
    std::atomic<bool> rotating_{false};

    mutable std::mutex cfgMx_;
    Config cfg_;

    Router router_;
    TorControl tor_;
    ProxyPool pool_;

    mutable std::mutex qMx_;
    std::condition_variable qCv_;
    std::deque<std::function<void()>> q_;
    std::thread worker_;
    bool workerStop_ = false;

    std::mutex cbMx_;
    NotifyFn notify_;
    int tickCount_ = 0;
};
