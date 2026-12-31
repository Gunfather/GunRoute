// GunRoute - pool de proxies HTTP gratuitos (validados) para os modos Rotativo e Portugal
#include "proxypool.h"
#include "socks.h"
#include <algorithm>
#include <atomic>
#include <random>
#include <set>
#include <thread>

static std::string ProxyCachePath() {
    return W2U(JoinPath(LocalDataDir(), L"proxies.txt"));
}

static bool ParseHostPort(const std::string& raw, ProxyInfo* out) {
    std::string s = Trim(raw);
    if (s.empty() || s[0] == '#') return false;
    size_t p = s.rfind(':');
    if (p == std::string::npos || p == 0) return false;
    std::string host = s.substr(0, p);
    std::string port = s.substr(p + 1);
    if (host.find(':') != std::string::npos) return false; // IPv6 nao suportado aqui
    for (char c : host) {
        if (!((c >= '0' && c <= '9') || c == '.')) return false;
    }
    if (port.empty() || port.size() > 5) return false;
    int v = atoi(port.c_str());
    if (v < 1 || v > 65535) return false;
    out->host = host;
    out->port = (uint16_t)v;
    return true;
}

static void AddCandidatesFromText(const std::string& body, const std::string& cc,
                                  std::vector<ProxyInfo>& out, std::set<std::string>& seen, size_t maxTake) {
    size_t taken = 0;
    for (const auto& line : SplitLines(body)) {
        if (taken >= maxTake) break;
        std::string s = Trim(line);
        if (s.empty()) continue;
        std::string r = Lower(s);
        if (r.rfind("http://", 0) == 0) s = s.substr(7);
        else if (s.find("://") != std::string::npos) continue;
        size_t slash = s.find('/');
        if (slash != std::string::npos) s = s.substr(0, slash);
        ProxyInfo p;
        if (!ParseHostPort(s, &p)) continue;
        p.cc = cc;
        std::string tag = p.Tag() + "|" + cc;
        if (!seen.insert(tag).second) continue;
        out.push_back(p);
        taken++;
    }
}

static void AddCandidatesFromGeonode(const std::string& body, const std::string& cc,
                                     std::vector<ProxyInfo>& out, std::set<std::string>& seen) {
    size_t pos = 0;
    while (true) {
        std::string ip, port;
        size_t ipAt = 0, portAt = 0;
        std::string patIp = "\"ip\"";
        size_t p = body.find(patIp, pos);
        if (p == std::string::npos) break;
        if (!JsonGetString(body, "ip", &ip, p)) { pos = p + 4; continue; }
        size_t p2 = body.find("\"port\"", p);
        if (p2 == std::string::npos) break;
        if (!JsonGetString(body, "port", &port, p2)) { pos = p2 + 6; continue; }
        (void)ipAt; (void)portAt;
        ProxyInfo pi;
        if (ParseHostPort(ip + ":" + port, &pi)) {
            pi.cc = cc;
            std::string tag = pi.Tag() + "|" + cc;
            if (seen.insert(tag).second) out.push_back(pi);
        }
        pos = p2 + 6;
    }
}

void ProxyPool::LoadCache() {
    std::lock_guard<std::mutex> lk(m_);
    list_.clear();
    std::string data = ReadFileUtf8(JoinPath(LocalDataDir(), L"proxies.txt"));
    for (const auto& line : SplitLines(data)) {
        std::string s = Trim(line);
        if (s.empty()) continue;
        std::string cc;
        size_t bar = s.find('|');
        if (bar != std::string::npos) { cc = s.substr(bar + 1); s = s.substr(0, bar); }
        ProxyInfo p;
        if (!ParseHostPort(s, &p)) continue;
        p.cc = (cc == "PT") ? "PT" : "";
        bool dup = false;
        for (const auto& e : list_) if (e.host == p.host && e.port == p.port && e.cc == p.cc) { dup = true; break; }
        if (!dup) list_.push_back(p);
    }
    Log("pool: cache carregada com " + std::to_string(list_.size()) + " proxies");
}

void ProxyPool::SaveCache() {
    std::vector<ProxyInfo> copy;
    {
        std::lock_guard<std::mutex> lk(m_);
        copy = list_;
    }
    std::string out;
    for (const auto& p : copy) {
        out += p.host + ":" + std::to_string(p.port) + "|" + p.cc + "\n";
    }
    EnsureDir(LocalDataDir());
    WriteFileUtf8(JoinPath(LocalDataDir(), L"proxies.txt"), out);
}

static bool LooksPublicIp(const std::string& s) {
    int v[4] = {0, 0, 0, 0}, n = 0, cur = 0;
    bool digit = false;
    for (char ch : s) {
        if (ch >= '0' && ch <= '9') { cur = cur * 10 + (ch - '0'); if (cur > 255) return false; digit = true; }
        else if (ch == '.') { if (!digit || n >= 3) return false; v[n++] = cur; cur = 0; digit = false; }
        else return false;
    }
    if (!digit || n != 3) return false;
    v[3] = cur;
    if (v[0] == 0 || v[0] == 10 || v[0] == 127 || v[0] >= 224) return false;
    if (v[0] == 192 && v[1] == 168) return false;
    if (v[0] == 172 && v[1] >= 16 && v[1] <= 31) return false;
    if (v[0] == 169 && v[1] == 254) return false;
    if (v[0] == 100 && v[1] >= 64 && v[1] <= 127) return false;
    return true;
}

