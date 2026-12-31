// GunRoute - pool de proxies HTTP gratuitos (validados) para os modos Rotativo e Portugal
#pragma once
#include "util.h"
#include <functional>
#include <mutex>
#include <vector>

struct ProxyInfo {
    std::string host;
    uint16_t port = 0;
    std::string cc; // "PT" = proxy portugues; vazio = lista mundial

    std::string Tag() const { return host + ":" + std::to_string(port); }
};

class ProxyPool {
public:
    using ProgressFn = std::function<void(int done, int total)>;

    void LoadCache();
    void SaveCache();

    // Recolhe listas publicas e testa CONNECT www.example.com:443.
    // viaTor=true valida a cadeia Tor -> proxy -> destino (modo Rotativo);
    // viaTor=false liga diretamente ao proxy (modo Portugal, sob Proton VPN).
    int Refresh(bool requirePT, bool viaTor, int torSocksPort,
                const std::string& torUser, const std::string& torPass, ProgressFn progress);

    bool Pick(bool requirePT, const std::string& excludeTag, ProxyInfo* out);
    // Escolhe e confirma AGORA (via Tor ou direto) que o proxy aceita CONNECT;
    // os que falharem sao marcados como invalidos. Tenta ate maxTries.
    bool PickValidated(bool requirePT, bool viaTor, int torSocksPort,
                       const std::string& torUser, const std::string& torPass,
                       const std::string& excludeTag, int maxTries, ProxyInfo* out);
    void MarkBad(const std::string& tag);
    int Count() const;
    int CountPT() const;

private:
    bool Validate(const ProxyInfo& p, bool viaTor, int torSocksPort,
                  const std::string& user, const std::string& pass) const;

    mutable std::mutex m_;
    std::vector<ProxyInfo> list_;
};
