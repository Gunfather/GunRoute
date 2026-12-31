// GunRoute - gestao do processo Tor (Expert Bundle) e protocolo de controlo
#include "torcontrol.h"
#include "socks.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#ifndef _WIN32
#include <signal.h>
#include <sys/wait.h>
#include <fcntl.h>
#endif

static std::wstring FwdSlashes(std::wstring p) {
    for (auto& c : p) if (c == L'\\') c = L'/';
    return p;
}

static std::string ToHex(const std::string& in) {
    static const char* h = "0123456789abcdef";
    std::string out;
    out.reserve(in.size() * 2);
    for (unsigned char c : in) { out.push_back(h[c >> 4]); out.push_back(h[c & 15]); }
    return out;
}

static void RemoveFileW(const std::wstring& path) {
#ifdef _WIN32
    DeleteFileW(path.c_str());
#else
    std::remove(W2U(path).c_str());
#endif
}

static bool ReadLineFromSocket(socket_t s, std::string& buf, std::string& line) {
    for (;;) {
        size_t p = buf.find('\n');
        if (p != std::string::npos) {
            line = buf.substr(0, p);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            buf.erase(0, p + 1);
            return true;
        }
        if (buf.size() > 262144) return false;
        char tmp[2048];
#ifdef _WIN32
        int n = recv(s, tmp, sizeof(tmp), 0);
#else
        ssize_t n = recv(s, tmp, sizeof(tmp), 0);
#endif
        if (n <= 0) return false;
        buf.append(tmp, (size_t)n);
    }
}

std::wstring TorControl::LogTail(size_t maxChars) const {
    std::string data = ReadFileUtf8(logPath_);
    if (data.size() > maxChars) data = data.substr(data.size() - maxChars);
    std::wstring w = U2W(data);
    for (auto& c : w) if (c == L'\r' || c == L'\n') c = L' ';
    return w;
}

#ifndef _WIN32
bool TorControl::ChildExited(int* status) {
    if (pid_ <= 0) return true;
    int st = 0;
    pid_t r = waitpid((pid_t)pid_, &st, WNOHANG);
    if (r == 0) return false;
    if (r == (pid_t)pid_ || (r < 0 && errno == ECHILD)) {
        pid_ = -1;
        if (status) *status = st;
        return true;
    }
    return false;
}
#endif

void TorControl::StopLocked() {
#ifdef _WIN32
    if (hJob_) {
        TerminateJobObject(hJob_, 1);
        CloseHandle(hJob_);
        hJob_ = nullptr;
    }
    if (hProc_) {
        if (WaitForSingleObject(hProc_, 1500) == WAIT_TIMEOUT) {
            TerminateProcess(hProc_, 1);
            WaitForSingleObject(hProc_, 1500);
        }
        CloseHandle(hProc_);
        hProc_ = nullptr;
    }
#else
    if (pid_ > 0) {
        kill((pid_t)pid_, SIGTERM);
        for (int i = 0; i < 30; i++) {
            if (ChildExited()) break;
            SleepMs(50);
        }
        if (pid_ > 0) {
            kill((pid_t)pid_, SIGKILL);
            int st = 0;
            waitpid((pid_t)pid_, &st, 0);
            pid_ = -1;
        }
    }
#endif
}

