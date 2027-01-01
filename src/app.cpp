// GunRoute - implementacao da aplicacao
#include "app.h"
#include "geo.h"
#include "socks.h"
#include "upnp.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <iphlpapi.h>
#include <wininet.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#endif

namespace {

bool ValidPort(int p) { return p > 0 && p < 65536; }

// Aceita "host:porta" (com ou sem http:// e caminho opcional).
bool ParseManualProxy(const std::string& spec, std::string* host, uint16_t* port) {
    std::string s = Trim(spec);
    size_t scheme = s.find("://");
    if (scheme != std::string::npos) s = s.substr(scheme + 3);
    size_t slash = s.find('/');
    if (slash != std::string::npos) s = s.substr(0, slash);
    size_t colon = s.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= s.size()) return false;
    std::string h = Trim(s.substr(0, colon));
    std::string p = Trim(s.substr(colon + 1));
    if (h.empty() || h.size() > 120 || p.empty() || p.size() > 5) return false;
    for (char c : h) {
        unsigned char u = (unsigned char)c;
        if (!(isalnum(u) || c == '.' || c == '-' || c == '_')) return false;
    }
    if (p[0] == '0') return false;
    for (char c : p) if (c < '0' || c > '9') return false;
    int pv = atoi(p.c_str());
    if (pv < 1 || pv > 65535) return false;
    *host = h;
    *port = (uint16_t)pv;
    return true;
}

static std::wstring RealIpCachePath() { return JoinPath(LocalDataDir(), L"realip.txt"); }

} // namespace

// ------------------------------------------------------------------ Config

void Config::Load() {
    EnsureDir(LocalDataDir());
    std::string data = ReadFileUtf8(App::ConfigPath());
    for (const std::string& raw : SplitLines(data)) {
        std::string line = Trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = Trim(line.substr(0, eq));
        std::string v = Trim(line.substr(eq + 1));
        int iv = atoi(v.c_str());
        if (k == "profile") profile = std::max(0, std::min(3, iv));
        else if (k == "lang") lang = std::max(0, std::min(2, iv));
        else if (k == "vpn") vpn = std::max(0, std::min(2, iv));
        else if (k == "proxyMode") proxyMode = std::max(0, std::min(1, iv));
        else if (k == "proxyManual") {
            std::string ph; uint16_t pp = 0;
            if (ParseManualProxy(v, &ph, &pp)) proxyManual = ph + ":" + std::to_string(pp);
        }
        else if (k == "httpPort") { if (ValidPort(iv)) httpPort = iv; }
        else if (k == "socksPort") { if (ValidPort(iv)) socksPort = iv; }
        else if (k == "torSocksPort") { if (ValidPort(iv)) torSocksPort = iv; }
        else if (k == "torControlPort") { if (ValidPort(iv)) torControlPort = iv; }
        else if (k == "rotationMinutes") { if (iv >= 1 && iv <= 1440) rotationMinutes = iv; }
        else if (k == "autostart") autostart = (iv != 0);
        else if (k == "systemProxy") systemProxy = (iv != 0);
        else if (k == "bindAll") bindAll = (iv != 0);
    }
}

void Config::Save() const {
    EnsureDir(LocalDataDir());
    char buf[1024];
    snprintf(buf, sizeof(buf),
             "# GunRoute - configuracao\n"
             "profile=%d\n"
             "lang=%d\n"
             "vpn=%d\n"
             "proxyMode=%d\n"
             "proxyManual=%s\n"
             "httpPort=%d\n"
             "socksPort=%d\n"
             "torSocksPort=%d\n"
             "torControlPort=%d\n"
             "rotationMinutes=%d\n"
             "autostart=%d\n"
             "systemProxy=%d\n"
             "bindAll=%d\n",
             profile, lang, vpn, proxyMode, proxyManual.c_str(), httpPort, socksPort, torSocksPort, torControlPort, rotationMinutes, autostart ? 1 : 0, systemProxy ? 1 : 0, bindAll ? 1 : 0);
    WriteFileUtf8(App::ConfigPath(), buf);
}

// ------------------------------------------------------------------ helpers

std::wstring App::LogPath() { return JoinPath(LocalDataDir(), L"gunroute.log"); }
std::wstring App::ConfigPath() { return JoinPath(LocalDataDir(), L"config.ini"); }

static bool HttpGetViaRoute(const Route& r, const std::string& url, std::string* body, int* httpStatus) {
    // url: http://host[:port]/path
    std::string rest = url;
    if (rest.rfind("http://", 0) != 0) return false;
    rest = rest.substr(7);
    size_t slash = rest.find('/');
    std::string hostport = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    std::string path = (slash == std::string::npos) ? "/" : rest.substr(slash);
    std::string host = hostport;
    uint16_t port = 80;
    size_t colon = hostport.rfind(':');
    if (colon != std::string::npos && hostport.find(':') == colon) {
        host = hostport.substr(0, colon);
        int p = atoi(hostport.c_str() + colon + 1);
        if (p > 0 && p < 65536) port = (uint16_t)p;
    }
    socket_t s = SOCK_INVALID;
    std::string e;
    if (r.useProxy) {
        if (r.proxy.host.empty() || r.proxy.port == 0) return false;
        if (r.proxyDirect) {
            s = TcpConnect(r.proxy.host, r.proxy.port, 12000);
            if (s == SOCK_INVALID) return false;
        } else {
            if (r.torSocksPort <= 0) return false;
            s = SocksConnectRaw("127.0.0.1", (uint16_t)r.torSocksPort, r.torUser, r.torPass,
                                r.proxy.host, r.proxy.port, 30000, &e);
            if (s == SOCK_INVALID) return false;
        }
        if (!HttpProxyTunnel(s, host, port, 20000, &e)) { CloseSocket(s); return false; }
    } else {
        if (r.torSocksPort <= 0) return false;
        s = SocksConnectRaw("127.0.0.1", (uint16_t)r.torSocksPort, r.torUser, r.torPass,
                            host, port, 30000, &e);
        if (s == SOCK_INVALID) return false;
    }
    SetSocketTimeout(s, 20000, 20000);
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + hostport +
                      "\r\nUser-Agent: GunRoute/1.0\r\nAccept: application/json\r\nConnection: close\r\n\r\n";
    if (!SendAll(s, req.data(), req.size())) { CloseSocket(s); return false; }
    std::string resp;
    char buf[4096];
    for (;;) {
        int n = (int)recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        resp.append(buf, (size_t)n);
        if (resp.size() > 65536) break;
    }
    CloseSocket(s);
    size_t he = resp.find("\r\n\r\n");
    if (he == std::string::npos) return false;
    std::string statusLine = resp.substr(0, resp.find("\r\n"));
    if (httpStatus) {
        size_t sp = statusLine.find(' ');
        *httpStatus = (sp == std::string::npos) ? 0 : atoi(statusLine.c_str() + sp + 1);
    }
    *body = resp.substr(he + 4);
    return !body->empty();
}

