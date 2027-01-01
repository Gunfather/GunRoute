// GunRoute - interface grafica portatil (SDL2 + OpenGL + NanoVG)
#pragma once
#include "app.h"
#include <SDL.h>
#include <string>
#include <vector>
#include <mutex>

struct NVGcontext;

class Ui {
public:
    bool Create(App* app, bool startInTray);
    void Loop();
    void ShowFromTray();
    void OnWinMsg(unsigned int msg, unsigned long long wParam, long long lParam);

private:
    struct Hit { int id; float x, y, w, h; };

    void HandleEvent(const SDL_Event& e);
    void OnClick(int id);
    void OnTrayCmd(int id);
    void OpenPanel(int p);
    void SaveSettings();
    void OpenLog();
    void ShowTrayMenu();
    void AddTray();
    void RemoveTray();
    void ShowBalloon(const std::wstring& title, const std::wstring& msg);
    void Paint(const UiSnapshot& s);
    void DrawAll(const UiSnapshot& s);
    void DrawPanel(const UiSnapshot& s);
    void ComputeTransform(int dw, int dh);
    void ToLogical(int mx, int my, float* lx, float* ly) const;
    int HitTest(float x, float y) const;
    void AddHit(int id, float x, float y, float w, float h);
    void ToggleMaximize();
    void HideToTray();

    App* app_ = nullptr;
    SDL_Window* win_ = nullptr;
    SDL_GLContext gl_ = nullptr;
    NVGcontext* vg_ = nullptr;

    bool running_ = true;
    bool dirty_ = true;
    bool dragging_ = false;
    bool trayAdded_ = false;
    bool trayHintShown_ = false;
    void* trayHwnd_ = nullptr;
    int winW_ = 1120, winH_ = 720;
    int drawW_ = 1120, drawH_ = 720;
    float scale_ = 1.f, offX_ = 0.f, offY_ = 0.f;
    int dragWinX_ = 0, dragWinY_ = 0;
    int dragMouseX_ = 0, dragMouseY_ = 0;
    bool maxed_ = false;
    int restoreX_ = 0, restoreY_ = 0, restoreW_ = 1120, restoreH_ = 720;

    std::vector<Hit> hits_;
    int hover_ = 0;
    int panel_ = -1; // -1 nenhum, 0 Estado, 1 Kill switch, 2 Estatisticas, 3 Definicoes
    int focus_ = -1; // 0..4 portas/rotacao, 5 proxy manual
    std::wstring fields_[5];
    bool autostartEdit_ = false;
    bool sysProxyEdit_ = true;
    bool bindAllEdit_ = false;
    int vpnEdit_ = 0;
    int proxyModeEdit_ = 0;
    int langEdit_ = 0;
    std::wstring proxyManualEdit_;
    std::wstring settingsMsg_;

    long long lastTick_ = 0;
    long long lastAnim_ = 0;

    std::mutex notifyMx_;
    bool notifyPending_ = false;
    std::wstring notifyTitle_, notifyMsg_;
};