bool TorControl::Start(const std::wstring& torExe, const std::wstring& torDir, const std::wstring& dataDir,
                       const std::wstring& geoipDir, int socksPort, int controlPort,
                       ProgressFn progress, std::wstring* err, const std::string& upstreamProxy) {
    std::lock_guard<std::mutex> lk(m_);
    StopLocked();
    socksPort_ = socksPort;
    controlPort_ = controlPort;

    if (!FileExistsW(torExe)) {
        if (err) *err = TrW(L"Tor nao encontrado em ", L"Tor not found at ") + torExe;
        return false;
    }
    EnsureDir(dataDir);
    std::wstring torrcPath = JoinPath(dataDir, L"torrc");
    logPath_ = JoinPath(dataDir, L"tor.log");
    cookiePath_ = JoinPath(dataDir, L"control_auth_cookie");
    RemoveFileW(cookiePath_);
    RemoveFileW(logPath_);

    std::string rc;
    rc += "SocksPort 127.0.0.1:" + std::to_string(socksPort) + " IsolateSOCKSAuth\r\n";
    rc += "ControlPort 127.0.0.1:" + std::to_string(controlPort) + "\r\n";
    rc += "CookieAuthentication 1\r\n";
    rc += "ClientOnly 1\r\n";
    rc += "DataDirectory \"" + W2U(FwdSlashes(dataDir)) + "\"\r\n";
    rc += "Log notice file " + W2U(FwdSlashes(logPath_)) + "\r\n";
    std::wstring geoip = JoinPath(geoipDir, L"geoip");
    std::wstring geoip6 = JoinPath(geoipDir, L"geoip6");
    if (FileExistsW(geoip))  rc += "GeoIPFile \"" + W2U(FwdSlashes(geoip)) + "\"\r\n";
    if (FileExistsW(geoip6)) rc += "GeoIPv6File \"" + W2U(FwdSlashes(geoip6)) + "\"\r\n";
    bool useUp = !upstreamProxy.empty();
    if (useUp) {
        // Modo Ultra: o Tor liga a Internet atraves de um proxy HTTP de entrada.
        rc += "HTTPSProxy " + upstreamProxy + "\r\n";
        rc += "ReachableAddresses *:443\r\n";
    }
    WriteFileUtf8(torrcPath, rc);

#ifdef _WIN32
    std::wstring cmdline = L"\"" + torExe + L"\" -f \"" + torrcPath + L"\"";
    std::vector<wchar_t> cmdbuf(cmdline.begin(), cmdline.end());
    cmdbuf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    DWORD flags = CREATE_NO_WINDOW | CREATE_SUSPENDED;
    std::wstring workDir = torDir;
    if (!workDir.empty() && (workDir.back() == L'\\' || workDir.back() == L'/')) workDir.pop_back();
    if (!CreateProcessW(torExe.c_str(), cmdbuf.data(), nullptr, nullptr, FALSE, flags, nullptr,
                        workDir.empty() ? nullptr : workDir.c_str(), &si, &pi)) {
        if (err) *err = L"Falha ao arrancar tor (" + std::to_wstring(GetLastError()) + L").";
        return false;
    }

    hJob_ = CreateJobObjectW(nullptr, nullptr);
    if (hJob_) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(hJob_, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        AssignProcessToJobObject(hJob_, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    hProc_ = pi.hProcess;
#else
    (void)torDir;
    std::string exeU = W2U(torExe);
    std::string rcU = W2U(torrcPath);
    pid_t pid = fork();
    if (pid < 0) {
        if (err) *err = TrW(L"Nao foi possivel arrancar o Tor.", L"Could not start Tor.");
        return false;
    }
    if (pid == 0) {
        setsid();
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            if (dn > 2) close(dn);
        }
        execl(exeU.c_str(), exeU.c_str(), "-f", rcU.c_str(), (char*)nullptr);
        _exit(127);
    }
    pid_ = (long)pid;
#endif

    // Espera pela porta de controlo.
    bool up = false;
    for (int i = 0; i < 120; i++) {
#ifdef _WIN32
        if (WaitForSingleObject(hProc_, 0) == WAIT_OBJECT_0) break;
#else
        if (ChildExited()) break;
#endif
        socket_t s = TcpConnect("127.0.0.1", (uint16_t)controlPort, 300);
        if (s != SOCK_INVALID) { CloseSocket(s); up = true; break; }
        SleepMs(150);
    }
    if (!up) {
        if (err) *err = TrW(L"O Tor nao abriu a porta de controlo. ", L"Tor did not open the control port. ") + LogTail(300);
        StopLocked();
        return false;
    }
    for (int i = 0; i < 30 && !FileExistsW(cookiePath_); i++) SleepMs(100);

    int progressLast = -1;
    int fails = 0;
    int maxLoops = useUp ? 80 : 420;
    int napMs = useUp ? 300 : 450;
    for (int i = 0; i < maxLoops; i++) {
#ifdef _WIN32
        if (WaitForSingleObject(hProc_, 0) == WAIT_OBJECT_0) {
#else
        if (ChildExited()) {
#endif
            if (err) *err = TrW(L"O Tor terminou inesperadamente. ", L"Tor exited unexpectedly. ") + LogTail(400);
            StopLocked();
            return false;
        }
        std::string reply;
        if (CommandUnlocked("GETINFO status/bootstrap-phase", &reply, 5000)) {
            fails = 0;
            size_t p = reply.find("PROGRESS=");
            int prog = (p != std::string::npos) ? atoi(reply.c_str() + p + 9) : 0;
            if (prog != progressLast) {
                progressLast = prog;
                if (progress) progress(prog);
            }
            if (prog >= 100) return true;
        } else {
            if (++fails > 40) {
                if (err) *err = TrW(L"Sem resposta do controlo do Tor. ", L"No response from Tor control. ") + LogTail(300);
                StopLocked();
                return false;
            }
        }
        SleepMs(napMs);
    }
    if (err) *err = TrW(L"Tempo esgotado a estabelecer circuito Tor (", L"Timed out establishing Tor circuit (") +
                        std::to_wstring(std::max(0, progressLast)) +
                        TrW(L"%). Verifique a ligacao a Internet.", L"%). Check your Internet connection.");
    StopLocked();
    return false;
}

void TorControl::Stop() {
    std::lock_guard<std::mutex> lk(m_);
    StopLocked();
}

bool TorControl::IsRunning() {
    std::lock_guard<std::mutex> lk(m_);
#ifdef _WIN32
    return hProc_ && WaitForSingleObject(hProc_, 0) == WAIT_TIMEOUT;
#else
    if (pid_ <= 0) return false;
    return !ChildExited();
#endif
}

bool TorControl::AuthAndSend(socket_t s, const std::string& cmd, int timeoutMs, std::string* reply) {
    SetSocketTimeout(s, timeoutMs, timeoutMs);
    std::string cookie = ReadFileUtf8(cookiePath_);
    if (cookie.empty() || cookie.size() > 128) return false;
    std::string auth = "AUTHENTICATE " + ToHex(cookie) + "\r\n";
    if (!SendAll(s, auth.data(), auth.size())) return false;

    std::string buf, line, all;
    // Le a resposta ao AUTHENTICATE ate linha final "250 ".
    bool authed = false;
    for (int lines = 0; lines < 16; lines++) {
        if (!ReadLineFromSocket(s, buf, line)) return false;
        all += line + "\r\n";
        if (line.size() >= 4 && line[0] == '2' && line[3] == ' ') { authed = true; break; }
        if (!line.empty() && line[0] != '2') return false;
    }
    if (!authed) return false;

    std::string req = cmd + "\r\n";
    if (!SendAll(s, req.data(), req.size())) return false;
    all.clear();
    for (int lines = 0; lines < 512; lines++) {
        if (!ReadLineFromSocket(s, buf, line)) return false;
        all += line + "\r\n";
        if (line.size() >= 4 && (line[3] == ' ' || line[3] == '+')) {
            if (line[0] == '2') {
                if (reply) *reply = all;
                return true;
            }
            if (reply) *reply = all;
            return false;
        }
    }
    return false;
}

bool TorControl::CommandUnlocked(const std::string& cmd, std::string* reply, int timeoutMs) {
#ifdef _WIN32
    if (!hProc_) return false;
#else
    if (pid_ <= 0) return false;
#endif
    socket_t s = TcpConnect("127.0.0.1", (uint16_t)controlPort_, 2000);
    if (s == SOCK_INVALID) return false;
    bool ok = AuthAndSend(s, cmd, timeoutMs, reply);
    CloseSocket(s);
    return ok;
}

bool TorControl::Command(const std::string& cmd, std::string* reply, int timeoutMs) {
    std::lock_guard<std::mutex> lk(m_);
    return CommandUnlocked(cmd, reply, timeoutMs);
}

bool TorControl::NewNym() {
    return Command("SIGNAL NEWNYM", nullptr, 10000);
}