bool App::QueryExitInfo(const Route& r, std::wstring* ip, std::wstring* cc, std::wstring* isp) {
    ip->clear(); cc->clear(); isp->clear();
    std::string body;
    int status = 0;
    const char* lang = (g_lang == 1) ? "en" : "pt-BR";
    std::string url = std::string("http://ip-api.com/json/?fields=status,countryCode,query,isp&lang=") + lang;
    if (!HttpGetViaRoute(r, url, &body, &status))
        return false;
    std::string st, q, c, i;
    JsonGetString(body, "status", &st);
    JsonGetString(body, "query", &q);
    JsonGetString(body, "countryCode", &c);
    JsonGetString(body, "isp", &i);
    if (st != "success" || q.empty()) return false;
    *ip = U2W(q);
    *cc = U2W(c);
    *isp = U2W(i);
    return true;
}

// Ge localiza o IP de saida de um proxy diretamente (sem passar pela cadeia).
static bool LookupIpGeo(const std::string& ip, std::string* cc, std::string* isp) {
    cc->clear(); isp->clear();
    int status = 0;
    std::string body = HttpGet("http://ip-api.com/json/" + ip + "?fields=status,countryCode,query,isp", 8, &status, true);
    std::string st, c, i;
    JsonGetString(body, "status", &st);
    JsonGetString(body, "countryCode", &c);
    JsonGetString(body, "isp", &i);
    if (st != "success") return false;
    *cc = c;
    *isp = i;
    return true;
}

std::wstring App::ChooseProvider(int profile) const {
    Config c = config();
    bool manual = (c.proxyMode == 1);
    if (profile == 1) return manual ? TrW(L"Proxy manual", L"Manual proxy") : TrW(L"Proxy PT", L"PT proxy");
    if (profile == 3) return TrW(L"Ultra: Proxy + Tor + Proxy", L"Ultra: Proxy + Tor + Proxy");
    // 0 Mundial e 2 Rotativo: Tor + proxy (o IP de saida e sempre o do proxy)
    if (profile != 1) return manual ? TrW(L"Tor + Proxy manual", L"Tor + manual proxy") : TrW(L"Tor + Proxy", L"Tor + proxy");
    return L"Tor";
}

// ------------------------------------------------------------------ ciclo de vida

bool App::Init() {
    ApplySystemProxy(false);
    EnsureDir(LocalDataDir());
    cfg_.Load();
    g_lang = (ResolveLang(cfg_.lang) == 1) ? 1 : 0;
    {
        std::string cached = Trim(ReadFileUtf8(RealIpCachePath()));
        if (!cached.empty() && cached.size() <= 64) {
            realIp_ = U2W(cached);
            realIpKnown_ = true;
        }
    }
    InitLog(LogPath());
    Log("=== GunRoute iniciado ===");
    pool_.LoadCache();

    std::wstring err;
    if (!router_.Start(cfg_.httpPort, cfg_.socksPort, cfg_.bindAll, &err)) {
        Log("Router Start falhou: " + W2U(err));
        std::lock_guard<std::mutex> lk(stMx_);
        state_ = ST_ERROR;
        error_ = err;
    }
    router_.SetFailCallback([this](const std::string& tag) { OnRouterFail(tag); });

    {
        std::lock_guard<std::mutex> lk(stMx_);
        protonDetected_ = DetectProton();
        anyVpnDetected_ = protonDetected_ || DetectAnyVpn();
        realIpAt_ = NowUnix();
    }
    worker_ = std::thread(&App::WorkerLoop, this);
    Post([this]() { FetchRealIp(); });
    return true;
}

void App::Shutdown() {
    ApplySystemProxy(false);
    {
        std::lock_guard<std::mutex> lk(stMx_);
        gen_++;
        state_ = ST_DISCONNECTED;
    }
    router_.SetRoute(Route{});
    tor_.Stop();
    {
        std::lock_guard<std::mutex> lk(qMx_);
        workerStop_ = true;
    }
    qCv_.notify_all();
    if (worker_.joinable()) worker_.join();
    router_.Stop();
    Log("=== GunRoute terminado ===");
}

void App::Post(std::function<void()> fn) {
    {
        std::lock_guard<std::mutex> lk(qMx_);
        if (workerStop_) return;
        q_.push_back(std::move(fn));
    }
    qCv_.notify_one();
}

void App::WorkerLoop() {
    for (;;) {
        std::function<void()> fn;
        {
            std::unique_lock<std::mutex> lk(qMx_);
            qCv_.wait(lk, [this]() { return workerStop_ || !q_.empty(); });
            if (workerStop_ && q_.empty()) return;
            fn = std::move(q_.front());
            q_.pop_front();
        }
        fn();
    }
}

Config App::config() const {
    std::lock_guard<std::mutex> lk(cfgMx_);
    return cfg_;
}

