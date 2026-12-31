#include "util.h"
#include <algorithm>
#include <chrono>
#include <mutex>
#include <random>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#ifndef _WIN32
#include <curl/curl.h>
#include <filesystem>
#include <sys/utsname.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#else
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif

int g_lang = 0;

std::wstring TrW(const wchar_t* pt, const wchar_t* en) {
    return std::wstring(g_lang == 1 ? en : pt);
}

int ResolveLang(int pref) {
    if (pref == 1) return 0;
    if (pref == 2) return 1;
#ifdef _WIN32
    LANGID id = GetUserDefaultUILanguage();
    return ((id & 0x3FF) == 0x16) ? 0 : 1;
#else
    const char* e = getenv("LC_ALL");
    if (!e || !*e) e = getenv("LC_MESSAGES");
    if (!e || !*e) e = getenv("LANG");
    if (e && (strncmp(e, "pt", 2) == 0 || strncmp(e, "pt_", 3) == 0)) return 0;
    return (e && *e) ? 1 : 0;
#endif
}

static std::mutex g_logMutex;
static std::wstring g_logPath;

#ifdef _WIN32
std::wstring U2W(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string W2U(const std::wstring& s) {
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string u(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &u[0], n, nullptr, nullptr);
    return u;
}
#else
std::wstring U2W(const std::string& s) {
    std::wstring w;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i++];
        uint32_t cp = 0xFFFD;
        int extra = 0;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else { cp = 0xFFFD; extra = 0; }
        for (int k = 0; k < extra; k++) {
            if (i >= s.size()) { cp = 0xFFFD; break; }
            unsigned char cc = (unsigned char)s[i++];
            if ((cc & 0xC0) != 0x80) { cp = 0xFFFD; break; }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (sizeof(wchar_t) == 2 && cp > 0xFFFF) {
            cp -= 0x10000;
            w.push_back((wchar_t)(0xD800 + (cp >> 10)));
            w.push_back((wchar_t)(0xDC00 + (cp & 0x3FF)));
        } else {
            w.push_back((wchar_t)cp);
        }
    }
    return w;
}

std::string W2U(const std::wstring& s) {
    std::string u;
    for (size_t i = 0; i < s.size(); i++) {
        uint32_t cp = (uint32_t)s[i];
        if (sizeof(wchar_t) == 2 && cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size()) {
            uint32_t lo = (uint32_t)s[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                i++;
            }
        }
        if (cp < 0x80) u.push_back((char)cp);
        else if (cp < 0x800) {
            u.push_back((char)(0xC0 | (cp >> 6)));
            u.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            u.push_back((char)(0xE0 | (cp >> 12)));
            u.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            u.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            u.push_back((char)(0xF0 | (cp >> 18)));
            u.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            u.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            u.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }
    return u;
}
#endif

std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

std::string Lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

std::wstring LowerW(std::wstring s) {
    for (auto& c : s) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    return s;
}

std::vector<std::string> SplitLines(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find('\n', i);
        if (j == std::string::npos) j = s.size();
        std::string line = s.substr(i, j - i);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(std::move(line));
        i = j + 1;
    }
    return out;
}

std::wstring FormatTime(const wchar_t* fmt, time_t t) {
    if (t == 0) t = time(nullptr);
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    wchar_t buf[128];
    if (!wcsftime(buf, 128, fmt, &tmv)) return L"";
    return buf;
}

std::wstring FormatDuration(long long secs) {
    if (secs < 0) secs = 0;
    wchar_t buf[64];
    if (secs >= 3600) {
        swprintf(buf, 64, L"%02lld:%02lld:%02lld", secs / 3600, (secs / 60) % 60, secs % 60);
    } else {
        swprintf(buf, 64, L"%02lld:%02lld", secs / 60, secs % 60);
    }
    return buf;
}

uint64_t NowUnix() {
    return (uint64_t)time(nullptr);
}

uint64_t NowMs() {
    using namespace std::chrono;
    return (uint64_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void SleepMs(int ms) {
    if (ms <= 0) return;
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    usleep((useconds_t)ms * 1000);
#endif
}

std::string RandomHex(int bytes) {
    static std::mutex mtx;
    static std::mt19937_64 rng(std::random_device{}() ^
        (uint64_t)std::chrono::high_resolution_clock::now().time_since_epoch().count());
    std::lock_guard<std::mutex> lk(mtx);
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (int i = 0; i < bytes; i++) {
        unsigned v = (unsigned)(rng() & 0xFF);
        out.push_back(hex[v >> 4]);
        out.push_back(hex[v & 15]);
    }
    return out;
}

std::wstring JoinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    wchar_t last = a.back();
    if (last == L'/' || last == L'\\') return a + b;
    return a + GR_PATHSEP + b;
}

std::wstring ExeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    std::wstring p(buf, n);
    size_t pos = p.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L".\\";
    return p.substr(0, pos + 1);
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t sz = sizeof(buf);
    if (_NSGetExecutablePath(buf, &sz) != 0) return L"./";
    std::wstring p = U2W(buf);
    size_t pos = p.find_last_of(L"/\\");
    if (pos == std::wstring::npos) return L"./";
    return p.substr(0, pos + 1);
#else
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    std::wstring p;
    if (n > 0) {
        buf[n] = 0;
        p = U2W(buf);
    } else {
        p = L".";
    }
    size_t pos = p.find_last_of(L"/\\");
    if (pos == std::wstring::npos) return L"./";
    return p.substr(0, pos + 1);
#endif
}

