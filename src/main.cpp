// GunRoute - ponto de entrada portatil (Windows / Linux / macOS)
#include "app.h"
#include "ui.h"
#include <SDL.h>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

int main(int argc, char** argv) {
    bool startInTray = false;
    bool autoConnect = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--tray") == 0) startInTray = true;
        if (std::strcmp(argv[i], "--connect") == 0) autoConnect = true;
    }

    EnsureDir(LocalDataDir());

#ifdef _WIN32
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\GunRouteSingle");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND hw = FindWindowW(nullptr, L"GunRoute");
        if (hw) {
            ShowWindow(hw, SW_SHOW);
            SetForegroundWindow(hw);
        }
        return 0;
    }
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#else
    std::wstring lockPath = JoinPath(LocalDataDir(), L"gunroute.lock");
    int lockFd = open(W2U(lockPath).c_str(), O_CREAT | O_RDWR, 0600);
    if (lockFd >= 0 && flock(lockFd, LOCK_EX | LOCK_NB) != 0) {
        // ja existe outra instancia
        return 0;
    }
#endif

    App app;
    app.Init();

    Ui ui;
    if (!ui.Create(&app, startInTray)) {
        app.Shutdown();
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }
    if (autoConnect) app.Connect();
    ui.Loop();
    app.Shutdown();

#ifdef _WIN32
    if (hMutex) CloseHandle(hMutex);
    WSACleanup();
#else
    if (lockFd >= 0) close(lockFd);
#endif
    return 0;
}