void App::ApplySystemProxy(bool on) {
#ifdef _WIN32
    std::wstring backup = JoinPath(LocalDataDir(), L"sysproxy_backup.txt");
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings", 0,
                      KEY_QUERY_VALUE | KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return;
    if (!on && !FileExistsW(backup)) { RegCloseKey(k); return; }
    auto readStr = [&](const wchar_t* name) -> std::wstring {
        wchar_t buf[1024]; DWORD sz = sizeof(buf); DWORD type = 0;
        if (RegQueryValueExW(k, name, nullptr, &type, (BYTE*)buf, &sz) == ERROR_SUCCESS && type == REG_SZ && sz >= 2)
            return std::wstring(buf, sz / sizeof(wchar_t) - 1);
        return L"";
    };
    auto readDword = [&](const wchar_t* name) -> DWORD {
        DWORD v = 0, sz = sizeof(v), type = 0;
        if (RegQueryValueExW(k, name, nullptr, &type, (BYTE*)&v, &sz) == ERROR_SUCCESS && type == REG_DWORD) return v;
        return 0;
    };
    if (on) {
        if (!FileExistsW(backup)) {
            std::string b = "enable=" + std::to_string((int)readDword(L"ProxyEnable")) + "\nserver=" +
                            W2U(readStr(L"ProxyServer")) + "\noverride=" + W2U(readStr(L"ProxyOverride")) + "\n";
            WriteFileUtf8(backup, b);
        }
        Config c = config();
        DWORD en = 1;
        RegSetValueExW(k, L"ProxyEnable", 0, REG_DWORD, (const BYTE*)&en, sizeof(en));
        std::wstring srv = L"127.0.0.1:" + std::to_wstring(c.httpPort);
        RegSetValueExW(k, L"ProxyServer", 0, REG_SZ, (const BYTE*)srv.c_str(), (DWORD)((srv.size() + 1) * sizeof(wchar_t)));
        std::wstring ov = L"localhost;127.*;10.*;172.16.*;172.17.*;172.18.*;172.19.*;172.20.*;172.21.*;172.22.*;172.23.*;172.24.*;172.25.*;172.26.*;172.27.*;172.28.*;172.29.*;172.30.*;172.31.*;192.168.*;<local>";
        RegSetValueExW(k, L"ProxyOverride", 0, REG_SZ, (const BYTE*)ov.c_str(), (DWORD)((ov.size() + 1) * sizeof(wchar_t)));
    } else {
        std::string b = ReadFileUtf8(backup);
        int prevEn = 0; std::string prevSrv, prevOv;
        for (const std::string& raw : SplitLines(b)) {
            std::string line = Trim(raw);
            if (line.rfind("enable=", 0) == 0) prevEn = atoi(line.c_str() + 7);
            else if (line.rfind("server=", 0) == 0) prevSrv = line.substr(7);
            else if (line.rfind("override=", 0) == 0) prevOv = line.substr(9);
        }
        DWORD pe = (DWORD)(prevEn ? 1 : 0);
        RegSetValueExW(k, L"ProxyEnable", 0, REG_DWORD, (const BYTE*)&pe, sizeof(pe));
        if (!prevSrv.empty()) { std::wstring w = U2W(prevSrv); RegSetValueExW(k, L"ProxyServer", 0, REG_SZ, (const BYTE*)w.c_str(), (DWORD)((w.size() + 1) * sizeof(wchar_t))); }
        else RegDeleteValueW(k, L"ProxyServer");
        if (!prevOv.empty()) { std::wstring w = U2W(prevOv); RegSetValueExW(k, L"ProxyOverride", 0, REG_SZ, (const BYTE*)w.c_str(), (DWORD)((w.size() + 1) * sizeof(wchar_t))); }
        else RegDeleteValueW(k, L"ProxyOverride");
        DeleteFileW(backup.c_str());
    }
    RegCloseKey(k);
    InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
#else
    (void)on;
#endif
}