std::wstring LocalDataDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH * 2);
    std::wstring base = (n > 0 && n < MAX_PATH * 2) ? std::wstring(buf, n) : L".";
    return base + L"\\GunRoute";
#elif defined(__APPLE__)
    const char* home = getenv("HOME");
    std::wstring h = home ? U2W(home) : L".";
    return h + L"/Library/Application Support/GunRoute";
#else
    const char* xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return U2W(xdg) + L"/GunRoute";
    const char* home = getenv("HOME");
    std::wstring h = home ? U2W(home) : L".";
    return h + L"/.config/GunRoute";
#endif
}

bool EnsureDir(const std::wstring& path) {
    if (path.empty()) return false;
#ifdef _WIN32
    std::wstring cur;
    for (size_t i = 0; i < path.size(); i++) {
        wchar_t c = path[i];
        cur.push_back(c);
        bool sep = (c == L'\\' || c == L'/');
        if ((sep && cur.size() > 3) || i + 1 == path.size()) {
            if (cur.size() >= 2 && cur[1] == L':' && cur.size() <= 3) continue;
            if (!CreateDirectoryW(cur.c_str(), nullptr)) {
                DWORD e = GetLastError();
                if (e != ERROR_ALREADY_EXISTS) {
                    DWORD attr = GetFileAttributesW(cur.c_str());
                    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return false;
                }
            }
        }
    }
    return true;
#else
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(W2U(path)), ec);
    return !ec || std::filesystem::is_directory(std::filesystem::path(W2U(path)));
#endif
}

bool FileExistsW(const std::wstring& path) {
#ifdef _WIN32
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    std::error_code ec;
    return std::filesystem::is_regular_file(std::filesystem::path(W2U(path)), ec);
#endif
}

static FILE* FOpenPath(const std::wstring& path, const wchar_t* mode) {
#ifdef _WIN32
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), mode) != 0) return nullptr;
    return f;
#else
    char m[8];
    int k = 0;
    for (const wchar_t* p = mode; *p && k < 7; p++) m[k++] = (char)*p;
    m[k] = 0;
    return fopen(W2U(path).c_str(), m);
#endif
}

std::string ReadFileUtf8(const std::wstring& path) {
    FILE* f = FOpenPath(path, L"rb");
    if (!f) return std::string();
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::string data;
    if (sz > 0) {
        data.resize((size_t)sz);
        size_t rd = fread(&data[0], 1, (size_t)sz, f);
        data.resize(rd);
    }
    fclose(f);
    return data;
}

bool WriteFileUtf8(const std::wstring& path, const std::string& data) {
    FILE* f = FOpenPath(path, L"wb");
    if (!f) return false;
    size_t wr = fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    return wr == data.size();
}

void InitLog(const std::wstring& path) {
    std::lock_guard<std::mutex> lk(g_logMutex);
    g_logPath = path;
}

void Log(const std::string& line) {
    std::string full = "[" + W2U(FormatTime(L"%Y-%m-%d %H:%M:%S")) + "] " + line + "\n";
#ifdef _WIN32
    OutputDebugStringA(full.c_str());
#endif
    std::lock_guard<std::mutex> lk(g_logMutex);
    if (g_logPath.empty()) return;
    FILE* f = FOpenPath(g_logPath, L"ab");
    if (f) {
        fwrite(full.data(), 1, full.size(), f);
        fclose(f);
    }
}

#ifdef _WIN32
static bool ParseUrl(const std::string& url, bool& https, std::wstring& host, INTERNET_PORT& port, std::wstring& path) {
    https = false;
    size_t p = url.find("://");
    if (p == std::string::npos) return false;
    std::string scheme = Lower(url.substr(0, p));
    https = (scheme == "https");
    size_t start = p + 3;
    size_t slash = url.find('/', start);
    std::string hostport = (slash == std::string::npos) ? url.substr(start) : url.substr(start, slash - start);
    std::string pathA = (slash == std::string::npos) ? "/" : url.substr(slash);
    port = https ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    size_t colon = hostport.rfind(':');
    if (colon != std::string::npos && hostport.find(']') == std::string::npos) {
        int pn = atoi(hostport.substr(colon + 1).c_str());
        if (pn > 0 && pn < 65536) {
            port = (INTERNET_PORT)pn;
            hostport = hostport.substr(0, colon);
        }
    }
    if (hostport.empty()) return false;
    host = U2W(hostport);
    path = U2W(pathA);
    return true;
}

