// GunRoute - utilitarios comuns (UTF-8/UTF-16, ficheiros, log, HTTP, JSON simples)
#pragma once
#include "platform.h"
#include <string>
#include <vector>
#include <cstdint>
#include <ctime>

// Idioma da interface: 0 = Portugues, 1 = Ingles
extern int g_lang;
std::wstring TrW(const wchar_t* pt, const wchar_t* en);
inline const wchar_t* Tr(const wchar_t* pt, const wchar_t* en) { return g_lang == 1 ? en : pt; }
int ResolveLang(int pref); // 0 auto, 1 PT, 2 EN -> 0/1

std::wstring U2W(const std::string& s);
std::string W2U(const std::wstring& s);
std::string Trim(const std::string& s);
std::string Lower(std::string s);
std::wstring LowerW(std::wstring s);
std::vector<std::string> SplitLines(const std::string& s);
std::wstring FormatTime(const wchar_t* fmt, time_t t = 0);
std::wstring FormatDuration(long long secs);
uint64_t NowUnix();
uint64_t NowMs();
void SleepMs(int ms);
std::string RandomHex(int bytes);

#ifdef _WIN32
#define GR_PATHSEP L'\\'
#define GR_PATHSEP_A '\\'
#else
#define GR_PATHSEP L'/'
#define GR_PATHSEP_A '/'
#endif
std::wstring ExeDir();       // com separador final
std::wstring LocalDataDir(); // sem separador final
std::wstring JoinPath(const std::wstring& a, const std::wstring& b);
bool EnsureDir(const std::wstring& path);
bool FileExistsW(const std::wstring& path);
std::string ReadFileUtf8(const std::wstring& path);
bool WriteFileUtf8(const std::wstring& path, const std::string& data);

void InitLog(const std::wstring& path);
void Log(const std::string& line);

// GET HTTPS/HTTP direto (WinHTTP no Windows, libcurl no Linux/macOS)
std::string HttpGet(const std::string& url, int timeoutSec = 20, int* status = nullptr, bool noSystemProxy = false);

// Extrai campo string de JSON simples: "key":"valor"
bool JsonGetString(const std::string& json, const std::string& key, std::string* out, size_t from = 0);

std::wstring FormatBytes(uint64_t bytes);