void App::ApplyAutostart(bool on) {
#ifdef _WIN32
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return;
    if (on) {
        std::wstring exe = JoinPath(ExeDir(), L"GunRoute.exe");
        std::wstring val = L"\"" + exe + L"\" --tray";
        RegSetValueExW(k, L"GunRoute", 0, REG_SZ, (const BYTE*)val.c_str(),
                       (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, L"GunRoute");
    }
    RegCloseKey(k);
#elif defined(__APPLE__)
    const char* home = getenv("HOME");
    if (!home) return;
    std::wstring exe = JoinPath(ExeDir(), L"GunRoute");
    std::wstring dir = JoinPath(U2W(home), L"Library/LaunchAgents");
    std::wstring file = JoinPath(dir, L"com.gunroute.app.plist");
    if (!on) { std::remove(W2U(file).c_str()); return; }
    EnsureDir(dir);
    std::string exeU = W2U(exe);
    std::string plist =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\"><dict>\n"
        "  <key>Label</key><string>com.gunroute.app</string>\n"
        "  <key>ProgramArguments</key><array><string>" + exeU + "</string><string>--tray</string></array>\n"
        "  <key>RunAtLoad</key><true/>\n"
        "</dict></plist>\n";
    WriteFileUtf8(file, plist);
#else
    const char* home = getenv("HOME");
    if (!home) { const char* xdg = getenv("XDG_CONFIG_HOME"); if (!xdg) return; home = xdg; }
    std::wstring base = getenv("XDG_CONFIG_HOME") ? U2W(getenv("XDG_CONFIG_HOME")) : JoinPath(U2W(home), L".config");
    std::wstring dir = JoinPath(base, L"autostart");
    std::wstring file = JoinPath(dir, L"gunroute.desktop");
    if (!on) { std::remove(W2U(file).c_str()); return; }
    EnsureDir(dir);
    std::string exeU = W2U(JoinPath(ExeDir(), L"GunRoute"));
    std::string desk =
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=GunRoute\n"
        "Comment=GunRoute\n"
        "Exec=\"" + exeU + "\" --tray\n"
        "Terminal=false\n"
        "X-GNOME-Autostart-enabled=true\n";
    WriteFileUtf8(file, desk);
#endif
}

void App::ApplyConfig(const Config& c) {
    Config old = config();
    {
        std::lock_guard<std::mutex> lk(cfgMx_);
        cfg_ = c;
        cfg_.profile = old.profile; // perfil muda-se com SelectProfile
    }
    g_lang = (ResolveLang(cfg_.lang) == 1) ? 1 : 0;
    c.Save();
    if (c.autostart != old.autostart) ApplyAutostart(c.autostart);
    if (c.systemProxy != old.systemProxy || c.httpPort != old.httpPort) {
        bool conn;
        { std::lock_guard<std::mutex> lk(stMx_); conn = (state_ == ST_CONNECTED); }
        ApplySystemProxy(conn && c.systemProxy);
    }
    if (c.httpPort != old.httpPort || c.socksPort != old.socksPort || c.bindAll != old.bindAll) {
        router_.Stop();
        std::wstring err;
        if (!router_.Start(c.httpPort, c.socksPort, c.bindAll, &err)) {
            Log("Router restart falhou: " + W2U(err));
            tor_.Stop();
            std::lock_guard<std::mutex> lk(stMx_);
            state_ = ST_ERROR;
            error_ = err;
        }
    }
}

void App::SetNotify(NotifyFn cb) {
    std::lock_guard<std::mutex> lk(cbMx_);
    notify_ = std::move(cb);
}

// ------------------------------------------------------------------ controlo

bool App::DetectProton() {
#ifdef _WIN32
    ULONG size = 0;
    GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, nullptr, &size);
    if (size == 0) return false;
    std::vector<unsigned char> buf(size);
    PIP_ADAPTER_ADDRESSES addrs = (PIP_ADAPTER_ADDRESSES)buf.data();
    if (GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, addrs, &size) != NO_ERROR) return false;
    for (PIP_ADAPTER_ADDRESSES a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        std::wstring d = LowerW(a->Description ? a->Description : L"");
        std::wstring f = LowerW(a->FriendlyName ? a->FriendlyName : L"");
        if (d.find(L"proton") != std::wstring::npos || f.find(L"proton") != std::wstring::npos) return true;
    }
    return false;
#else
    struct ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return false;
    bool found = false;
    for (struct ifaddrs* a = ifs; a; a = a->ifa_next) {
        if (!a->ifa_name || !(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
        std::string n = Lower(std::string(a->ifa_name));
        if (n.find("proton") != std::string::npos) { found = true; break; }
    }
    freeifaddrs(ifs);
    return found;
#endif
}

bool App::DetectAnyVpn() {
    static const wchar_t* kw[] = { L"vpn", L"wireguard", L"openvpn", L"wintun", L"nordlynx", L"mullvad",
                                   L"tailscale", L"proton", L"tap-", L"tunnel", L"tun", L"wg" };
#ifdef _WIN32
    ULONG size = 0;
    GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, nullptr, &size);
    if (size == 0) return false;
    std::vector<unsigned char> buf(size);
    PIP_ADAPTER_ADDRESSES addrs = (PIP_ADAPTER_ADDRESSES)buf.data();
    if (GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, addrs, &size) != NO_ERROR) return false;
    for (PIP_ADAPTER_ADDRESSES a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        std::wstring d = LowerW(a->Description ? a->Description : L"");
        std::wstring f = LowerW(a->FriendlyName ? a->FriendlyName : L"");
        for (const wchar_t* k : kw) {
            if (d.find(k) != std::wstring::npos || f.find(k) != std::wstring::npos) return true;
        }
    }
    return false;