// Passo 2: exige dados reais a passar pelo proxy (HTTP absolute-form -> IP de saida em JSON).
static bool ValidateData(const ProxyInfo& p, bool viaTor, int torSocksPort,
                         const std::string& user, const std::string& pass) {
    socket_t s = SOCK_INVALID;
    if (viaTor) {
        s = SocksConnectRaw("127.0.0.1", (uint16_t)torSocksPort, user, pass,
                            p.host, p.port, 6000, nullptr);
    } else {
        s = TcpConnect(p.host, p.port, 3000);
    }
    if (s == SOCK_INVALID) return false;
    SetSocketTimeout(s, 5000, 3500);
    std::string req = "GET http://ip-api.com/json/?fields=status,query HTTP/1.1\r\nHost: ip-api.com\r\n"
                      "User-Agent: GunRoute/1.0\r\nAccept: application/json\r\nConnection: close\r\n\r\n";
    bool ok = SendAll(s, req.data(), req.size());
    std::string resp;
    if (ok) {
        char buf[2048];
        for (;;) {
            int n = (int)recv(s, buf, sizeof(buf), 0);
            if (n <= 0) break;
            resp.append(buf, (size_t)n);
            if (resp.size() > 8192) break;
        }
    }
    CloseSocket(s);
    if (!ok || resp.empty()) return false;
    size_t he = resp.find("\r\n\r\n");
    if (he == std::string::npos) return false;
    std::string body = resp.substr(he + 4);
    if (resp.find(" 200 ") == std::string::npos) return false;
    std::string st, q;
    JsonGetString(body, "status", &st);
    JsonGetString(body, "query", &q);
    return st == "success" && LooksPublicIp(q);
}

bool ProxyPool::Validate(const ProxyInfo& p, bool viaTor, int torSocksPort,
                         const std::string& user, const std::string& pass) const {
    socket_t s = SOCK_INVALID;
    if (viaTor) {
        s = SocksConnectRaw("127.0.0.1", (uint16_t)torSocksPort, user, pass,
                            p.host, p.port, 6000, nullptr);
    } else {
        s = TcpConnect(p.host, p.port, 3000);
    }
    if (s == SOCK_INVALID) return false;
    bool ok = HttpProxyTunnel(s, "www.example.com", 443, 5000, nullptr);
    CloseSocket(s);
    if (!ok) return false;
    return ValidateData(p, viaTor, torSocksPort, user, pass);
}