std::string HttpGet(const std::string& url, int timeoutSec, int* status, bool noSystemProxy) {
    if (status) *status = 0;
    bool https = false;
    std::wstring host, path;
    INTERNET_PORT port = 0;
    if (!ParseUrl(url, https, host, port, path)) return std::string();

    HINTERNET hSession = WinHttpOpen(L"GunRoute/1.0 (Windows)",
        noSystemProxy ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        hSession = WinHttpOpen(L"GunRoute/1.0 (Windows)", WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!hSession) return std::string();
    int ms = timeoutSec * 1000;
    WinHttpSetTimeouts(hSession, 8000, ms, ms, ms);

    std::string body;
    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (hConnect) {
        DWORD flags = WINHTTP_FLAG_REFRESH | (https ? WINHTTP_FLAG_SECURE : 0);
        HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (hReq) {
            DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
            const wchar_t* hdrs = L"User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) GunRoute/1.0\r\nAccept: */*\r\n";
            if (WinHttpSendRequest(hReq, hdrs, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, nullptr)) {
                DWORD st = 0, sz = sizeof(st);
                WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                    WINHTTP_HEADER_NAME_BY_INDEX, &st, &sz, WINHTTP_NO_HEADER_INDEX);
                if (status) *status = (int)st;
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    if (body.size() > 6 * 1024 * 1024) break;
                    std::string chunk(avail, '\0');
                    DWORD rd = 0;
                    if (!WinHttpReadData(hReq, &chunk[0], avail, &rd) || rd == 0) break;
                    chunk.resize(rd);
                    body += chunk;
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return body;
}
#else
static size_t CurlWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
    std::string* out = (std::string*)userdata;
    size_t n = size * nmemb;
    if (out->size() > 6 * 1024 * 1024) return 0;
    out->append(ptr, n);
    return n;
}

std::string HttpGet(const std::string& url, int timeoutSec, int* status, bool noSystemProxy) {
    if (status) *status = 0;
    static bool inited = false;
    if (!inited) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        inited = true;
    }
    CURL* c = curl_easy_init();
    if (!c) return std::string();
    std::string body;
    char errbuf[CURL_ERROR_SIZE] = {0};
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)timeoutSec);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Mozilla/5.0 GunRoute/1.0");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, CurlWrite);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    if (noSystemProxy) curl_easy_setopt(c, CURLOPT_PROXY, "");
    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    if (status) *status = (int)code;
    curl_easy_cleanup(c);
    return body;
}
#endif

bool JsonGetString(const std::string& json, const std::string& key, std::string* out, size_t from) {
    std::string pat = "\"" + key + "\"";
    size_t p = json.find(pat, from);
    if (p == std::string::npos) return false;
    p = json.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    p++;
    while (p < json.size() && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
    if (p >= json.size() || json[p] != '"') return false;
    p++;
    std::string val;
    while (p < json.size()) {
        char c = json[p++];
        if (c == '\\' && p < json.size()) {
            char e = json[p++];
            switch (e) {
                case 'n': val.push_back('\n'); break;
                case 't': val.push_back('\t'); break;
                case 'r': val.push_back('\r'); break;
                case 'u': {
                    if (p + 4 <= json.size()) {
                        unsigned cp = (unsigned)strtoul(json.substr(p, 4).c_str(), nullptr, 16);
                        p += 4;
                        if (cp < 128) val.push_back((char)cp);
                        else {
                            wchar_t wc = (wchar_t)cp;
                            val += W2U(std::wstring(1, wc));
                        }
                    }
                    break;
                }
                default: val.push_back(e); break;
            }
        } else if (c == '"') {
            break;
        } else {
            val.push_back(c);
        }
    }
    if (out) *out = val;
    return true;
}

std::wstring FormatBytes(uint64_t bytes) {
    wchar_t buf[64];
    if (bytes < 1024) swprintf(buf, 64, L"%llu B", (unsigned long long)bytes);
    else if (bytes < 1024ULL * 1024) swprintf(buf, 64, L"%.1f KB", bytes / 1024.0);
    else if (bytes < 1024ULL * 1024 * 1024) swprintf(buf, 64, L"%.2f MB", bytes / (1024.0 * 1024));
    else swprintf(buf, 64, L"%.2f GB", bytes / (1024.0 * 1024 * 1024));
    return buf;
}