#else
    struct ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return false;
    bool found = false;
    for (struct ifaddrs* a = ifs; a; a = a->ifa_next) {
        if (!a->ifa_name || !(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
        std::string n = Lower(std::string(a->ifa_name));
        for (const wchar_t* k : kw) {
            std::string ks = Lower(W2U(k));
            if (n.find(ks) != std::string::npos) { found = true; break; }
        }
        if (found) break;
    }
    freeifaddrs(ifs);
    return found;
#endif
}

void App::FetchRealIp() {
    int status = 0;
    std::string body = HttpGet("http://ip-api.com/json/?fields=status,countryCode,query,isp,as", 8, &status, true);
    std::string q, st, isp, as;
    JsonGetString(body, "query", &q);
    JsonGetString(body, "status", &st);
    JsonGetString(body, "isp", &isp);
    JsonGetString(body, "as", &as);
    if (st == "success" && !q.empty()) {
        // IP real do ISP = IP do router (UPnP IGD). Se a consulta direta der outro IP,
        // esse e o IP publico da VPN (Proton ou outra) e mostra-se no passo VPN da cadeia.
        std::string upip;
        bool upOk = UpnpGetExternalIp(&upip) && !upip.empty();
        std::wstring qw = U2W(q);
        std::wstring upw = upOk ? U2W(upip) : L"";
        Log("FetchRealIp: direto=" + q + " router=" + (upOk ? upip : std::string("-")) +
            " vpnDetetada=" + std::string((protonDetected_ || anyVpnDetected_) ? "sim" : "nao"));
        std::wstring toCache;
        {
            std::lock_guard<std::mutex> lk(stMx_);
            if (upOk) {
                if (realIp_ != upw || !realIpKnown_) toCache = upw;
                realIp_ = upw;
                realIpKnown_ = true;
                if (qw != upw) { vpnIp_ = qw; vpnIpKnown_ = true; }
                else { vpnIp_.clear(); vpnIpKnown_ = false; }
            } else if (protonDetected_ || anyVpnDetected_) {
                vpnIp_ = qw;
                vpnIpKnown_ = true;
                // cache contaminado com o IP da VPN de uma versao anterior: descartar
                if (realIpKnown_ && realIp_ == qw) { realIp_.clear(); realIpKnown_ = false; }
            } else {
                if (realIp_ != qw || !realIpKnown_) toCache = qw;
                realIp_ = qw;
                realIpKnown_ = true;
                vpnIp_.clear();
                vpnIpKnown_ = false;
            }
        }
        if (!toCache.empty()) WriteFileUtf8(RealIpCachePath(), W2U(toCache));
    } else {
        Log("FetchRealIp falhou (status HTTP " + std::to_string(status) + ")");
    }
}

UiSnapshot App::Snapshot() const {
    UiSnapshot s;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        s.state = state_;
        s.bootstrap = bootstrap_;
        s.stage = stage_;
        s.error = error_;
        s.exitIp = exitIp_;
        s.exitCountry = exitCountry_;
        s.exitCc = exitCc_;
        s.exitProvider = exitProvider_;
        s.realIp = realIpKnown_ ? realIp_ : vpnIp_;
        s.realIpKnown = realIpKnown_ || vpnIpKnown_;
        s.realIpIsVpn = !realIpKnown_ && vpnIpKnown_;
        s.protonDetected = protonDetected_;
        s.anyVpnDetected = anyVpnDetected_;
        s.connectedAt = connectedAt_;
        s.proxyTag = proxyTag_;
        s.entryProxyTag = entryTag_;
        s.vpnIp = vpnIpKnown_ ? vpnIp_ : L"";
        s.torExitIp = torExitIp_;
        s.torRunning = torRunning_;
    }
    Config c = config();
    s.profile = c.profile;
    s.lang = c.lang;
    s.vpn = c.vpn;
    s.proxyMode = c.proxyMode;
    s.proxyManual = U2W(c.proxyManual);
    s.httpPort = c.httpPort;
    s.socksPort = c.socksPort;
    s.torSocksPort = c.torSocksPort;
    s.torControlPort = c.torControlPort;
    s.rotationMinutes = c.rotationMinutes;
    s.autostart = c.autostart;
    s.systemProxy = c.systemProxy;
    s.bindAll = c.bindAll;
    s.proxyCount = pool_.Count();
    s.proxyCountPT = pool_.CountPT();
    const RouterStats& st = router_.stats();
    s.up = st.up.load();
    s.down = st.down.load();
    s.conns = st.conns.load();
    s.failures = st.failures.load();
    s.active = st.active.load();
    return s;
}

void App::Tick() {
    tickCount_++;
    if (tickCount_ % 5 == 0) {
        bool p = DetectProton();
        bool a = p || DetectAnyVpn();
        std::lock_guard<std::mutex> lk(stMx_);
        protonDetected_ = p;
        anyVpnDetected_ = a;
    }
    long long now = (long long)NowUnix();
    bool needRealIp = false;
    bool needRotate = false;
    Config cfg = config();
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (now - realIpAt_ >= 300) {
            realIpAt_ = now;
            needRealIp = true;
        }
        if (state_ == ST_CONNECTED && (cfg.profile == 2 || cfg.profile == 3) && cfg.rotationMinutes > 0 &&
            connectedAt_ > 0 && now - connectedAt_ >= (long long)cfg.rotationMinutes * 60) {
            needRotate = true;
        }
    }
    if (needRealIp) Post([this]() { FetchRealIp(); });
    if (needRotate && !rotating_.exchange(true)) {
        Post([this]() {
            int g;
            { std::lock_guard<std::mutex> lk(stMx_); g = gen_; }
            DoRotate(false, "", g);
            rotating_ = false;
        });
    }
}

void App::Connect() {
    int g = 0;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (state_ == ST_CONNECTED || state_ == ST_CONNECTING) return;
        g = ++gen_;
        state_ = ST_CONNECTING;
        bootstrap_ = 0;
        stage_ = TrW(L"A preparar...", L"Preparing...");
        error_.clear();
        exitIp_.clear();
        exitCountry_.clear();
        exitCc_.clear();
        exitProvider_.clear();
        connectedAt_ = 0;
        proxyTag_.clear(); entryTag_.clear(); torExitIp_.clear();
    }
    Log("Connect pedido (perfil " + std::to_string(config().profile) + ")");
    Post([this, g]() { DoConnect(g); });
    RefreshRealIp(); // atualizar o IP da VPN mostrado na cadeia
}

void App::Disconnect() {
    {
        std::lock_guard<std::mutex> lk(stMx_);
        gen_++;
        state_ = ST_DISCONNECTED;
        bootstrap_ = 0;
        stage_.clear();
        error_.clear();
        exitIp_.clear();
        exitCountry_.clear();
        exitCc_.clear();
        exitProvider_.clear();
        connectedAt_ = 0;
        proxyTag_.clear(); entryTag_.clear(); torExitIp_.clear();
    }
    rotating_ = false;
    router_.SetRoute(Route{});
    tor_.Stop();
    {
        std::lock_guard<std::mutex> lk(stMx_);
        torRunning_ = false;
    }
    ApplySystemProxy(false);
    Log("Desligado");
}

void App::Toggle() {
    AppState st;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        st = state_;
    }
    if (st == ST_CONNECTED || st == ST_CONNECTING) Disconnect();
    else Connect();
}

void App::SelectProfile(int profile) {
    profile = std::max(0, std::min(3, profile));
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(cfgMx_);
        if (cfg_.profile != profile) {
            cfg_.profile = profile;
            changed = true;
        }
    }
    if (!changed) return;
    config().Save();
    AppState st;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        st = state_;
    }
    Log("Perfil alterado para " + std::to_string(profile));
    if (st == ST_CONNECTED || st == ST_CONNECTING) {
        Disconnect();
        Connect();
    } else if (st == ST_ERROR) {
        ApplySystemProxy(false);
        std::lock_guard<std::mutex> lk(stMx_);
        state_ = ST_DISCONNECTED;
        error_.clear();
    }
}

