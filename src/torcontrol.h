// GunRoute - gestao do processo Tor (Expert Bundle) e protocolo de controlo
#pragma once
#include "util.h"
#include <functional>
#include <mutex>

class TorControl {
public:
    using ProgressFn = std::function<void(int)>;

    // Arranca tor e espera que o bootstrap chegue a 100%.
    // upstreamProxy opcional ("host:port"): usa HTTPSProxy (proxy de entrada) via Tor.
    bool Start(const std::wstring& torExe, const std::wstring& torDir, const std::wstring& dataDir,
               const std::wstring& geoipDir, int socksPort, int controlPort,
               ProgressFn progress, std::wstring* err, const std::string& upstreamProxy = "");
    void Stop();
    bool IsRunning();
    bool Command(const std::string& cmd, std::string* reply = nullptr, int timeoutMs = 10000);
    bool NewNym();
    std::wstring LogTail(size_t maxChars = 1400) const;
    int socksPort() const { return socksPort_; }
    int controlPort() const { return controlPort_; }

private:
    bool AuthAndSend(socket_t s, const std::string& cmd, int timeoutMs, std::string* reply);
    bool CommandUnlocked(const std::string& cmd, std::string* reply, int timeoutMs);
    void StopLocked();

#ifdef _WIN32
    HANDLE hProc_ = nullptr;
    HANDLE hJob_ = nullptr;
#else
    long pid_ = -1;
    bool ChildExited(int* status = nullptr);
#endif
    std::wstring cookiePath_;
    std::wstring logPath_;
    int socksPort_ = 0;
    int controlPort_ = 0;
    mutable std::mutex m_;
};