int ProxyPool::Refresh(bool requirePT, bool viaTor, int torSocksPort,
                       const std::string& torUser, const std::string& torPass, ProgressFn progress) {
    std::vector<ProxyInfo> fetched;
    std::set<std::string> seen;
    const std::string cc = requirePT ? "PT" : "";
    int sourcesOk = 0;

    if (requirePT) {
        int st = 0;
        std::string b = HttpGet("https://raw.githubusercontent.com/proxifly/free-proxy-list/main/proxies/countries/PT/data.txt", 12, &st);
        if (!b.empty()) { AddCandidatesFromText(b, "PT", fetched, seen, 40); sourcesOk++; }
        b = HttpGet("https://proxylist.geonode.com/api/proxy-list?limit=100&page=1&sort_by=lastChecked&sort_type=desc&protocols=http&country=PT", 12, &st);
        if (!b.empty()) { AddCandidatesFromGeonode(b, "PT", fetched, seen); sourcesOk++; }
    } else {
        const char* urls[] = {
            "https://raw.githubusercontent.com/TheSpeedX/PROXY-List/master/http.txt",
            "https://raw.githubusercontent.com/monosans/proxy-list/main/proxies/http.txt",
            "https://api.proxyscrape.com/v4/free-proxy-list/get?request=display_proxies&protocol=http&proxy_format=ipport&format=text",
            "https://raw.githubusercontent.com/proxifly/free-proxy-list/main/proxies/protocols/http/data.txt",
            "https://raw.githubusercontent.com/clarketm/proxy-list/master/proxy-list-raw.txt",
            "https://openproxylist.xyz/http.txt",
        };
        for (const char* u : urls) {
            int st = 0;
            std::string b = HttpGet(u, 12, &st);
            if (!b.empty()) {
                AddCandidatesFromText(b, "", fetched, seen, 400);
                sourcesOk++;
            } else {
                Log(std::string("pool: fonte falhou (") + std::to_string(st) + ") " + u);
            }
        }
        int st = 0;
        std::string b = HttpGet("https://proxylist.geonode.com/api/proxy-list?limit=100&page=1&sort_by=lastChecked&sort_type=desc&protocols=http", 12, &st);
        if (!b.empty()) { AddCandidatesFromGeonode(b, "", fetched, seen); sourcesOk++; }
    }

    // Junta cache do mesmo ambito (para sobreviver a falhas de rede).
    std::vector<ProxyInfo> cachedScope;
    {
        std::lock_guard<std::mutex> lk(m_);
        for (const auto& p : list_) {
            if (requirePT ? (p.cc == "PT") : p.cc.empty()) cachedScope.push_back(p);
        }
    }
    for (const auto& p : cachedScope) {
        std::string tag = p.Tag() + "|" + p.cc;
        if (seen.insert(tag).second) fetched.push_back(p);
    }

    static std::mutex rngMx;
    static std::mt19937 rng(1337u ^ (unsigned)NowMs());
    {
        std::lock_guard<std::mutex> lk(rngMx);
        std::shuffle(fetched.begin(), fetched.end(), rng);
    }

    size_t maxTest = requirePT ? 30 : (viaTor ? 80 : 60);
    if (fetched.size() > maxTest) fetched.resize(maxTest);
    int total = (int)fetched.size();
    if (total == 0) {
        Log(std::string("pool: sem candidatos (fontes=") + std::to_string(sourcesOk) + ")");
        return 0;
    }

    std::atomic<int> next(0);
    std::atomic<int> done(0);
    std::vector<ProxyInfo> good;
    std::mutex goodMx;
    int nThreads = std::min(viaTor ? 24 : 12, total);
    const size_t kEnough = 8;
    std::vector<std::thread> threads;
    for (int t = 0; t < nThreads; t++) {
        threads.emplace_back([&]() {
            for (;;) {
                {
                    std::lock_guard<std::mutex> lk(goodMx);
                    if (good.size() >= kEnough) break;
                }
                int i = next.fetch_add(1);
                if (i >= total) break;
                bool ok = Validate(fetched[i], viaTor, torSocksPort, torUser, torPass);
                int d = done.fetch_add(1) + 1;
                if (progress) progress(d, total);
                if (ok) {
                    std::lock_guard<std::mutex> lk(goodMx);
                    good.push_back(fetched[i]);
                }
            }
        });
    }
    for (auto& th : threads) th.join();

    {
        std::lock_guard<std::mutex> lk(m_);
        std::vector<ProxyInfo> kept;
        for (const auto& p : list_) {
            bool scope = requirePT ? (p.cc == "PT") : p.cc.empty();
            if (!scope) kept.push_back(p);
        }
        // resultados validados mantem a ordem de candidatos
        for (const auto& c : fetched) {
            for (const auto& g : good) {
                if (g.host == c.host && g.port == c.port && g.cc == c.cc) { kept.push_back(g); break; }
            }
        }
        list_.swap(kept);
    }
    SaveCache();
    std::string msg = std::string("pool: ") + (requirePT ? "PT " : "mundo ") + std::to_string(good.size()) + "/" +
                      std::to_string(total) + " validos (fontes=" + std::to_string(sourcesOk) + ")";
    Log(msg);
    return (int)good.size();
}

bool ProxyPool::Pick(bool requirePT, const std::string& excludeTag, ProxyInfo* out) {
    std::lock_guard<std::mutex> lk(m_);
    std::vector<const ProxyInfo*> cand;
    for (const auto& p : list_) {
        if (requirePT ? (p.cc == "PT") : p.cc.empty()) {
            if (!excludeTag.empty() && p.Tag() == excludeTag) continue;
            cand.push_back(&p);
        }
    }
    if (cand.empty()) return false;
    static std::mt19937 rng((unsigned)NowMs() ^ 0x9e3779b9u);
    std::uniform_int_distribution<size_t> dist(0, cand.size() - 1);
    const ProxyInfo* p = cand[dist(rng)];
    if (out) *out = *p;
    return true;
}

bool ProxyPool::PickValidated(bool requirePT, bool viaTor, int torSocksPort,
                              const std::string& torUser, const std::string& torPass,
                              const std::string& excludeTag, int maxTries, ProxyInfo* out) {
    for (int attempt = 0; attempt < maxTries; attempt++) {
        ProxyInfo cand;
        if (!Pick(requirePT, excludeTag, &cand)) return false;
        if (Validate(cand, viaTor, torSocksPort, torUser, torPass)) {
            if (out) *out = cand;
            return true;
        }
        MarkBad(cand.Tag());
    }
    return false;
}

void ProxyPool::MarkBad(const std::string& tag) {
    {
        std::lock_guard<std::mutex> lk(m_);
        list_.erase(std::remove_if(list_.begin(), list_.end(),
            [&](const ProxyInfo& p) { return p.Tag() == tag; }), list_.end());
    }
    SaveCache();
    Log("pool: proxy marcado como invalido " + tag);
}

int ProxyPool::Count() const {
    std::lock_guard<std::mutex> lk(m_);
    return (int)list_.size();
}

int ProxyPool::CountPT() const {
    std::lock_guard<std::mutex> lk(m_);
    int n = 0;
    for (const auto& p : list_) if (p.cc == "PT") n++;
    return n;
}