void App::SetStage(int gen, const std::wstring& stage, int bootstrap) {
    std::lock_guard<std::mutex> lk(stMx_);
    if (gen_ != gen) return;
    stage_ = stage;
    bootstrap_ = std::max(0, std::min(100, bootstrap));
}

void App::FailConnect(int gen, const std::wstring& msg, bool stopChain) {
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (gen_ != gen) return;
        state_ = ST_ERROR;
        error_ = msg;
        stage_.clear();
        bootstrap_ = 0;
        exitIp_.clear();
        exitCountry_.clear();
        exitCc_.clear();
        exitProvider_.clear();
        connectedAt_ = 0;
        proxyTag_.clear(); entryTag_.clear(); torExitIp_.clear();
        torRunning_ = tor_.IsRunning();
    }
    if (stopChain) {
        router_.SetRoute(Route{});
        tor_.Stop();
        std::lock_guard<std::mutex> lk(stMx_);
        torRunning_ = false;
    }
    // Fail-closed: em erro mantem-se o proxy do sistema a apontar para o tunel local
    // (nunca se larga o utilizador para a VPN/direto). So Disconnect/Shutdown repoe.
    Log("Falha: " + W2U(msg));
    NotifyFn cb;
    { std::lock_guard<std::mutex> lk(cbMx_); cb = notify_; }
    if (cb) cb(L"GunRoute", msg);
}

void App::DoConnect(int gen) {
    auto ok = [this, gen]() {
        std::lock_guard<std::mutex> lk(stMx_);
        return gen_ == gen;
    };
    Config cfg = config();
    int profile = cfg.profile;
    std::string user = RandomHex(8), pass = RandomHex(8);
    Route r;
    r.profile = profile;
    r.torUser = user;
    r.torPass = pass;
    ProxyInfo pr;
    std::string entryProxy; // modo Ultra: proxy de entrada do Tor

    if (profile == 1) {
        // Portugal: Proton VPN -> proxy PT -> destino (SEM Tor)
        if (tor_.IsRunning()) tor_.Stop();
        {
            std::lock_guard<std::mutex> lk(stMx_);
            torRunning_ = false;
        }
        bool have = false;
        if (cfg.proxyMode == 1) {
            std::string mh;
            uint16_t mp = 0;
            if (!ParseManualProxy(cfg.proxyManual, &mh, &mp)) {
                FailConnect(gen, TrW(L"Proxy manual invalido. Abra Definicoes e indique host:porta (ex.: 1.2.3.4:8080).",
                                     L"Invalid manual proxy. Open Settings and enter host:port (e.g. 1.2.3.4:8080)."), false);
                return;
            }
            pr.host = mh;
            pr.port = mp;
            pr.cc = "PT";
            have = true;
        } else {
            SetStage(gen, TrW(L"A obter proxies portugueses...", L"Fetching Portuguese proxies..."), 20);
            for (;;) {
                if (!ok()) return;
                have = pool_.PickValidated(true, false, 0, "", "", "", 4, &pr);
                if (have) break;
                pool_.Refresh(true, false, 0, "", "", [this, gen](int done, int total) {
                    int pct = total > 0 ? 20 + (done * 70) / total : 20;
                    SetStage(gen, TrW(L"A testar proxies portugueses... ", L"Testing Portuguese proxies... ") + std::to_wstring(done) + L"/" + std::to_wstring(total), pct);
                });
                if (!ok()) return;
                have = pool_.Pick(true, "", &pr);
                if (have) break;
                SetStage(gen, TrW(L"A procura de proxies portugueses...", L"Looking for Portuguese proxies..."), 90);
                SleepMs(2500);
            }
        }
        r.useProxy = true;
        r.proxyDirect = true;
        r.proxy = pr;
        r.torSocksPort = 0;
    } else {
        // Anonimo / Rotativo: Tor obrigatorio
        std::wstring exe = JoinPath(JoinPath(ExeDir(), L"tor"),
#ifdef _WIN32
                                    L"tor.exe");
#else
                                    L"tor");
#endif
        std::wstring torDir = JoinPath(ExeDir(), L"tor");
        std::wstring dataDir = JoinPath(LocalDataDir(), L"tor-data");
        std::wstring geoDir = JoinPath(ExeDir(), L"data");
        if (!FileExistsW(exe)) {
            FailConnect(gen, TrW(L"Tor nao encontrado em ", L"Tor was not found at ") + exe + TrW(L". Reinstale a aplicacao.", L". Please reinstall the application."), false);
            return;
        }
        // Modo Ultra: escolher um proxy HTTP gratuito de entrada (validado diretamente)
        // e arrancar o Tor atraves dele. Se nao houver intermediario funcional, Tor direto.
        std::wstring terr;
        auto torProgress = [this, gen](int p) { SetStage(gen, TrW(L"A iniciar Tor...", L"Starting Tor..."), p); };
        bool started = false;
        std::string entryExclude;
        bool poolRefreshed = false;
        int entryAttempts = (profile == 3) ? 2 : 0;
        for (int attempt = 0; attempt < entryAttempts && !started; ++attempt) {
            ProxyInfo ep;
            bool ehave = pool_.PickValidated(false, false, 0, "", "", entryExclude, 4, &ep);
            if (!ehave && !poolRefreshed) {
                poolRefreshed = true;
                pool_.Refresh(false, false, 0, "", "", [this, gen](int done, int total) {
                    SetStage(gen, TrW(L"A validar proxy de entrada... ", L"Validating entry proxy... ") + std::to_wstring(done) + L"/" + std::to_wstring(total), 0);
                });
                if (!ok()) return;
                ehave = pool_.PickValidated(false, false, 0, "", "", entryExclude, 4, &ep);
            }
            if (!ehave) break;
            std::string cand = ep.Tag();
            entryExclude = cand;
            SetStage(gen, TrW(L"A iniciar Tor pelo proxy de entrada...", L"Starting Tor through the entry proxy..."), 0);
            terr.clear();
            started = tor_.Start(exe, torDir, dataDir, geoDir, cfg.torSocksPort, cfg.torControlPort,
                                 torProgress, &terr, cand);
            if (!ok()) { tor_.Stop(); return; }
            if (started) {
                entryProxy = cand;
            } else {
                Log("proxy de entrada falhou (" + cand + "); a tentar outro");
                tor_.Stop();
            }
        }
        if (profile == 3 && !started && entryProxy.empty()) {
            Log("Ultra: sem proxy de entrada funcional; Tor direto");
        }
        if (!started) {
            SetStage(gen, TrW(L"A iniciar Tor diretamente...", L"Starting Tor directly..."), 0);
            terr.clear();
            started = tor_.Start(exe, torDir, dataDir, geoDir, cfg.torSocksPort, cfg.torControlPort,
                                 torProgress, &terr);
        }
        if (!started) {
            if (!ok()) return;
            std::wstring tail = tor_.LogTail();
            FailConnect(gen, TrW(L"Falha ao iniciar Tor: ", L"Failed to start Tor: ") + terr + (tail.empty() ? L"" : L"\n" + tail), true);
            return;
        }
        if (!ok()) { tor_.Stop(); return; }
        {
            std::lock_guard<std::mutex> lk(stMx_);
            torRunning_ = true;
        }
        r.torSocksPort = tor_.socksPort();
        if (profile != 1) {
            // Mundial (0) e Rotativo (2): Tor + proxy mundial obrigatorio (fail-closed)
            bool have = false;
            if (cfg.proxyMode == 1) {
                std::string mh;
                uint16_t mp = 0;
                if (!ParseManualProxy(cfg.proxyManual, &mh, &mp)) {
                    FailConnect(gen, TrW(L"Proxy manual invalido. Abra Definicoes e indique host:porta (ex.: 1.2.3.4:8080).",
                                         L"Invalid manual proxy. Open Settings and enter host:port (e.g. 1.2.3.4:8080)."), true);
                    return;
                }
                pr.host = mh;
                pr.port = mp;
                have = true;
            } else {
                SetStage(gen, TrW(L"A validar proxies gratuitos via Tor...", L"Validating free proxies through Tor..."), 100);
                have = pool_.PickValidated(false, true, tor_.socksPort(), user, pass, "", 2, &pr);
                if (!have) {
                    pool_.Refresh(false, true, tor_.socksPort(), user, pass,
                                  [this, gen](int done, int total) {
                                      SetStage(gen, TrW(L"A validar proxies gratuitos via Tor... ", L"Validating free proxies through Tor... ") + std::to_wstring(done) + L"/" + std::to_wstring(total), 100);
                                  });
                    if (!ok()) return;
                    have = pool_.PickValidated(false, true, tor_.socksPort(), user, pass, "", 2, &pr);
                }
            }
            if (have) {
                r.useProxy = true;
                r.proxyDirect = false;
                r.proxy = pr;
            } else {
                // Nenhum proxy gratuito funcional: sai pelo proprio Tor (nunca direto).
                r.useProxy = false;
                Log("sem proxy gratuito valido; a sair pelo Tor");
            }
        }
    }

    if (!ok()) {
        if (profile != 1) tor_.Stop();
        return;
    }
    router_.SetRoute(r);
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (r.useProxy) {
            exitIp_ = U2W(r.proxy.host);
            proxyTag_ = U2W(r.proxy.Tag());
        } else {
            exitIp_.clear();
            proxyTag_.clear();
        }
        torExitIp_.clear();
    }
    SetStage(gen, TrW(L"A confirmar o proxy de saida...", L"Checking the exit proxy..."), 100);
    std::wstring ip, cc, isp;
    bool qi = false;
    if (r.useProxy) {
        // O IP de saida e o do proxy (ultima camada da cadeia).
        ip = U2W(r.proxy.host);
        std::string gcc, gisp;
        if (LookupIpGeo(r.proxy.host, &gcc, &gisp)) { cc = U2W(gcc); isp = U2W(gisp); }
        qi = true;
    } else {
        qi = QueryExitInfo(r, &ip, &cc, &isp);
    }
    std::wstring provider = ChooseProvider(profile);
    // IP de cada fase (cadeia lateral): no modo Anonimo o IP do Tor e o proprio IP de saida;
    // no Rotativo consulta-se o Tor sem proxy para mostrar o IP dessa camada.
    std::wstring torIp;
    if (profile != 1 && tor_.IsRunning()) {
        Route rt = r;
        rt.useProxy = false;
        ProxyInfo none;
        rt.proxy = none;
        std::wstring tc, ti;
        QueryExitInfo(rt, &torIp, &tc, &ti);
        if (!ok()) return;
    }
    bool stale = false;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (gen_ != gen) {
            stale = true;
        } else {
            if (qi) {
                exitIp_ = ip;
                exitCountry_ = CountryNameW(W2U(cc));
                exitCc_ = cc;
            } else {
                exitIp_.clear();
                exitCountry_.clear();
                exitCc_.clear();
            }
            exitProvider_ = provider;
            torExitIp_ = torIp;
            error_.clear();
            stage_.clear();
            bootstrap_ = 100;
            state_ = ST_CONNECTED;
            connectedAt_ = NowUnix();
            proxyTag_ = r.useProxy ? U2W(r.proxy.Tag()) : L"";
            entryTag_ = entryProxy.empty() ? L"" : U2W(entryProxy);
            torRunning_ = tor_.IsRunning();
        }
    }
    if (stale) {
        // Desligado ou substituido durante a ligacao: fail-closed
        router_.SetRoute(Route{});
        tor_.Stop();
        return;
    }
    if (cfg.systemProxy) ApplySystemProxy(true);
    Log("Ligado: perfil=" + std::to_string(profile) + " ip=" + W2U(exitIp_) +
        (r.useProxy ? " proxy=" + r.proxy.Tag() : "") +
        (entryProxy.empty() ? "" : " entrada=" + entryProxy));
    NotifyFn cb;
    { std::lock_guard<std::mutex> lk(cbMx_); cb = notify_; }
    if (cb) cb(L"GunRoute", TrW(L"Protecao ativa - ", L"Protection active - ") + exitIp_);
    (void)isp;
}

void App::Rotate() {
    if (rotating_.exchange(true)) return;
    AppState st;
    int g;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        st = state_;
        g = gen_;
    }
    if (st != ST_CONNECTED) {
        rotating_ = false;
        return;
    }
    Log("Rotacao manual pedida");
    Post([this, g]() {
        DoRotate(false, "", g);
        rotating_ = false;
    });
}

void App::OnRouterFail(const std::string& tag) {
    if (tag.empty()) return;
    Post([this, tag]() {
        AppState st;
        int g;
        std::wstring curTag;
        int profile;
        {
            std::lock_guard<std::mutex> lk(stMx_);
            st = state_;
            g = gen_;
            curTag = proxyTag_;
            profile = -1;
        }
        Config cfg = config();
        profile = cfg.profile;
        if (st != ST_CONNECTED) return;
        if (curTag != U2W(tag)) return;
        if (rotating_.exchange(true)) return;
        Log("Proxy falhou: " + tag + " - a tentar substituir");
        DoRotate(true, tag, g);
        rotating_ = false;
    });
}

void App::DoRotate(bool fromFailure, const std::string& failedTag, int gen) {
    auto ok = [this, gen]() {
        std::lock_guard<std::mutex> lk(stMx_);
        return gen_ == gen && state_ == ST_CONNECTED;
    };
    if (!ok()) return;
    Config cfg = config();
    bool manual = (cfg.proxyMode == 1);
    if (fromFailure && !failedTag.empty() && !manual) pool_.MarkBad(failedTag);
    Route cur = router_.route();
    // Todos os perfis saem por um proxy (nunca diretamente pelo Tor ou pela VPN).
    // Portugal (1): VPN -> proxy PT -> destino. Mundial (0) e Rotativo (2): VPN -> Tor -> proxy -> destino.
    bool requirePT = (cur.profile == 1);
    bool viaTor = (cur.profile != 1);
    ProxyInfo pr;
    bool have = false;
    if (manual) {
        if (fromFailure) {
            FailConnect(gen, TrW(L"O proxy manual falhou. Ligacao terminada por seguranca (fail-closed).",
                                 L"The manual proxy failed. Connection closed for safety (fail-closed)."), true);
            return;
        }
        std::string mh;
        uint16_t mp = 0;
        if (!ParseManualProxy(cfg.proxyManual, &mh, &mp)) {
            FailConnect(gen, TrW(L"Proxy manual invalido nas definicoes. Corrija ou mude para Automatico.",
                                 L"Invalid manual proxy in Settings. Fix it or switch to Automatic."), true);
            return;
        }
        pr.host = mh;
        pr.port = mp;
        pr.cc = requirePT ? "PT" : "";
        have = true;
    } else {
        // Rotativo/Portugal automatico: nunca desiste nem desliga o proxy do sistema
        // (fail-closed). Continua a procurar e a validar proxies ate haver um.
        bool firstTry = true;
        for (;;) {
            if (!ok()) return;
            if (!firstTry) {
                if (viaTor) tor_.NewNym();
                pool_.Refresh(requirePT, viaTor, tor_.socksPort(), cur.torUser, cur.torPass, nullptr);
                if (!ok()) return;
            }
            if (firstTry) have = pool_.PickValidated(requirePT, viaTor, tor_.socksPort(), cur.torUser, cur.torPass, cur.proxy.Tag(), 4, &pr); else have = pool_.Pick(requirePT, cur.proxy.Tag(), &pr);
            if (have) break;
            if (firstTry) {
                std::lock_guard<std::mutex> lk(stMx_);
                exitIp_.clear();
                exitCountry_.clear();
                exitCc_.clear();
                proxyTag_.clear();
            }
            firstTry = false;
            SleepMs(2500);
        }
    }
    if (viaTor) tor_.NewNym();
    if (!ok()) return;
    Route r = cur;
    r.proxy = pr;
    router_.SetRoute(r);
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (gen_ == gen && state_ == ST_CONNECTED) proxyTag_ = U2W(pr.Tag());
    }
    bool stale2 = false;
    {
        std::lock_guard<std::mutex> lk(stMx_);
        if (gen_ != gen || state_ != ST_CONNECTED) {
            stale2 = true;
        } else {
            proxyTag_ = U2W(pr.Tag());
            connectedAt_ = NowUnix();
        }
    }
    if (stale2) {
        router_.SetRoute(Route{});
        return;
    }
    {
        // O IP de saida e o do proxy (ultima camada da cadeia).
        std::string gcc, gisp;
        std::wstring country, ccw;
        if (LookupIpGeo(pr.host, &gcc, &gisp)) { ccw = U2W(gcc); country = CountryNameW(gcc); }
        std::wstring torIp;
        if (viaTor) {
            Route rt = r;
            rt.useProxy = false;
            ProxyInfo none;
            rt.proxy = none;
            std::wstring tc, ti;
            QueryExitInfo(rt, &torIp, &tc, &ti);
        }
        std::lock_guard<std::mutex> lk(stMx_);
        if (gen_ != gen || state_ != ST_CONNECTED) return;
        exitIp_ = U2W(pr.host);
        exitCc_ = ccw;
        exitCountry_ = country;
        torExitIp_ = torIp;
        exitProvider_ = ChooseProvider(cur.profile);
    }
    Log("Novo IP (perfil " + std::to_string(cur.profile) + "): " + W2U(exitIp_) + " proxy=" + pr.Tag());
}

void App::RefreshRealIp() {
    {
        std::lock_guard<std::mutex> lk(stMx_);
        realIpAt_ = NowUnix();
    }
    Post([this]() { FetchRealIp(); });
}
