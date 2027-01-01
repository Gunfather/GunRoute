// GunRoute - interface grafica portatil (SDL2 + OpenGL + NanoVG)
#include "ui.h"
#include "geo.h"
#include "worldmap_data.h"
#include "gl_loader.h"
#define NANOVG_GL2_IMPLEMENTATION
#include "nanovg_gl.h"
#include <SDL_opengl.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <cctype>
#ifdef _WIN32
#include <SDL_syswm.h>
#include <shellapi.h>
#include <windows.h>
#endif

using namespace std;

// ------------------------------------------------------------------ ids
enum {
    R_MIN = 1, R_MAX, R_CLOSE, R_SEARCH,
    R_PROF0 = 10, R_PROF1, R_PROF2, R_PROF3,
    R_PRIMARY = 20, R_GHOST,
    R_TOOL0 = 30, R_TOOL1, R_TOOL2, R_TOOL3, R_TOOL4,
    R_PANEL_CLOSE = 50, R_PANEL_BG, R_PANEL_SAVE, R_PANEL_CANCEL,
    R_FIELD0 = 60, R_FIELD1, R_FIELD2, R_FIELD3, R_FIELD4,
    R_AUTOSTART = 65, R_VPN0, R_VPN1, R_VPN2,
    R_PROXY0, R_PROXY1, R_PROXY_FIELD,
    R_LANG0, R_LANG1, R_LANG2, R_SYSPROXY, R_BINDALL
};
enum {
    IC_GLOBE, IC_PIN, IC_SWAP, IC_LINK, IC_PULSE, IC_SHIELD, IC_DOC, IC_BARS,
    IC_SLIDERS, IC_SEARCH, IC_BOLT, IC_REFRESH, IC_POWER, IC_MIN, IC_MAX, IC_CLOSE
};

#define T(pt, en) TrW(pt, en)
#define TT(pt, en) TrW(pt, en)

// ------------------------------------------------------------------ helpers
static NVGcolor C(int r, int g, int b, int a = 255) { return nvgRGBA((unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a); }
static float Rad(float d) { return d * 3.14159265358979f / 180.f; }
static const char* Face(int wgt) { return wgt >= 2 ? "bold" : (wgt == 1 ? "semi" : "reg"); }

static std::string fontsKeep[3];

static float TW(NVGcontext* vg, const std::wstring& s, float px, int wgt) {
    if (s.empty()) return 0.f;
    nvgFontFace(vg, Face(wgt));
    nvgFontSize(vg, px);
    std::string u = W2U(s);
    float b[4];
    nvgTextBounds(vg, 0, 0, u.c_str(), nullptr, b);
    return b[2] - b[0];
}
static float TWa(NVGcontext* vg, const char* s, float px, int wgt) {
    nvgFontFace(vg, Face(wgt));
    nvgFontSize(vg, px);
    float b[4];
    nvgTextBounds(vg, 0, 0, s, nullptr, b);
    return b[2] - b[0];
}
static void Txt(NVGcontext* vg, const std::wstring& s, float x, float y, float px, int wgt, NVGcolor col, int align = 0) {
    if (s.empty()) return;
    nvgFontFace(vg, Face(wgt));
    nvgFontSize(vg, px);
    nvgFillColor(vg, col);
    int a = NVG_ALIGN_MIDDLE | (align == 0 ? NVG_ALIGN_LEFT : (align == 1 ? NVG_ALIGN_CENTER : NVG_ALIGN_RIGHT));
    nvgTextAlign(vg, a);
    std::string u = W2U(s);
    nvgText(vg, x, y, u.c_str(), nullptr);
}
static void TxtA(NVGcontext* vg, const char* s, float x, float y, float px, int wgt, NVGcolor col, int align = 0) {
    nvgFontFace(vg, Face(wgt));
    nvgFontSize(vg, px);
    nvgFillColor(vg, col);
    int a = NVG_ALIGN_MIDDLE | (align == 0 ? NVG_ALIGN_LEFT : (align == 1 ? NVG_ALIGN_CENTER : NVG_ALIGN_RIGHT));
    nvgTextAlign(vg, a);
    nvgText(vg, x, y, s, nullptr);
}
static std::wstring FitText(NVGcontext* vg, const std::wstring& s, float px, int wgt, float maxW) {
    if (TW(vg, s, px, wgt) <= maxW) return s;
    std::wstring t = s;
    while (!t.empty() && TW(vg, t + L"\u2026", px, wgt) > maxW) t.pop_back();
    return t + L"\u2026";
}
static std::vector<std::wstring> WrapLines(NVGcontext* vg, const std::wstring& s, float px, int wgt, float maxW, int maxLines) {
    std::vector<std::wstring> out;
    size_t pos = 0;
    while (pos <= s.size() && (int)out.size() < maxLines) {
        size_t nl = s.find(L'\n', pos);
        std::wstring para = s.substr(pos, nl == std::wstring::npos ? std::wstring::npos : nl - pos);
        std::wstring cur;
        size_t i = 0;
        while (i < para.size()) {
            while (i < para.size() && para[i] == L' ') i++;
            size_t j = i;
            while (j < para.size() && para[j] != L' ') j++;
            if (j == i) break;
            std::wstring word = para.substr(i, j - i);
            std::wstring cand = cur.empty() ? word : cur + L" " + word;
            if (!cur.empty() && TW(vg, cand, px, wgt) > maxW) {
                out.push_back(cur);
                cur = word;
                if ((int)out.size() >= maxLines) break;
            } else cur = cand;
            i = j;
        }
        if ((int)out.size() < maxLines && (!cur.empty() || para.empty())) out.push_back(cur);
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }
    return out;
}
// desenha texto multi-linha; devolve altura usada
static float DrawWrap(NVGcontext* vg, const std::wstring& s, float x, float y, float maxW, float px, int wgt, NVGcolor col, int maxLines = 10) {
    auto lines = WrapLines(vg, s, px, wgt, maxW, maxLines);
    float lh = px * 1.42f;
    for (size_t i = 0; i < lines.size(); ++i) Txt(vg, lines[i], x, y + px * 0.72f + (float)i * lh, px, wgt, col, 0);
    return (float)lines.size() * lh;
}

static void FRect(NVGcontext* vg, float x, float y, float w, float h, float r, NVGcolor col) {
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgFillColor(vg, col);
    nvgFill(vg);
}
static void SRect(NVGcontext* vg, float x, float y, float w, float h, float r, NVGcolor col, float sw = 1.f) {
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + sw * 0.5f, y + sw * 0.5f, w - sw, h - sw, r);
    nvgStrokeColor(vg, col);
    nvgStrokeWidth(vg, sw);
    nvgStroke(vg);
}
static void GradV(NVGcontext* vg, float x, float y, float w, float h, float r, NVGcolor c1, NVGcolor c2) {
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h, c1, c2));
    nvgFill(vg);
}
static void GradH(NVGcontext* vg, float x, float y, float w, float h, float r, NVGcolor c1, NVGcolor c2) {
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + w, y, c1, c2));
    nvgFill(vg);
}
static void FCircle(NVGcontext* vg, float cx, float cy, float r, NVGcolor col) {
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r);
    nvgFillColor(vg, col);
    nvgFill(vg);
}
static void SCircle(NVGcontext* vg, float cx, float cy, float r, NVGcolor col, float sw = 1.f) {
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r);
    nvgStrokeColor(vg, col);
    nvgStrokeWidth(vg, sw);
    nvgStroke(vg);
}

// ------------------------------------------------------------------ iconos 24x24
static void DrawIcon(NVGcontext* vg, int id, float bx, float by, float bw, float bh, NVGcolor col, float sw = 1.8f) {
    nvgSave(vg);
    nvgTranslate(vg, bx, by);
    nvgScale(vg, bw / 24.f, bh / 24.f);
    nvgLineCap(vg, NVG_ROUND);
    nvgLineJoin(vg, NVG_ROUND);
    float w = sw * 24.f / bw;
    nvgStrokeWidth(vg, w);
    nvgStrokeColor(vg, col);
    nvgFillColor(vg, col);
    switch (id) {
    case IC_SEARCH:
        nvgBeginPath(vg); nvgCircle(vg, 11, 11, 7); nvgStroke(vg);
        nvgBeginPath(vg); nvgMoveTo(vg, 16.5f, 16.5f); nvgLineTo(vg, 20.5f, 20.5f); nvgStroke(vg);
        break;
    case IC_GLOBE:
        nvgBeginPath(vg); nvgCircle(vg, 12, 12, 9); nvgStroke(vg);
        nvgBeginPath(vg); nvgEllipse(vg, 12, 12, 4, 9); nvgStroke(vg);
        nvgBeginPath(vg); nvgMoveTo(vg, 3.2f, 12); nvgLineTo(vg, 20.8f, 12); nvgStroke(vg);
        break;
    case IC_PIN:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 12, 21);
        nvgBezierTo(vg, 10.2f, 18.4f, 6, 14.3f, 6, 11);
        nvgArc(vg, 12, 11, 6, Rad(180), Rad(360), NVG_CW);
        nvgBezierTo(vg, 18, 14.3f, 13.8f, 18.4f, 12, 21);
        nvgClosePath(vg); nvgStroke(vg);
        nvgBeginPath(vg); nvgCircle(vg, 12, 11, 2.2f); nvgStroke(vg);
        break;
    case IC_SWAP:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 4, 7); nvgLineTo(vg, 15, 7); nvgMoveTo(vg, 12, 4); nvgLineTo(vg, 15, 7); nvgLineTo(vg, 12, 10);
        nvgMoveTo(vg, 20, 17); nvgLineTo(vg, 9, 17); nvgMoveTo(vg, 12, 14); nvgLineTo(vg, 9, 17); nvgLineTo(vg, 12, 20);
        nvgStroke(vg);
        break;
    case IC_LINK:
        nvgSave(vg);
        nvgTranslate(vg, 12, 12); nvgRotate(vg, Rad(-45));
        nvgBeginPath(vg); nvgRoundedRect(vg, -10, -4.2f, 13, 8.4f, 4.2f); nvgStroke(vg);
        nvgBeginPath(vg); nvgRoundedRect(vg, -3, -4.2f, 13, 8.4f, 4.2f); nvgStroke(vg);
        nvgRestore(vg);
        break;
    case IC_PULSE:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 3, 12); nvgLineTo(vg, 7.5f, 12); nvgLineTo(vg, 10, 5.5f);
        nvgLineTo(vg, 14, 18.5f); nvgLineTo(vg, 16.3f, 12); nvgLineTo(vg, 21, 12);
        nvgStroke(vg);
        break;
    case IC_SHIELD:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 12, 3); nvgLineTo(vg, 19, 6); nvgLineTo(vg, 19, 11.2f);
        nvgBezierTo(vg, 19, 15.8f, 16.1f, 19.3f, 12, 21);
        nvgBezierTo(vg, 7.9f, 19.3f, 5, 15.8f, 5, 11.2f);
        nvgLineTo(vg, 5, 6); nvgClosePath(vg); nvgStroke(vg);
        nvgBeginPath(vg); nvgMoveTo(vg, 8.8f, 11.8f); nvgLineTo(vg, 11, 14); nvgLineTo(vg, 15.3f, 9.6f); nvgStroke(vg);
        break;
    case IC_DOC:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 6.5f, 3); nvgLineTo(vg, 14.5f, 3); nvgLineTo(vg, 18, 6.5f); nvgLineTo(vg, 18, 21);
        nvgLineTo(vg, 6.5f, 21); nvgClosePath(vg); nvgStroke(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 9.5f, 11); nvgLineTo(vg, 15, 11); nvgMoveTo(vg, 9.5f, 14.5f); nvgLineTo(vg, 15, 14.5f);
        nvgMoveTo(vg, 9.5f, 18); nvgLineTo(vg, 13, 18);
        nvgStroke(vg);
        break;
    case IC_BARS:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 4, 20); nvgLineTo(vg, 4, 10.5f); nvgMoveTo(vg, 10, 20); nvgLineTo(vg, 10, 4);
        nvgMoveTo(vg, 16, 20); nvgLineTo(vg, 16, 13); nvgMoveTo(vg, 2, 20); nvgLineTo(vg, 22, 20);
        nvgStroke(vg);
        break;
    case IC_SLIDERS:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 4, 7); nvgLineTo(vg, 12.5f, 7); nvgMoveTo(vg, 17.5f, 7); nvgLineTo(vg, 20, 7);
        nvgMoveTo(vg, 4, 17); nvgLineTo(vg, 6.5f, 17); nvgMoveTo(vg, 11.5f, 17); nvgLineTo(vg, 20, 17);
        nvgStroke(vg);
        nvgBeginPath(vg); nvgCircle(vg, 15, 7, 2.3f); nvgStroke(vg);
        nvgBeginPath(vg); nvgCircle(vg, 9, 17, 2.3f); nvgStroke(vg);
        break;
    case IC_BOLT:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 13.2f, 2); nvgLineTo(vg, 4.8f, 13.4f); nvgLineTo(vg, 10.8f, 13.4f);
        nvgLineTo(vg, 9.6f, 22); nvgLineTo(vg, 18.5f, 9.9f); nvgLineTo(vg, 12.3f, 9.9f);
        nvgClosePath(vg); nvgFill(vg);
        break;
    case IC_REFRESH:
        nvgBeginPath(vg); nvgArc(vg, 12, 12, 8, Rad(40), Rad(300), NVG_CW); nvgStroke(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 20, 4); nvgLineTo(vg, 20, 10.5f); nvgLineTo(vg, 13.5f, 10.5f);
        nvgStroke(vg);
        break;
    case IC_POWER:
        nvgBeginPath(vg); nvgMoveTo(vg, 12, 3.5f); nvgLineTo(vg, 12, 11); nvgStroke(vg);
        nvgBeginPath(vg); nvgArc(vg, 12, 12, 8, Rad(-50), Rad(230), NVG_CW); nvgStroke(vg);
        break;
    case IC_MIN:
        nvgBeginPath(vg); nvgMoveTo(vg, 6, 12); nvgLineTo(vg, 18, 12); nvgStroke(vg);
        break;
    case IC_MAX:
        nvgBeginPath(vg); nvgRoundedRect(vg, 6, 6, 12, 12, 1.5f); nvgStroke(vg);
        break;
    case IC_CLOSE:
        nvgBeginPath(vg);
        nvgMoveTo(vg, 6, 6); nvgLineTo(vg, 18, 18); nvgMoveTo(vg, 18, 6); nvgLineTo(vg, 6, 18);
        nvgStroke(vg);
        break;
    }
    nvgRestore(vg);
}

// ------------------------------------------------------------------ bandeiras (chips redondos)
static void CapLens(NVGcontext* vg, float cx, float cy, float r, bool top, NVGcolor col) {
    // calota superior/inferior do circulo (linhas horizontais)
    float a = Rad(top ? 180.f + 19.47f : 19.47f);
    float b = Rad(top ? 340.53f : 160.53f);
    nvgBeginPath(vg);
    nvgArc(vg, cx, cy, r, a, b, NVG_CW);
    nvgClosePath(vg);
    nvgFillColor(vg, col);
    nvgFill(vg);
}
static void ChipFlag(NVGcontext* vg, float cx, float cy, float r, const char* cc) {
    FCircle(vg, cx, cy, r, C(70, 62, 78));
    if (strcmp(cc, "DE") == 0) {
        FCircle(vg, cx, cy, r, C(200, 45, 45));
        CapLens(vg, cx, cy, r, true, C(26, 26, 28));
        CapLens(vg, cx, cy, r, false, C(242, 194, 48));
    } else if (strcmp(cc, "NL") == 0) {
        FCircle(vg, cx, cy, r, C(244, 244, 244));
        CapLens(vg, cx, cy, r, true, C(200, 51, 58));
        CapLens(vg, cx, cy, r, false, C(42, 79, 155));
    } else if (strcmp(cc, "FR") == 0) {
        FCircle(vg, cx, cy, r, C(244, 244, 244));
        nvgBeginPath(vg); nvgArc(vg, cx, cy, r, Rad(90.f), Rad(270.f), NVG_CW); nvgClosePath(vg); nvgFillColor(vg, C(42, 79, 155)); nvgFill(vg);
        nvgBeginPath(vg); nvgArc(vg, cx, cy, r, Rad(270.f), Rad(450.f), NVG_CW); nvgClosePath(vg); nvgFillColor(vg, C(200, 51, 58)); nvgFill(vg);
    } else if (strcmp(cc, "PT") == 0) {
        FCircle(vg, cx, cy, r, C(217, 59, 59));
        nvgBeginPath(vg); nvgArc(vg, cx, cy, r, Rad(90.f), Rad(270.f), NVG_CW); nvgClosePath(vg); nvgFillColor(vg, C(31, 138, 76)); nvgFill(vg);
        FCircle(vg, cx - r * 0.22f, cy, r * 0.26f, C(242, 194, 48));
    }
    SCircle(vg, cx, cy, r, C(255, 255, 255, 50), 1.2f);
}
static void ChipExtra(NVGcontext* vg, float cx, float cy, float r, const char* txt) {
    FCircle(vg, cx, cy, r, C(255, 255, 255, 22));
    SCircle(vg, cx, cy, r, C(255, 255, 255, 34), 1.1f);
    TxtA(vg, txt, cx, cy + 0.5f, 8.2f, 1, C(201, 191, 208), 1);
}

// ------------------------------------------------------------------ cadeia / textos
static bool VpnOn(const UiSnapshot& s) {
    if (s.vpn == 0) return s.protonDetected;
    if (s.vpn == 1) return s.anyVpnDetected;
    return true;
}
static std::wstring VpnLabel(const UiSnapshot& s) {
    if (s.vpn == 0 || s.vpn == 1) return L"VPN";
    return L"";
}
static std::wstring ProxyWord(const UiSnapshot& s, bool ptStyle) {
    if (s.proxyMode == 1) return T(L"Proxy manual", L"Manual proxy");
    if (ptStyle) return T(L"Proxy PT", L"PT proxy");
    return T(L"Proxy gr\u00e1tis", L"Free proxy");
}
static std::wstring ChainText(const UiSnapshot& s) {
    std::wstring t;
    std::wstring v = VpnLabel(s);
    if (!v.empty()) t += v + L" \u2192 ";
    if (s.profile == 1) t += ProxyWord(s, true);
    else if (s.profile == 3) t += T(L"Proxy \u2192 Tor \u2192 ", L"Proxy \u2192 Tor \u2192 ") + ProxyWord(s, false);
    else t += L"Tor \u2192 " + ProxyWord(s, false);
    t += T(L" \u2192 Destino", L" \u2192 Destination");
    return t;
}
// st: 1 = ligado (verde), 0 = desligado (cinza), 2 = falha (vermelho), 3 = a ligar (ambar)
struct Step { std::wstring name, hint; int st = 1; };
static std::wstring HostOfTag(const std::wstring& tag) {
    size_t p = tag.rfind(L':');
    return p == std::wstring::npos ? tag : tag.substr(0, p);
}
static std::vector<Step> ChainSteps(const UiSnapshot& s) {
    std::vector<Step> v;
    bool conn = (s.state == ST_CONNECTED);
    bool connecting = (s.state == ST_CONNECTING);
    bool on = conn;
    std::wstring off = T(L"desligado", L"off");
    std::wstring wait = T(L"a ligar", L"connecting");
    if (s.vpn == 0 || s.vpn == 1) {
        bool vpnOn = VpnOn(s);
        std::wstring hint = vpnOn ? (s.vpnIp.empty() ? T(L"ligada", L"on") : s.vpnIp) : T(L"desligada", L"off");
        v.push_back({ L"VPN", hint, vpnOn ? 1 : ((s.state == ST_CONNECTED || s.state == ST_CONNECTING) ? 2 : 0) });
    }
    std::wstring torHint = s.torExitIp.empty() ? T(L"3 relays", L"3 relays") : s.torExitIp;
    std::wstring proxyHint = s.proxyTag.empty() ? L"" : HostOfTag(s.proxyTag);
    if (s.profile == 1) {
        if (s.proxyMode == 1) v.push_back({ T(L"Proxy manual", L"Manual proxy"),
            !on ? (connecting ? wait : off) : (proxyHint.empty() ? T(L"sem Tor", L"no Tor") : proxyHint), on ? 1 : (connecting ? 3 : 0) });
        else v.push_back({ T(L"Proxy PT", L"PT proxy"),
            !on ? (connecting ? wait : off) : (proxyHint.empty() ? T(L"sem Tor", L"no Tor") : proxyHint), on ? 1 : (connecting ? 3 : 0) });
        v.push_back({ T(L"Destino", L"Destination"), on ? T(L"direto", L"direct") : (connecting ? wait : off), on ? 1 : (connecting ? 3 : 0) });
    } else if (s.profile == 3) {
        // Ultra anonimato: VPN -> proxy de entrada -> Tor -> proxy de saida -> destino
        bool ehave = !s.entryProxyTag.empty();
        int est = conn ? (ehave ? 1 : 0) : (connecting ? 3 : 0);
        std::wstring eh = conn ? (ehave ? HostOfTag(s.entryProxyTag) : T(L"sem proxy", L"no proxy"))
                               : (connecting ? wait : off);
        v.push_back({ T(L"Proxy entrada", L"Entry proxy"), eh, est });
        std::wstring th = conn ? torHint : (connecting ? (wait + (s.bootstrap > 0 ? L" " + std::to_wstring(s.bootstrap) + L"%" : L"")) : off);
        v.push_back({ L"Tor", th, conn ? 1 : (connecting ? 3 : 0) });
        if (s.proxyMode == 1) v.push_back({ T(L"Proxy manual", L"Manual proxy"),
            !on ? (connecting ? wait : off) : (proxyHint.empty() ? T(L"IP fixo", L"fixed IP") : proxyHint), on ? 1 : (connecting ? 3 : 0) });
        else if (conn && proxyHint.empty()) v.push_back({ T(L"Proxy gr\u00e1tis", L"Free proxy"),
            T(L"sa\u00edda via Tor", L"Tor exit"), 0 });
        else v.push_back({ T(L"Proxy gr\u00e1tis", L"Free proxy"),
            !on ? (connecting ? wait : off) : (proxyHint.empty() ? T(L"IP aleat\u00f3rio", L"random IP") : proxyHint), on ? 1 : (connecting ? 3 : 0) });
        v.push_back({ T(L"Destino", L"Destination"), on ? T(L"DNS remoto", L"remote DNS") : (connecting ? wait : off), on ? 1 : (connecting ? 3 : 0) });
    } else if (s.profile != 1) {
        std::wstring th = conn ? torHint : (connecting ? (wait + (s.bootstrap > 0 ? L" " + std::to_wstring(s.bootstrap) + L"%" : L"")) : off);
        v.push_back({ L"Tor", th, conn ? 1 : (connecting ? 3 : 0) });
        if (s.proxyMode == 1) v.push_back({ T(L"Proxy manual", L"Manual proxy"),
            !on ? (connecting ? wait : off) : (proxyHint.empty() ? T(L"IP fixo", L"fixed IP") : proxyHint), on ? 1 : (connecting ? 3 : 0) });
        else if (conn && proxyHint.empty()) v.push_back({ T(L"Proxy gr\u00e1tis", L"Free proxy"),
            T(L"sa\u00edda via Tor", L"Tor exit"), 0 });
        else v.push_back({ T(L"Proxy gr\u00e1tis", L"Free proxy"),
            !on ? (connecting ? wait : off) : (proxyHint.empty() ? T(L"IP aleat\u00f3rio", L"random IP") : proxyHint), on ? 1 : (connecting ? 3 : 0) });
        v.push_back({ T(L"Destino", L"Destination"), on ? T(L"DNS remoto", L"remote DNS") : (connecting ? wait : off), on ? 1 : (connecting ? 3 : 0) });
    } else {
        std::wstring th = conn ? torHint : (connecting ? (wait + (s.bootstrap > 0 ? L" " + std::to_wstring(s.bootstrap) + L"%" : L"")) : off);
        v.push_back({ L"Tor", th, conn ? 1 : (connecting ? 3 : 0) });
        v.push_back({ T(L"Destino", L"Destination"), on ? T(L"DNS remoto", L"remote DNS") : (connecting ? wait : off), on ? 1 : (connecting ? 3 : 0) });
    }
    return v;
}
static std::wstring ProfileLong(const UiSnapshot& s) {
    if (s.profile == 3) return T(L"Ultra anonimato (VPN + proxy + Tor + proxy)", L"Ultra anonymity (VPN + proxy + Tor + proxy)");
    if (s.profile == 1) return T(L"Portugal (proxy PT, sem Tor)", L"Portugal (PT proxy, no Tor)");
    if (s.profile == 2) return T(L"Rotativo (proxy mundial)", L"Rotating (worldwide proxy)");
    return T(L"Mundial (Tor + proxy gr\u00e1tis)", L"Worldwide (Tor + free proxy)");
}

// ------------------------------------------------------------------ ciclo de vida UI
static bool LoadFonts(NVGcontext* vg) {
    std::wstring dir = JoinPath(ExeDir(), L"fonts");
    fontsKeep[0] = ReadFileUtf8(JoinPath(dir, L"Inter-Regular.ttf"));
    fontsKeep[1] = ReadFileUtf8(JoinPath(dir, L"Inter-SemiBold.ttf"));
    fontsKeep[2] = ReadFileUtf8(JoinPath(dir, L"Inter-Bold.ttf"));
    if (fontsKeep[0].empty() || fontsKeep[1].empty() || fontsKeep[2].empty()) return false;
    nvgCreateFontMem(vg, "reg", (unsigned char*)fontsKeep[0].data(), (int)fontsKeep[0].size(), 0);
    nvgCreateFontMem(vg, "semi", (unsigned char*)fontsKeep[1].data(), (int)fontsKeep[1].size(), 0);
    nvgCreateFontMem(vg, "bold", (unsigned char*)fontsKeep[2].data(), (int)fontsKeep[2].size(), 0);
    return true;
}

bool Ui::Create(App* app, bool startInTray) {
    app_ = app;
    SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) return false;

    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    int W = 1120, H = 716;
    SDL_Rect ub{};
    if (SDL_GetDisplayUsableBounds(0, &ub) == 0 && ub.w > 0 && ub.h > 0) {
        float f = std::min(1.f, std::min((ub.w * 0.96f) / 1120.f, (ub.h * 0.92f) / 716.f));
        W = (int)(1120 * f);
        H = (int)(716 * f);
    }
    win_ = SDL_CreateWindow("GunRoute", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H,
                            SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win_) return false;
    gl_ = SDL_GL_CreateContext(win_);
    if (!gl_) return false;
    SDL_GL_MakeCurrent(win_, gl_);
    SDL_GL_SetSwapInterval(1);
    if (!GrLoadGL()) return false;
    vg_ = nvgCreateGL2(NVG_ANTIALIAS | NVG_STENCIL_STROKES);
    if (!vg_) return false;
    LoadFonts(vg_);
    SDL_StartTextInput();
    AddTray();

    app_->SetNotify([this](const std::wstring& title, const std::wstring& msg) {
        std::lock_guard<std::mutex> lk(notifyMx_);
        notifyTitle_ = title;
        notifyMsg_ = msg;
        notifyPending_ = true;
    });

    if (startInTray) SDL_HideWindow(win_);
    else SDL_ShowWindow(win_);
    SDL_GL_GetDrawableSize(win_, &drawW_, &drawH_);
    SDL_GetWindowSize(win_, &winW_, &winH_);
    lastTick_ = NowMs();
    return true;
}

void Ui::ShowFromTray() {
    SDL_ShowWindow(win_);
    SDL_RaiseWindow(win_);
    SDL_RestoreWindow(win_);
    dirty_ = true;
}

#ifdef _WIN32
static const UINT WM_GR_TRAY = WM_APP + 51;
static const wchar_t* kTrayClass = L"GunRouteTrayWnd";

// Janela propria (invisivel) so para a bandeja: nao depende do window proc do SDL.
static LRESULT CALLBACK GrTrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return TRUE;
    }
    Ui* ui = (Ui*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_GR_TRAY) {
        if (ui) ui->OnWinMsg(msg, (unsigned long long)wParam, (long long)lParam);
        return 0;
    }
    if (msg == WM_COMMAND) {
        if (ui) ui->OnWinMsg(msg, (unsigned long long)wParam, (long long)lParam);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
#endif
void Ui::AddTray() {
#ifdef _WIN32
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = GrTrayWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kTrayClass;
    RegisterClassW(&wc); // pode ja existir
    HWND hwnd = CreateWindowExW(0, kTrayClass, L"GunRouteTray", WS_OVERLAPPED, 0, 0, 0, 0,
                                nullptr, nullptr, hInst, this);
    if (!hwnd) {
        Log("tray: falha ao criar janela da bandeja (" + std::to_string((int)GetLastError()) + ")");
        return;
    }
    trayHwnd_ = hwnd;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_GR_TRAY;
    HICON ic = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    if (!ic) ic = LoadIconW(nullptr, IDI_APPLICATION);
    nid.hIcon = ic;
    wcscpy_s(nid.szTip, L"GunRoute");
    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    Log(std::string("tray: ") + (trayAdded_ ? "icone adicionado" : "falha ao adicionar icone"));
#endif
}

void Ui::RemoveTray() {
#ifdef _WIN32
    if (trayAdded_ && trayHwnd_) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = (HWND)trayHwnd_;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }
    trayAdded_ = false;
    if (trayHwnd_) {
        DestroyWindow((HWND)trayHwnd_);
        trayHwnd_ = nullptr;
    }
#endif
}

void Ui::ShowBalloon(const std::wstring& title, const std::wstring& msg) {
#ifdef _WIN32
    if (!trayAdded_ || !trayHwnd_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = (HWND)trayHwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, msg.c_str(), _TRUNCATE);
    nid.dwInfoFlags = NIIF_INFO;
    nid.uTimeout = 6000;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
#else
    (void)title; (void)msg;
#endif
}

void Ui::HideToTray() {
#ifdef _WIN32
    if (!trayAdded_) { running_ = false; return; }
    SDL_HideWindow(win_);
    if (!trayHintShown_) {
        trayHintShown_ = true;
        ShowBalloon(L"GunRoute", T(L"O GunRoute continua em segundo plano. Clique no icone da bandeja para abrir.", L"GunRoute keeps running in the background. Click the tray icon to open it."));
    }
#else
    running_ = false;
#endif
}

void Ui::OpenPanel(int p) {
    if (p == panel_) { panel_ = -1; return; }
    panel_ = p;
    UiSnapshot s = app_->Snapshot();
    if (p == 3) {
        fields_[0] = std::to_wstring(s.httpPort);
        fields_[1] = std::to_wstring(s.socksPort);
        fields_[2] = std::to_wstring(s.torSocksPort);
        fields_[3] = std::to_wstring(s.torControlPort);
        fields_[4] = std::to_wstring(s.rotationMinutes);
        autostartEdit_ = s.autostart;
        sysProxyEdit_ = s.systemProxy;
        bindAllEdit_ = s.bindAll;
        vpnEdit_ = s.vpn;
        proxyModeEdit_ = s.proxyMode;
        proxyManualEdit_ = s.proxyManual;
        langEdit_ = s.lang;
        focus_ = 0;
        settingsMsg_.clear();
    }
    dirty_ = true;
}

static bool ParseIntField(const std::wstring& s, int* out) {
    if (s.empty() || s.size() > 6) return false;
    long v = 0;
    for (wchar_t c : s) {
        if (c < L'0' || c > L'9') return false;
        v = v * 10 + (c - L'0');
    }
    if (v > 1000000) return false;
    *out = (int)v;
    return true;
}
static bool ValidManualProxyText(const std::string& spec) {
    std::string s = Trim(spec);
    size_t scheme = s.find("://");
    if (scheme != std::string::npos) s = s.substr(scheme + 3);
    size_t slash = s.find('/');
    if (slash != std::string::npos) s = s.substr(0, slash);
    size_t colon = s.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= s.size()) return false;
    std::string h = s.substr(0, colon), p = s.substr(colon + 1);
    if (h.empty() || h.size() > 120 || p.empty() || p.size() > 5) return false;
    for (char c : h) if (!(isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_')) return false;
    for (char c : p) if (c < '0' || c > '9') return false;
    int pv = atoi(p.c_str());
    return pv >= 1 && pv <= 65535;
}

void Ui::SaveSettings() {
    int v[5];
    for (int i = 0; i < 5; ++i) {
        if (!ParseIntField(fields_[i], &v[i])) {
            settingsMsg_ = T(L"Valores inv\u00e1lidos. Use apenas n\u00fameros.", L"Invalid values. Use numbers only.");
            return;
        }
    }
    if (v[0] < 1 || v[0] > 65535 || v[1] < 1 || v[1] > 65535 || v[2] < 1 || v[2] > 65535 ||
        v[3] < 1 || v[3] > 65535 || v[4] < 1 || v[4] > 1440) {
        settingsMsg_ = T(L"Portas 1-65535 e rota\u00e7\u00e3o 1-1440 minutos.", L"Ports 1-65535 and rotation 1-1440 minutes.");
        return;
    }
    if (v[0] == v[1] || v[2] == v[3]) {
        settingsMsg_ = T(L"As portas n\u00e3o podem coincidir entre si.", L"Ports must not collide with each other.");
        return;
    }
    std::string manual = Trim(W2U(proxyManualEdit_));
    if (proxyModeEdit_ == 1) {
        if (!ValidManualProxyText(manual)) {
            settingsMsg_ = T(L"Proxy manual inv\u00e1lido. Use host:porta (ex.: 1.2.3.4:8080).", L"Invalid manual proxy. Use host:port (e.g. 1.2.3.4:8080).");
            return;
        }
        // normaliza
        std::string s = manual;
        size_t scheme = s.find("://");
        if (scheme != std::string::npos) s = s.substr(scheme + 3);
        size_t slash = s.find('/');
        if (slash != std::string::npos) s = s.substr(0, slash);
        size_t colon = s.rfind(':');
        manual = s.substr(0, colon) + ":" + std::to_string(atoi(s.substr(colon + 1).c_str()));
    }
    Config c = app_->config();
    c.httpPort = v[0];
    c.socksPort = v[1];
    c.torSocksPort = v[2];
    c.torControlPort = v[3];
    c.rotationMinutes = v[4];
    c.autostart = autostartEdit_;
    c.systemProxy = sysProxyEdit_;
    c.bindAll = bindAllEdit_;
    c.vpn = vpnEdit_;
    c.proxyMode = proxyModeEdit_;
    c.proxyManual = manual;
    c.lang = langEdit_;
    panel_ = -1;
    settingsMsg_.clear();
    app_->ApplyConfig(c);
}

void Ui::OpenLog() {
    std::wstring p = App::LogPath();
#ifdef _WIN32
    std::wstring params = L"\"" + p + L"\"";
    ShellExecuteW(nullptr, L"open", L"notepad.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::string cmd = "open -t \"" + W2U(p) + "\" >/dev/null 2>&1 &";
    (void)std::system(cmd.c_str());
#else
    std::string cmd = "xdg-open \"" + W2U(p) + "\" >/dev/null 2>&1 &";
    (void)std::system(cmd.c_str());
#endif
}

void Ui::OnClick(int id) {
    if (id == 0) return;
    UiSnapshot s = app_->Snapshot();
    if (id != R_PANEL_BG && id != R_PANEL_CLOSE && id != R_PANEL_CANCEL && id != R_PANEL_SAVE &&
        id < R_FIELD0 && panel_ >= 0) {
        // clicar fora dos controlos do painel fecha-o
        if (id >= R_TOOL0 && id <= R_TOOL4) { panel_ = -1; OnClick(id); return; }
        panel_ = -1;
    }
    switch (id) {
    case R_MIN: SDL_MinimizeWindow(win_); break;
    case R_MAX: ToggleMaximize(); break;
    case R_CLOSE: HideToTray(); break;
    case R_PROF0: panel_ = -1; app_->SelectProfile(3); break; // Ultra (topo)
    case R_PROF1: panel_ = -1; app_->SelectProfile(0); break;
    case R_PROF2: panel_ = -1; app_->SelectProfile(1); break;
    case R_PROF3: panel_ = -1; app_->SelectProfile(2); break;
    case R_PRIMARY:
        if (s.state == ST_CONNECTED) app_->Rotate();
        else if (s.state != ST_CONNECTING) app_->Connect();
        break;
    case R_GHOST:
        if (s.state == ST_CONNECTED || s.state == ST_CONNECTING || s.state == ST_ERROR) app_->Disconnect();
        break;
    case R_TOOL0: case R_TOOL1: case R_TOOL2: case R_TOOL3: case R_TOOL4: {
        int i = id - R_TOOL0;
        if (i == 2) { OpenLog(); break; }
        OpenPanel(i == 0 ? 0 : i == 1 ? 1 : i == 3 ? 2 : 3);
        break;
    }
    case R_PANEL_CLOSE: case R_PANEL_BG: case R_PANEL_CANCEL:
        panel_ = -1;
        break;
    case R_PANEL_SAVE:
        SaveSettings();
        break;
    case R_FIELD0: case R_FIELD1: case R_FIELD2: case R_FIELD3: case R_FIELD4:
        focus_ = id - R_FIELD0;
        break;
    case R_PROXY_FIELD:
        focus_ = 5;
        break;
    case R_AUTOSTART:
        autostartEdit_ = !autostartEdit_;
        break;
    case R_SYSPROXY:
        sysProxyEdit_ = !sysProxyEdit_;
        break;
    case R_BINDALL:
        bindAllEdit_ = !bindAllEdit_;
        break;
    case R_VPN0: vpnEdit_ = 0; break;
    case R_VPN1: vpnEdit_ = 1; break;
    case R_VPN2: vpnEdit_ = 2; break;
    case R_PROXY0: proxyModeEdit_ = 0; break;
    case R_PROXY1: proxyModeEdit_ = 1; focus_ = 5; break;
    case R_LANG0: langEdit_ = 0; break;
    case R_LANG1: langEdit_ = 1; break;
    case R_LANG2: langEdit_ = 2; break;
    }
    dirty_ = true;
}

void Ui::ToggleMaximize() {
#ifdef _WIN32
    // Janela sem moldura e sem WS_THICKFRAME: SDL_MaximizeWindow nao faz nada no Windows.
    // Maximiza manualmente para a area util do monitor e restaura as dimensoes anteriores.
    if (!maxed_) {
        SDL_GetWindowPosition(win_, &restoreX_, &restoreY_);
        SDL_GetWindowSize(win_, &restoreW_, &restoreH_);
        int di = SDL_GetWindowDisplayIndex(win_);
        SDL_Rect ub{};
        if (di < 0 || SDL_GetDisplayUsableBounds(di, &ub) != 0) SDL_GetDisplayUsableBounds(0, &ub);
        if (ub.w > 0 && ub.h > 0) {
            SDL_SetWindowSize(win_, ub.w, ub.h);
            SDL_SetWindowPosition(win_, ub.x, ub.y);
            maxed_ = true;
        }
    } else if (restoreW_ > 0 && restoreH_ > 0) {
        SDL_SetWindowSize(win_, restoreW_, restoreH_);
        SDL_SetWindowPosition(win_, restoreX_, restoreY_);
        maxed_ = false;
    }
#else
    Uint32 fl = SDL_GetWindowFlags(win_);
    if (fl & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(win_);
    else SDL_MaximizeWindow(win_);
#endif
    SDL_GL_GetDrawableSize(win_, &drawW_, &drawH_);
    SDL_GetWindowSize(win_, &winW_, &winH_);
    dirty_ = true;
}

void Ui::OnTrayCmd(int id) {
    switch (id) {
    case 40001: ShowFromTray(); break;
    case 40002: app_->Connect(); break;
    case 40003: app_->Disconnect(); break;
    case 40004: app_->Rotate(); break;
    case 40011: app_->SelectProfile(3); break;
    case 40012: app_->SelectProfile(0); break;
    case 40013: app_->SelectProfile(1); break;
    case 40014: app_->SelectProfile(2); break;
    case 40021: ShowFromTray(); OpenPanel(3); break;
    case 40022: OpenLog(); break;
    case 40030: running_ = false; break;
    }
    dirty_ = true;
}

void Ui::ShowTrayMenu() {
#ifdef _WIN32
    if (!trayHwnd_) return;
    UiSnapshot s = app_->Snapshot();
    HWND hwnd = (HWND)trayHwnd_;
    HMENU m = CreatePopupMenu();
    auto add = [&](UINT flags, int id, const std::wstring& label) {
        AppendMenuW(m, flags, (UINT_PTR)id, label.c_str());
    };
    add(MF_STRING, 40001, T(L"Mostrar GunRoute", L"Show GunRoute"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    bool connected = (s.state == ST_CONNECTED);
    bool busy = (s.state == ST_CONNECTING);
    add(MF_STRING | ((connected || busy) ? MF_GRAYED : 0), 40002, T(L"Ligar", L"Connect"));
    add(MF_STRING | (!connected && !busy ? MF_GRAYED : 0), 40003, T(L"Desligar", L"Disconnect"));
    add(MF_STRING | (!connected ? MF_GRAYED : 0), 40004, T(L"Novo IP", L"New IP"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(MF_STRING | (s.profile == 3 ? MF_CHECKED : 0), 40011, T(L"Ultra anonimato (VPN + proxy + Tor + proxy)", L"Ultra anonymity (VPN + proxy + Tor + proxy)"));
    add(MF_STRING | (s.profile == 0 ? MF_CHECKED : 0), 40012, T(L"Mundial (Tor + proxy)", L"Worldwide (Tor + proxy)"));
    add(MF_STRING | (s.profile == 1 ? MF_CHECKED : 0), 40013, T(L"Portugal (proxy PT)", L"Portugal (PT proxy)"));
    add(MF_STRING | (s.profile == 2 ? MF_CHECKED : 0), 40014, T(L"Rotativo (mundo)", L"Rotating (worldwide)"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(MF_STRING, 40021, T(L"Defini\u00e7\u00f5es", L"Settings"));
    add(MF_STRING, 40022, T(L"Abrir registo", L"Open log"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(MF_STRING, 40030, T(L"Sair", L"Quit"));
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (cmd) OnTrayCmd(cmd);
#endif
}

void Ui::OnWinMsg(unsigned int msg, unsigned long long wParam, long long lParam) {
#ifdef _WIN32
    if (msg == WM_GR_TRAY) {
        UINT ev = LOWORD((DWORD)lParam);
        Log(std::string("tray: evento ") + std::to_string((unsigned)ev));
        if (ev == WM_LBUTTONUP || ev == WM_LBUTTONDBLCLK) ShowFromTray();
        else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) ShowTrayMenu();
    } else if (msg == WM_COMMAND) {
        OnTrayCmd((int)LOWORD((DWORD)wParam));
    }
#endif
    (void)msg; (void)wParam; (void)lParam;
}

// ------------------------------------------------------------------ geometria / eventos
void Ui::AddHit(int id, float x, float y, float w, float h) {
    hits_.push_back(Hit{ id, x, y, w, h });
}

void Ui::ComputeTransform(int dw, int dh) {
    drawW_ = std::max(1, dw);
    drawH_ = std::max(1, dh);
    scale_ = std::min((float)drawW_ / 1120.f, (float)drawH_ / 720.f);
    if (scale_ <= 0.f) scale_ = 1.f;
    float lw = drawW_ / scale_, lh = drawH_ / scale_;
    offX_ = (lw - 1120.f) * 0.5f;
    offY_ = (lh - 720.f) * 0.5f;
}

void Ui::ToLogical(int mx, int my, float* lx, float* ly) const {
    float px = (float)mx * ((float)drawW_ / std::max(1, winW_));
    float py = (float)my * ((float)drawH_ / std::max(1, winH_));
    *lx = px / scale_ - offX_;
    *ly = py / scale_ - offY_;
}

int Ui::HitTest(float x, float y) const {
    for (int i = (int)hits_.size() - 1; i >= 0; --i) {
        const Hit& h = hits_[i];
        if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) return h.id;
    }
    return 0;
}

void Ui::HandleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_QUIT:
        if (trayAdded_) HideToTray();
        else running_ = false;
        break;
    case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_EXPOSED ||
            e.window.event == SDL_WINDOWEVENT_MAXIMIZED || e.window.event == SDL_WINDOWEVENT_RESTORED) {
            SDL_GL_GetDrawableSize(win_, &drawW_, &drawH_);
            SDL_GetWindowSize(win_, &winW_, &winH_);
            dirty_ = true;
        }
        break;
    case SDL_MOUSEMOTION: {
        if (dragging_) {
            if (!(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK)) {
                dragging_ = false;
                break;
            }
            int gx, gy;
            SDL_GetGlobalMouseState(&gx, &gy);
            SDL_SetWindowPosition(win_, dragWinX_ + (gx - dragMouseX_), dragWinY_ + (gy - dragMouseY_));
            break;
        }
        float lx, ly;
        ToLogical(e.motion.x, e.motion.y, &lx, &ly);
        int id = HitTest(lx, ly);
        if (id != hover_) { hover_ = id; dirty_ = true; }
        break;
    }
    case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_LEFT) {
            float lx, ly;
            ToLogical(e.button.x, e.button.y, &lx, &ly);
            int id = HitTest(lx, ly);
            if (id == 0 && panel_ < 0 && ly < 40) {
                if (e.button.clicks >= 2) {
                    ToggleMaximize();
                } else {
                    dragging_ = true;
                    SDL_GetWindowPosition(win_, &dragWinX_, &dragWinY_);
                    SDL_GetGlobalMouseState(&dragMouseX_, &dragMouseY_);
                }
            } else {
                OnClick(id);
            }
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT) dragging_ = false;
        break;
    case SDL_TEXTINPUT:
        if (panel_ == 3 && focus_ >= 0 && focus_ <= 5) {
            std::string in = e.text.text;
            if (focus_ == 5) {
                for (char c : in) {
                    unsigned char u = (unsigned char)c;
                    if (isalnum(u) || c == '.' || c == ':' || c == '-' || c == '_') {
                        if (proxyManualEdit_.size() < 64) proxyManualEdit_.push_back((wchar_t)tolower(u));
                    }
                }
            } else {
                std::wstring& f = fields_[focus_];
                for (unsigned char u : in) {
                    if (u >= '0' && u <= '9' && f.size() < 6) f.push_back((wchar_t)u);
                }
            }
            dirty_ = true;
        }
        break;
    case SDL_KEYDOWN: {
        SDL_Keycode k = e.key.keysym.sym;
        if (k == SDLK_ESCAPE) {
            if (panel_ >= 0) { panel_ = -1; dirty_ = true; }
            else if (trayAdded_) HideToTray();
            break;
        }
        if (panel_ == 3 && focus_ >= 0 && focus_ <= 5) {
            if (k == SDLK_BACKSPACE) {
                if (focus_ == 5) { if (!proxyManualEdit_.empty()) proxyManualEdit_.pop_back(); }
                else if (!fields_[focus_].empty()) fields_[focus_].pop_back();
                dirty_ = true;
            } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
                SaveSettings();
                dirty_ = true;
            } else if (k == SDLK_TAB) {
                focus_ = (focus_ + 1) % 6;
                dirty_ = true;
            }
        }
        break;
    }
    default: break;
    }
}

void Ui::Loop() {
    lastTick_ = NowMs();
    while (running_) {
        {
            std::lock_guard<std::mutex> lk(notifyMx_);
            if (notifyPending_) {
                notifyPending_ = false;
                ShowBalloon(notifyTitle_, notifyMsg_);
            }
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) HandleEvent(e);
        long long now = NowMs();
        if (now - lastTick_ >= 1000) {
            lastTick_ = now;
            app_->Tick();
            dirty_ = true;
        }
        UiSnapshot s = app_->Snapshot();
        bool anim = (s.state == ST_CONNECTED || s.state == ST_CONNECTING);
        if (anim && now - lastAnim_ >= 66) {
            lastAnim_ = now;
            dirty_ = true;
        }
        if (dirty_) {
            Paint(s);
            dirty_ = false;
        }
        SDL_Delay(8);
    }
    RemoveTray();
    if (vg_) { nvgDeleteGL2(vg_); vg_ = nullptr; }
    if (gl_) { SDL_GL_DeleteContext(gl_); gl_ = nullptr; }
    if (win_) { SDL_DestroyWindow(win_); win_ = nullptr; }
    SDL_Quit();
}

void Ui::Paint(const UiSnapshot& s) {
    SDL_GL_GetDrawableSize(win_, &drawW_, &drawH_);
    SDL_GetWindowSize(win_, &winW_, &winH_);
    ComputeTransform(drawW_, drawH_);
    glViewport(0, 0, drawW_, drawH_);
    glClearColor(23.f / 255.f, 16.f / 255.f, 27.f / 255.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    float lw = drawW_ / scale_, lh = drawH_ / scale_;
    nvgBeginFrame(vg_, lw, lh, scale_);
    nvgSave(vg_);
    nvgTranslate(vg_, offX_, offY_);
    DrawAll(s);
    nvgRestore(vg_);
    nvgEndFrame(vg_);
    SDL_GL_SwapWindow(win_);
}

void Ui::DrawAll(const UiSnapshot& s) {
    hits_.clear();
    NVGcontext* vg = vg_;
    const float W = 1120.f, H = 720.f;
    long long nowSec = (long long)time(nullptr);
    bool connected = s.state == ST_CONNECTED;
    bool connecting = s.state == ST_CONNECTING;

    // fundo
    nvgBeginPath(vg); nvgRect(vg, 0, 0, W, H);
    nvgFillPaint(vg, nvgLinearGradient(vg, 0, 0, W, H, C(51, 32, 47), C(23, 16, 27)));
    nvgFill(vg);
    nvgBeginPath(vg); nvgRect(vg, 0, 0, W, H);
    nvgFillPaint(vg, nvgRadialGradient(vg, 150, 30, 10, 560, C(126, 78, 112, 120), C(126, 78, 112, 0)));
    nvgFill(vg);
    nvgBeginPath(vg); nvgRect(vg, 0, 0, W, H);
    nvgFillPaint(vg, nvgRadialGradient(vg, W - 140, H - 40, 10, 520, C(72, 46, 112, 130), C(72, 46, 112, 0)));
    nvgFill(vg);

    // sidebar
    nvgBeginPath(vg); nvgRect(vg, 0, 40, 252, H - 40);
    nvgFillPaint(vg, nvgLinearGradient(vg, 0, 40, 0, H, C(22, 15, 25, 158), C(15, 10, 18, 224)));
    nvgFill(vg);
    nvgBeginPath(vg); nvgMoveTo(vg, 252.5f, 40); nvgLineTo(vg, 252.5f, H);
    nvgStrokeColor(vg, C(255, 255, 255, 14)); nvgStrokeWidth(vg, 1.f); nvgStroke(vg);

    // barra de titulo
    GradV(vg, 12, 8, 24, 24, 7, C(131, 117, 255), C(90, 72, 239));
    nvgBeginPath(vg);
    nvgMoveTo(vg, 18, 16.5f); nvgLineTo(vg, 22.5f, 12.8f);
    nvgMoveTo(vg, 18, 16.5f); nvgLineTo(vg, 22.5f, 20.2f);
    nvgStrokeColor(vg, C(255, 255, 255, 235)); nvgStrokeWidth(vg, 1.4f); nvgLineCap(vg, NVG_ROUND); nvgStroke(vg);
    FCircle(vg, 18, 16.5f, 2.0f, C(255, 255, 255));
    FCircle(vg, 22.6f, 12.7f, 1.8f, C(255, 255, 255));
    FCircle(vg, 22.6f, 20.3f, 1.8f, C(255, 255, 255));
    Txt(vg, L"GunRoute", 45, 20, 13, 1, C(246, 241, 247));
    {
        int wx[3] = { (int)(W - 138), (int)(W - 92), (int)(W - 46) };
        int wids[3] = { R_MIN, R_MAX, R_CLOSE };
        int wics[3] = { IC_MIN, IC_MAX, IC_CLOSE };
        for (int i = 0; i < 3; ++i) {
            bool hv = hover_ == wids[i];
            if (hv) FRect(vg, (float)wx[i], 0, 46, 40, 0, i == 2 ? C(224, 59, 78, 235) : C(255, 255, 255, 20));
            DrawIcon(vg, wics[i], (float)wx[i] + 17, 14, 12, 12, (hv && i == 2) ? C(255, 255, 255) : C(181, 170, 188), 1.35f);
            AddHit(wids[i], (float)wx[i], 0, 46, 40);
        }
    }

    // busca
    FRect(vg, 12, 52, 228, 36, 9, C(255, 255, 255, 10));
    SRect(vg, 12, 52, 228, 36, 9, C(255, 255, 255, 16), 1.f);
    DrawIcon(vg, IC_SEARCH, 24, 63, 14, 14, C(156, 144, 164), 1.6f);
    Txt(vg, T(L"Navegar...", L"Search..."), 46, 70, 12, 0, C(156, 144, 164));
    FRect(vg, 190, 60, 40, 20, 5, C(255, 255, 255, 14));
    Txt(vg, L"Ctrl F", 210, 70, 9.5f, 0, C(156, 144, 164), 1);

    // modos
    Txt(vg, T(L"MODOS", L"MODES"), 20, 112, 9.5f, 1, C(143, 131, 151));
    {
        // Ordem visual: Ultra no topo, depois Mundial, Portugal, Rotativo.
        static const int pids[4] = { 3, 0, 1, 2 };
        std::wstring pn[4] = { T(L"Ultra anonimato", L"Ultra anonymity"), T(L"Mundial", L"Worldwide"), L"Portugal", T(L"Rotativo", L"Rotating") };
        std::wstring ps[4] = { T(L"VPN + proxy + Tor + proxy", L"VPN + proxy + Tor + proxy"),
                               T(L"Anonimato máximo via Tor", L"Maximum anonymity via Tor"),
                               T(L"Proxy PT grátis, sem Tor", L"Free PT proxy, no Tor"),
                               T(L"Proxy grátis mundial", L"Free worldwide proxy") };
        int picons[4] = { IC_SHIELD, IC_GLOBE, IC_PIN, IC_SWAP };
        for (int i = 0; i < 4; ++i) {
            float top = 124.f + i * 58.f;
            bool sel = (s.profile == pids[i]);
            bool hv = hover_ == (R_PROF0 + i);
            if (sel) {
                GradV(vg, 12, top, 228, 52, 11, C(109, 94, 252, 61), C(109, 94, 252, 26));
                SRect(vg, 12, top, 228, 52, 11, C(150, 136, 255, 158), 1.2f);
            } else {
                FRect(vg, 12, top, 228, 52, 11, C(255, 255, 255, hv ? 20 : 10));
                SRect(vg, 12, top, 228, 52, 11, C(255, 255, 255, 14), 1.f);
            }
            if (i == 0) GradV(vg, 22, top + 10, 32, 32, 9, C(255, 92, 122), C(201, 60, 96));
            else if (i == 1) GradV(vg, 22, top + 10, 32, 32, 9, C(122, 107, 255), C(90, 72, 239));
            else if (i == 2) GradV(vg, 22, top + 10, 32, 32, 9, C(47, 211, 154), C(30, 158, 120));
            else GradV(vg, 22, top + 10, 32, 32, 9, C(243, 184, 102), C(201, 133, 63));
            DrawIcon(vg, picons[i], 30, top + 18, 16, 16, C(255, 255, 255, 240), 1.7f);
            Txt(vg, pn[i], 64, top + 18, 13, 1, C(246, 241, 247));
            Txt(vg, ps[i], 64, top + 37, 10.8f, 0, C(169, 158, 177));
            AddHit(R_PROF0 + i, 12, top, 228, 52);
        }
    }

    // cadeia
    Txt(vg, T(L"CADEIA", L"CHAIN"), 20, 366, 9.5f, 1, C(143, 131, 151));
    {
        auto steps = ChainSteps(s);
        float sy0 = 384;
        // LED: aceso (verde), erro (vermelho), desligado (apagado) ou a piscar enquanto liga.
        float tsec = (float)(NowMs() % 1000000ULL) / 1000.f;
        auto drawLed = [&](float lx, float ly, float r, int st, int idx) {
            if (st == 3) {
                float ph = tsec * 1.5f - (float)idx * 0.18f;
                ph -= floorf(ph);
                if (ph < 0.5f) {
                    FCircle(vg, lx, ly, r + 3.f, C(255, 176, 74, 70));
                    FCircle(vg, lx, ly, r, C(255, 176, 74));
                } else {
                    FCircle(vg, lx, ly, r, C(96, 70, 38));
                }
                SCircle(vg, lx, ly, r + 0.5f, C(255, 176, 74, 130), 1.f);
                return;
            }
            if (st == 1) {
                FCircle(vg, lx, ly, r + 3.2f, C(61, 220, 151, 60));
                FCircle(vg, lx, ly, r, C(61, 220, 151));
                SCircle(vg, lx, ly, r - 1.f, C(220, 255, 238, 130), 0.8f);
                return;
            }
            if (st == 2) {
                FCircle(vg, lx, ly, r + 3.2f, C(255, 92, 122, 60));
                FCircle(vg, lx, ly, r, C(255, 92, 122));
                return;
            }
            FCircle(vg, lx, ly, r, C(50, 43, 60));
            SCircle(vg, lx, ly, r + 0.4f, C(255, 255, 255, 30), 1.f);
        };
        auto colName = [](int st) {
            if (st == 2) return C(255, 143, 160);
            if (st == 0) return C(160, 148, 168);
            return C(234, 227, 238);
        };
        auto colHint = [](int st) {
            if (st == 2) return C(255, 122, 145);
            if (st == 3) return C(255, 176, 74);
            if (st == 0) return C(118, 106, 126);
            return C(146, 135, 153);
        };
        auto colLine = [](int a, int b) {
            int w = 0;
            if (a == 2 || b == 2) w = 2;
            else if (a == 3 || b == 3) w = 3;
            else if (a == 1 && b == 1) w = 1;
            if (w == 2) return C(255, 92, 122, 80);
            if (w == 3) return C(255, 176, 74, 80);
            if (w == 1) return C(61, 220, 151, 70);
            return C(116, 104, 124, 60);
        };
        for (size_t i = 0; i < steps.size(); ++i) {
            float yy = sy0 + (float)i * 32.f;
            int st = steps[i].st;
            if (i + 1 < steps.size()) {
                nvgBeginPath(vg); nvgMoveTo(vg, 24.5f, yy + 5); nvgLineTo(vg, 24.5f, yy + 27);
                nvgStrokeColor(vg, colLine(st, steps[i + 1].st)); nvgStrokeWidth(vg, 1.5f); nvgStroke(vg);
            }
            drawLed(24.5f, yy, 4.5f, st, (int)i);
            Txt(vg, steps[i].name, 39, yy, 12.3f, 1, colName(st));
            Txt(vg, steps[i].hint, 230, yy, 10.3f, 0, colHint(st), 2);
        }
        float ny = sy0 + (float)steps.size() * 32.f - 4.f;
        // IP de saida (sempre visivel na cadeia)
        {
            NVGcolor vc = connected ? C(61, 220, 151) : (connecting ? C(255, 176, 74) : C(146, 135, 153));
            Txt(vg, T(L"SAÍDA", L"EXIT"), 20, ny + 4, 9.5f, 1, C(143, 131, 151));
            Txt(vg, s.exitIp.empty() ? L"—" : s.exitIp, 230, ny + 4, 12.5f, 1, vc, 2);
        }
        FRect(vg, 12, ny + 24, 228, 78, 10, C(255, 176, 74, 18));
        SRect(vg, 12, ny + 24, 228, 78, 10, C(255, 176, 74, 38), 1.f);
        std::wstring note;
        if (s.profile == 0) note = T(L"Mundial: Tor + proxy grátis; use Novo IP para trocar. O Rotativo troca sozinho a cada ", L"Worldwide: Tor + free proxy; use New IP to change. Rotating changes automatically every ") + std::to_wstring(s.rotationMinutes) + T(L" min.", L" min.");
        else if (s.profile == 3) note = T(L"Ultra: VPN + proxy grátis de entrada + Tor + proxy grátis de saída. Troca sozinho a cada ", L"Ultra: VPN + free entry proxy + Tor + free exit proxy. Rotates automatically every ") + std::to_wstring(s.rotationMinutes) + T(L" min.", L" min.");
        else if (s.profile == 1) note = (s.proxyMode == 1)
            ? T(L"Modo Portugal: usa apenas o proxy manual por cima da VPN. Não usa Tor.", L"Portugal mode: uses only the manual proxy over the VPN. No Tor.")
            : T(L"Modo Portugal: usa apenas um proxy gratuito português por cima da VPN. Não usa Tor — menor anonimato.", L"Portugal mode: uses only a free Portuguese proxy over the VPN. No Tor — lower anonymity.");
        else note = T(L"O proxy grátis só muda o IP de saída; para anonimato máximo use o Mundial.", L"The free proxy only changes the exit IP; for maximum anonymity use Worldwide.");
        DrawWrap(vg, note, 24, ny + 35, 204, 10.6f, 0, C(205, 191, 174), 5);
    }

    // rodape sidebar
    {
        int cnt = (s.profile == 1) ? s.proxyCountPT : s.proxyCount;
        Txt(vg, T(L"Proxies válidos", L"Valid proxies"), 20, H - 42, 10.8f, 0, C(169, 158, 177));
        Txt(vg, std::to_wstring(cnt), 232, H - 43, 13.5f, 1, C(246, 241, 247), 2);
        FRect(vg, 20, H - 24, 212, 4, 2, C(255, 255, 255, 20));
        float f = std::max(0.f, std::min(1.f, cnt / 200.f));
        if (f > 0.02f) GradH(vg, 20, H - 24, 212 * f, 4, 2, C(109, 94, 252), C(61, 220, 151));
    }

    // mapa
    const float MX = 258, MY = 172, MW = W - 360, MH = H - 340;
    nvgBeginPath(vg);
    for (int r = 0; r < kWorldRingCount; ++r) {
        const WorldRing& wr = kWorldRings[r];
        for (int i = 0; i < wr.count; ++i) {
            const short* pt = kWorldPts[wr.first + i];
            float lon = pt[0] / 100.f, lat = pt[1] / 100.f;
            float x = MX + (lon + 180.f) / 360.f * MW;
            float y = MY + (90.f - lat) / 180.f * MH;
            if (i == 0) nvgMoveTo(vg, x, y);
            else nvgLineTo(vg, x, y);
        }
        nvgClosePath(vg);
    }
    nvgFillColor(vg, C(76, 60, 88, 226));
    nvgFill(vg);
    if (connected) {
        const GeoEntry* g = FindGeo(W2U(s.exitCc));
        if (g) {
            float px = MX + (g->lon + 180.f) / 360.f * MW;
            float py = MY + (90.f - g->lat) / 180.f * MH;
            nvgBeginPath(vg); nvgCircle(vg, px, py, 88);
            nvgFillPaint(vg, nvgRadialGradient(vg, px, py, 0, 88, C(255, 92, 122, 80), C(255, 92, 122, 0)));
            nvgFill(vg);
            float t = (float)(NowMs() % 1800) / 1800.f;
            float pr = 26.f + t * 18.f;
            int pa = (int)((1.f - t) * 90.f);
            SCircle(vg, px, py, pr, C(255, 92, 122, pa), 1.5f);
            SCircle(vg, px, py, 26, C(255, 92, 122, 107), 1.2f);
            FCircle(vg, px, py, 15, C(255, 92, 122, 36));
            SCircle(vg, px, py, 15, C(255, 92, 122, 160), 1.2f);
            FCircle(vg, px, py, 9, C(255, 92, 122));
            SCircle(vg, px, py, 7.2f, C(255, 255, 255, 210), 1.4f);
            FCircle(vg, px, py, 4.2f, C(255, 255, 255));
        }
    }

    // cabecalho
    GradV(vg, 282, 66, 52, 52, 14, C(68, 230, 166), C(34, 184, 124));
    DrawIcon(vg, IC_BOLT, 295, 79, 26, 26, C(9, 28, 21), 0.f);
    {
        std::wstring h1 = s.profile == 0 ? T(L"Proxy grátis via Tor", L"Free proxy via Tor")
                          : s.profile == 1 ? T(L"Proxy português", L"Portuguese proxy")
                          : s.profile == 3 ? T(L"Ultra anonimato", L"Ultra anonymity")
                          : T(L"Proxy rotativo mundial", L"Worldwide rotating proxy");
        std::wstring sub = s.profile == 0 ? T(L"Tor + proxy mundial (Novo IP troca o proxy)", L"Tor + worldwide proxy (New IP changes the proxy)")
                          : s.profile == 1 ? T(L"Saída em Portugal, sem Tor", L"Exit in Portugal, no Tor")
                          : s.profile == 3 ? T(L"VPN + proxy + Tor + proxy rotativo", L"VPN + proxy + Tor + rotating proxy")
                          : (T(L"Troca automática de IP a cada ", L"Automatic IP change every ") + std::to_wstring(s.rotationMinutes) + T(L" min", L" min"));
        Txt(vg, h1, 349, 82, 27, 1, C(255, 255, 255));
        Txt(vg, sub, 349, 106, 12.3f, 0, C(181, 170, 188));
        float cx0 = 349 + TW(vg, sub, 12.3f, 0) + 18;
        if (s.profile == 1) {
            ChipFlag(vg, cx0, 106, 10, "PT");
        } else {
            ChipFlag(vg, cx0, 106, 10, "DE"); cx0 += 22;
            ChipFlag(vg, cx0, 106, 10, "NL"); cx0 += 22;
            ChipFlag(vg, cx0, 106, 10, "FR"); cx0 += 22;
            ChipExtra(vg, cx0, 106, 10, "+7");
        }
    }
    // IP real
    {
        // Bloco "O SEU IP REAL": mostra sempre o IP publico real do ISP (fora da VPN).
        // Se a VPN estiver ligada e esse IP ainda nao for conhecido, mostra o IP da VPN.
        std::wstring lbl = s.realIpIsVpn
            ? T(L"O SEU IP (VIA VPN)", L"YOUR IP (VIA VPN)")
            : T(L"O SEU IP REAL", L"YOUR REAL IP");
        Txt(vg, lbl, W - 108, 72, 9.5f, 1, C(146, 135, 153), 2);
        Txt(vg, s.realIpKnown ? s.realIp : L"—", W - 108, 90, 13.5f, 1, C(244, 238, 246), 2);
        // IP de saída (sempre visível, mesmo a ligar)
        Txt(vg, T(L"IP DE SAÍDA", L"EXIT IP"), W - 108, 112, 9.5f, 1, C(146, 135, 153), 2);
        Txt(vg, s.exitIp.empty() ? L"—" : s.exitIp, W - 108, 130, 13.5f, 1, connected ? C(61, 220, 151) : C(244, 238, 246), 2);
    }

    // botoes
    {
        float bx = 282, by = 138, bw = 250, bh = 44;
        bool hovPrim = hover_ == R_PRIMARY;
        nvgBeginPath(vg); nvgRoundedRect(vg, bx, by, bw, bh, 10);
        nvgFillPaint(vg, nvgLinearGradient(vg, bx, by, bx, by + bh, C(122, 107, 255), C(99, 83, 244)));
        nvgFill(vg);
        if (hovPrim) FRect(vg, bx, by, bw, bh, 10, C(255, 255, 255, 16));
        std::wstring plabel = connected ? T(L"Novo IP", L"New IP") : connecting ? T(L"A ligar...", L"Connecting...") : T(L"Ligar", L"Connect");
        float tw = TW(vg, plabel, 14, 1);
        float groupW = 17 + 9 + tw;
        float gx = bx + (bw - groupW) * 0.5f;
        float icY = by + (bh - 17) * 0.5f;
        if (connecting) {
            nvgBeginPath(vg);
            float a0 = (float)(NowMs() % 1000) / 1000.f * 6.2831853f;
            nvgArc(vg, gx + 8.5f, by + bh * 0.5f, 7.2f, a0, a0 + 4.4f, NVG_CW);
            nvgStrokeColor(vg, C(255, 255, 255, 240)); nvgStrokeWidth(vg, 2.2f); nvgLineCap(vg, NVG_ROUND); nvgStroke(vg);
        } else {
            DrawIcon(vg, connected ? IC_REFRESH : IC_POWER, gx, icY, 17, 17, C(255, 255, 255), 1.9f);
        }
        Txt(vg, plabel, gx + 26, by + bh * 0.5f, 14, 1, C(255, 255, 255));
        AddHit(R_PRIMARY, bx, by, bw, bh);
    }
    {
        bool ghostEnabled = connected || connecting || s.state == ST_ERROR;
        std::wstring glabel = connecting ? T(L"Cancelar", L"Cancel") : T(L"Desligar", L"Disconnect");
        float gw = 18 + 15 + 9 + TW(vg, glabel, 14, 1) + 18;
        float gbx = 542, gy = 138, gh = 44;
        bool hovGhost = ghostEnabled && hover_ == R_GHOST;
        FRect(vg, gbx, gy, gw, gh, 10, C(255, 255, 255, ghostEnabled ? (hovGhost ? 26 : 14) : 8));
        SRect(vg, gbx, gy, gw, gh, 10, C(255, 255, 255, ghostEnabled ? 28 : 14), 1.f);
        NVGcolor gcol = ghostEnabled ? C(233, 225, 238) : C(233, 225, 238, 95);
        DrawIcon(vg, IC_POWER, gbx + 18, gy + (gh - 15) * 0.5f, 15, 15, gcol, 1.8f);
        Txt(vg, glabel, gbx + 42, gy + gh * 0.5f, 14, 1, gcol);
        if (ghostEnabled) AddHit(R_GHOST, gbx, gy, gw, gh);
    }

    // linha de sessao
    {
        float yy = 198;
        NVGcolor dotc = C(103, 92, 112);
        NVGcolor lcol = C(169, 158, 177);
        std::wstring line;
        if (connected) {
            dotc = C(61, 220, 151);
            std::wstring suffix = s.profile == 1 ? (s.proxyMode == 1 ? T(L"  ·  proxy manual", L"  ·  manual proxy") : T(L"  ·  proxy PT", L"  ·  PT proxy"))
                                  : (s.proxyMode == 1 ? T(L"  ·  proxy manual", L"  ·  manual proxy") : T(L"  ·  proxy grátis", L"  ·  free proxy"));
            line = T(L"Ligado há ", L"Connected for ") + FormatDuration(nowSec - s.connectedAt) +
                   T(L"  ·  saída em ", L"  ·  exit in ") + (s.exitCountry.empty() ? T(L"local desconhecido", L"unknown location") : s.exitCountry) + suffix;
        } else if (connecting) {
            dotc = C(255, 176, 74);
            line = s.stage + L" " + std::to_wstring(s.bootstrap) + L"%";
            lcol = C(205, 191, 174);
        } else if (s.state == ST_ERROR) {
            dotc = C(255, 92, 122);
            line = s.error;
            lcol = C(255, 179, 192);
        } else {
            line = T(L"Desligado · sem tráfego fora da cadeia", L"Disconnected · no traffic outside the chain");
        }
        FCircle(vg, 285.5f, yy, 3, dotc);
        Txt(vg, FitText(vg, line, 11.5f, 0, W - 406), 296, yy, 11.5f, 0, lcol);
    }

    // IPs em uso (todas as camadas, sempre visiveis)
    {
        float ix = 258, iy = H - 152, iw = W - 360, ih = 64;
        FRect(vg, ix, iy, iw, ih, 12, C(255, 255, 255, 9));
        SRect(vg, ix, iy, iw, ih, 12, C(255, 255, 255, 18), 1);
        std::wstring vpn = s.vpnIp.empty() ? L"\u2014" : s.vpnIp;
        std::wstring tor = s.torExitIp.empty() ? L"\u2014" : s.torExitIp;
        std::wstring prx = s.proxyTag.empty() ? L"\u2014" : HostOfTag(s.proxyTag);
        std::wstring out = s.exitIp.empty() ? L"\u2014" : s.exitIp;
        std::wstring real = s.realIpKnown ? s.realIp : L"\u2014";
        std::wstring labels[5] = {
            T(L"IP DA VPN", L"VPN IP"), T(L"IP DO TOR", L"TOR IP"), T(L"IP DO PROXY", L"PROXY IP"),
            T(L"IP DE SAÍDA", L"EXIT IP"), T(L"IP REAL", L"REAL IP") };
        std::wstring vals[5] = { vpn, tor, prx, out, real };
        for (int i = 0; i < 5; ++i) {
            float cx = ix + 26 + i * (iw - 52) / 4.0f;
            Txt(vg, labels[i], cx, iy + 20, 9.0f, 1, C(146, 135, 153));
            Txt(vg, vals[i], cx, iy + 41, 12.5f, 1, C(244, 238, 246));
        }
    }

    // rodape
    FRect(vg, 252, 652, W - 338, 68, 0, C(14, 9, 17, 158));
    nvgBeginPath(vg); nvgMoveTo(vg, 252, 652.5f); nvgLineTo(vg, W - 86, 652.5f);
    nvgStrokeColor(vg, C(255, 255, 255, 14)); nvgStrokeWidth(vg, 1.f); nvgStroke(vg);
    {
        NVGcolor fdot, ftcol;
        std::wstring ftitle;
        if (connected) { fdot = C(61, 220, 151); ftcol = C(234, 255, 245); ftitle = T(L"Proteção ativa", L"Protection active"); }
        else if (connecting) { fdot = C(255, 176, 74); ftcol = C(255, 217, 168); ftitle = T(L"A ligar...", L"Connecting..."); }
        else if (s.state == ST_ERROR) { fdot = C(255, 92, 122); ftcol = C(255, 179, 192); ftitle = T(L"Proteção desligada", L"Protection off"); }
        else { fdot = C(141, 130, 147); ftcol = C(217, 208, 223); ftitle = T(L"Proteção desligada", L"Protection off"); }
        FCircle(vg, 279, 674, 4, fdot);
        Txt(vg, ftitle, 290, 674, 12.5f, 1, ftcol);
        Txt(vg, ChainText(s), 290, 694, 10.8f, 0, C(162, 151, 170));
    }
    {
        std::wstring labels[3] = { T(L"O SEU ENDEREÇO IP", L"YOUR IP ADDRESS"), T(L"PAÍS", L"COUNTRY"), T(L"FORNECEDOR", L"PROVIDER") };
        std::wstring vals[3] = {
            connected ? (s.exitIp.empty() ? L"—" : s.exitIp) : L"—",
            connected ? (s.exitCountry.empty() ? L"—" : s.exitCountry) : L"—",
            connected ? (s.exitProvider.empty() ? L"—" : s.exitProvider) : L"—"
        };
        float ws[3];
        for (int i = 0; i < 3; ++i) ws[i] = std::max(TW(vg, labels[i], 9.5f, 1), TW(vg, vals[i], 12.5f, 1)) + 34;
        float xr = W - 108;
        for (int i = 2; i >= 0; --i) {
            float x = xr - ws[i];
            nvgBeginPath(vg); nvgMoveTo(vg, x + 0.5f, 668); nvgLineTo(vg, x + 0.5f, 704);
            nvgStrokeColor(vg, C(255, 255, 255, 22)); nvgStrokeWidth(vg, 1.f); nvgStroke(vg);
            Txt(vg, labels[i], x + 17, 676, 9.5f, 1, C(146, 135, 153));
            Txt(vg, FitText(vg, vals[i], 12.5f, 1, ws[i] - 28), x + 17, 692, 12.5f, 1, C(244, 238, 246));
            xr = x;
        }
    }

    // rail direito
    {
        std::wstring toolLabels[5] = { T(L"Estado", L"Status"), L"Kill switch", T(L"Registo", L"Log"), T(L"Estatísticas", L"Stats"), T(L"Definições", L"Settings") };
        int toolIcons[5] = { IC_PULSE, IC_SHIELD, IC_DOC, IC_BARS, IC_SLIDERS };
        for (int i = 0; i < 5; ++i) {
            float top = 114.f + i * 74.f;
            int panelOfTool = i == 0 ? 0 : i == 1 ? 1 : i == 3 ? 2 : i == 4 ? 3 : -1;
            bool active = (panel_ == panelOfTool) || (panel_ == -1 && i == 0);
            bool hv = hover_ == (R_TOOL0 + i);
            float rx = W - 61;
            if (active) {
                FRect(vg, rx, top, 36, 36, 10, C(109, 94, 252, 66));
                SRect(vg, rx, top, 36, 36, 10, C(150, 136, 255, 115), 1.f);
            } else if (hv) FRect(vg, rx, top, 36, 36, 10, C(255, 255, 255, 18));
            NVGcolor icol = active ? C(192, 180, 255) : (hv ? C(224, 214, 232) : C(167, 156, 175));
            DrawIcon(vg, toolIcons[i], rx + 8.5f, top + 8.5f, 19, 19, icol, 1.75f);
            Txt(vg, toolLabels[i], W - 43, top + 48, 10.3f, 0, active ? C(243, 238, 255) : C(167, 156, 175), 1);
            AddHit(R_TOOL0 + i, W - 76, top - 4, 66, 58);
        }
    }

    if (panel_ >= 0) DrawPanel(s);
}

void Ui::DrawPanel(const UiSnapshot& s) {
    NVGcontext* vg = vg_;
    const float W = 1120.f, H = 720.f;
    float pw = 620;
    float ph = panel_ == 0 ? 520.f : panel_ == 1 ? 330.f : panel_ == 2 ? 420.f : 660.f;
    float px = (W - pw) * 0.5f;
    float py = (H - ph) * 0.5f;
    bool connected = s.state == ST_CONNECTED;
    bool connecting = s.state == ST_CONNECTING;

    nvgBeginPath(vg); nvgRect(vg, 0, 0, W, H); nvgFillColor(vg, C(8, 5, 10, 150)); nvgFill(vg);
    AddHit(R_PANEL_BG, 0, 0, W, H);

    GradV(vg, px, py, pw, ph, 16, C(43, 32, 48), C(27, 19, 32));
    SRect(vg, px, py, pw, ph, 16, C(255, 255, 255, 30), 1.2f);
    std::wstring title = panel_ == 0 ? T(L"Estado", L"Status") : panel_ == 1 ? L"Kill switch"
                         : panel_ == 2 ? T(L"Estatísticas", L"Statistics") : T(L"Definições", L"Settings");
    Txt(vg, title, px + 28, py + 34, 20, 1, C(246, 241, 247));
    {
        bool hv = hover_ == R_PANEL_CLOSE;
        if (hv) FRect(vg, px + pw - 48, py + 16, 32, 32, 8, C(255, 255, 255, 20));
        DrawIcon(vg, IC_CLOSE, px + pw - 40, py + 24, 14, 14, hv ? C(246, 241, 247) : C(180, 170, 190), 1.6f);
        AddHit(R_PANEL_CLOSE, px + pw - 48, py + 16, 32, 32);
    }

    auto row = [&](float y, const std::wstring& label, const std::wstring& val, NVGcolor vcol) {
        Txt(vg, label, px + 28, y, 11.5f, 0, C(156, 144, 164));
        Txt(vg, FitText(vg, val.empty() ? L"—" : val, 13.f, 0, pw - 220), px + 190, y, 13.f, 0, vcol);
    };
    NVGcolor white = C(241, 234, 244);

    if (panel_ == 0) {
        // Estado
        float y = py + 84;
        const float pitch = 26.f;
        std::wstring stxt; NVGcolor scol = white;
        if (connected) { stxt = T(L"Proteção ativa", L"Protection active"); scol = C(61, 220, 151); }
        else if (connecting) { stxt = T(L"A ligar...", L"Connecting...") + L" " + std::to_wstring(s.bootstrap) + L"%"; scol = C(255, 176, 74); }
        else if (s.state == ST_ERROR) { stxt = T(L"Erro", L"Error"); scol = C(255, 92, 122); }
        else stxt = T(L"Desligada", L"Off");
        row(y, T(L"Estado", L"Status"), stxt, scol); y += pitch;
        row(y, T(L"Perfil", L"Profile"), ProfileLong(s), white); y += pitch;
        row(y, T(L"Cadeia", L"Chain"), ChainText(s), white); y += pitch;
        row(y, T(L"Tempo ligado", L"Connected time"), connected ? FormatDuration((long long)time(nullptr) - s.connectedAt) : L"—", white); y += pitch;
        row(y, T(L"IP de saída", L"Exit IP"), s.exitIp, white); y += pitch;
        row(y, T(L"País", L"Country"), s.exitCountry, white); y += pitch;
        row(y, T(L"Fornecedor", L"Provider"), s.exitProvider, white); y += pitch;
        row(y, T(L"Proxy atual", L"Current proxy"), s.proxyTag, white); y += pitch;
        row(y, T(L"Proxies válidos", L"Valid proxies"), std::to_wstring(s.proxyCount) + L"  ·  PT " + std::to_wstring(s.proxyCountPT), white); y += pitch;
        row(y, T(L"Porta HTTP local", L"Local HTTP port"), L"127.0.0.1:" + std::to_wstring(s.httpPort), white); y += pitch;
        row(y, T(L"Porta SOCKS5 local", L"Local SOCKS5 port"), L"127.0.0.1:" + std::to_wstring(s.socksPort), white); y += pitch;
        row(y, L"Tor", s.torRunning ? T(L"Em execução", L"Running") + L" (127.0.0.1:" + std::to_wstring(s.torSocksPort) + L")" : T(L"Parado", L"Stopped"), white); y += pitch;
        std::wstring vp = s.vpn == 0 ? (s.protonDetected ? T(L"Proton VPN ligada", L"Proton VPN on") : T(L"Proton VPN desligada", L"Proton VPN off"))
                          : s.vpn == 1 ? (s.anyVpnDetected ? T(L"VPN detetada", L"VPN detected") : T(L"VPN desligada", L"VPN off"))
                          : T(L"Sem VPN", L"No VPN");
        row(y, L"VPN", vp, (s.vpn != 2 && !VpnOn(s)) ? C(255, 122, 145) : white); y += pitch;
        std::wstring lang = s.lang == 1 ? L"Português" : (s.lang == 2 ? L"English" : T(L"Automático", L"Automatic"));
        row(y, T(L"Idioma", L"Language"), lang, white);
        if (!s.error.empty()) {
            float ey = py + ph - 66;
            FRect(vg, px + 28, ey, pw - 56, 42, 8, C(255, 176, 74, 18));
            SRect(vg, px + 28, ey, pw - 56, 42, 8, C(255, 176, 74, 46), 1.f);
            auto lines = WrapLines(vg, s.error, 11.f, 0, pw - 80, 2);
            for (size_t i = 0; i < lines.size(); ++i) Txt(vg, lines[i], px + 42, ey + 15 + (float)i * 15, 11.f, 0, C(255, 205, 150));
        }
    } else if (panel_ == 1) {
        float y = py + 76;
        y += DrawWrap(vg, T(L"O GunRoute funciona em modo fail-closed: se o Tor, o proxy ou a cadeia falharem, o proxy local recusa a ligação (HTTP 502 / falha SOCKS5). Nenhum pedido segue diretamente para a Internet.",
                            L"GunRoute runs in fail-closed mode: if Tor, the proxy or the chain fails, the local proxy refuses the connection (HTTP 502 / SOCKS5 failure). No request goes directly to the Internet."),
                      px + 28, y, pw - 56, 13.f, 0, C(201, 191, 210), 12) + 10;
        y += DrawWrap(vg, T(L"Configure as aplicações para usar 127.0.0.1:8080 (HTTP) ou 127.0.0.1:1080 (SOCKS5).", L"Point applications to 127.0.0.1:8080 (HTTP) or 127.0.0.1:1080 (SOCKS5)."),
                      px + 28, y, pw - 56, 11.5f, 0, C(143, 131, 151), 4) + 16;
        row(y, T(L"Estado do kill switch", L"Kill switch state"), (connected || connecting) ? T(L"Ativo", L"Active") : T(L"Inativo", L"Inactive"), (connected || connecting) ? C(61, 220, 151) : C(180, 170, 190)); y += 28;
        row(y, T(L"Servidor local", L"Local server"), L"127.0.0.1:" + std::to_wstring(s.httpPort) + L" / " + std::to_wstring(s.socksPort), white); y += 28;
        row(y, T(L"Tráfego direto", L"Direct traffic"), T(L"Bloqueado", L"Blocked"), C(61, 220, 151)); y += 28;
    } else if (panel_ == 2) {
        float y = py + 84;
        const float pitch = 34.f;
        row(y, T(L"Estado", L"Status"), connected ? T(L"Proteção ativa", L"Protection active") : connecting ? T(L"A ligar...", L"Connecting...") : T(L"Desligada", L"Off"), white); y += pitch;
        row(y, T(L"Sessão", L"Session"), connected ? FormatDuration((long long)time(nullptr) - s.connectedAt) : L"—", white); y += pitch;
        row(y, T(L"Conexões totais", L"Total connections"), std::to_wstring(s.conns), white); y += pitch;
        row(y, T(L"Ligações ativas", L"Active connections"), std::to_wstring(s.active), white); y += pitch;
        row(y, T(L"Enviado", L"Sent"), FormatBytes(s.up), white); y += pitch;
        row(y, T(L"Recebido", L"Received"), FormatBytes(s.down), white); y += pitch;
        row(y, T(L"Falhas", L"Failures"), std::to_wstring(s.failures), white); y += pitch;
        Txt(vg, T(L"Contadores desde o arranque da aplicação.", L"Counters since application start."), px + 28, y + 6, 10.8f, 0, C(143, 131, 151));
    } else {
        // Definicoes
        std::wstring flabels[5] = { T(L"Porta HTTP", L"HTTP port"), T(L"Porta SOCKS5", L"SOCKS5 port"),
                                    T(L"Porta Tor SOCKS", L"Tor SOCKS port"), T(L"Porta Tor Controlo", L"Tor Control port"),
                                    T(L"Rotação (minutos)", L"Rotation (minutes)") };
        for (int i = 0; i < 5; ++i) {
            float cy = py + 76 + i * 42.f;
            bool foc = (focus_ == i && panel_ == 3);
            bool hv = hover_ == (R_FIELD0 + i);
            Txt(vg, flabels[i], px + 28, cy, 12.5f, 0, C(201, 191, 210));
            FRect(vg, px + 250, cy - 16, 200, 32, 8, C(255, 255, 255, foc ? 20 : 13));
            SRect(vg, px + 250, cy - 16, 200, 32, 8, foc ? C(150, 136, 255, 190) : C(255, 255, 255, hv ? 46 : 26), 1.f);
            Txt(vg, fields_[i], px + 262, cy, 13.5f, 0, C(244, 238, 246));
            if (foc && ((NowMs() / 500) % 2 == 0)) {
                float cw = TW(vg, fields_[i], 13.5f, 0);
                nvgBeginPath(vg); nvgMoveTo(vg, px + 262 + cw + 2, cy - 9); nvgLineTo(vg, px + 262 + cw + 2, cy + 9);
                nvgStrokeColor(vg, C(246, 241, 247)); nvgStrokeWidth(vg, 1.3f); nvgStroke(vg);
            }
            AddHit(R_FIELD0 + i, px + 250, cy - 16, 200, 32);
        }
        auto chip = [&](float x, float cy, const std::wstring& label, bool active, int id) -> float {
            float w = TW(vg, label, 12, 1) + 24;
            if (active) {
                FRect(vg, x, cy - 14, w, 28, 8, C(109, 94, 252, 100));
                SRect(vg, x, cy - 14, w, 28, 8, C(150, 136, 255, 200), 1.2f);
            } else {
                bool hv = hover_ == id;
                FRect(vg, x, cy - 14, w, 28, 8, C(255, 255, 255, hv ? 22 : 12));
                SRect(vg, x, cy - 14, w, 28, 8, C(255, 255, 255, 24), 1.f);
            }
            Txt(vg, label, x + w * 0.5f, cy, 12, 1, active ? C(246, 241, 247) : C(200, 190, 210), 1);
            AddHit(id, x, cy - 14, w, 28);
            return w;
        };
        // VPN
        {
            float cy = py + 288;
            Txt(vg, L"VPN", px + 28, cy, 12.5f, 0, C(201, 191, 210));
            float x = px + 250;
            x += chip(x, cy, L"Proton VPN", vpnEdit_ == 0, R_VPN0) + 8;
            x += chip(x, cy, T(L"Outra VPN", L"Other VPN"), vpnEdit_ == 1, R_VPN1) + 8;
            chip(x, cy, T(L"Sem VPN", L"No VPN"), vpnEdit_ == 2, R_VPN2);
        }
        // Proxy
        {
            float cy = py + 330;
            Txt(vg, T(L"Proxy", L"Proxy"), px + 28, cy, 12.5f, 0, C(201, 191, 210));
            float x = px + 250;
            x += chip(x, cy, T(L"Automático", L"Automatic"), proxyModeEdit_ == 0, R_PROXY0) + 8;
            chip(x, cy, L"Manual", proxyModeEdit_ == 1, R_PROXY1);
            float fy = py + 366;
            bool foc = (focus_ == 5);
            FRect(vg, px + 250, fy - 15, 260, 30, 8, C(255, 255, 255, proxyModeEdit_ == 1 ? (foc ? 20 : 13) : 7));
            SRect(vg, px + 250, fy - 15, 260, 30, 8, foc ? C(150, 136, 255, 190) : C(255, 255, 255, 26), 1.f);
            if (proxyModeEdit_ == 1) {
                if (proxyManualEdit_.empty()) Txt(vg, T(L"host:porta (ex.: 1.2.3.4:8080)", L"host:port (e.g. 1.2.3.4:8080)"), px + 262, fy, 12.f, 0, C(143, 131, 151));
                else Txt(vg, proxyManualEdit_, px + 262, fy, 13.f, 0, C(244, 238, 246));
                if (foc && ((NowMs() / 500) % 2 == 0)) {
                    float cw = TW(vg, proxyManualEdit_, 13.f, 0);
                    nvgBeginPath(vg); nvgMoveTo(vg, px + 262 + cw + 2, fy - 8); nvgLineTo(vg, px + 262 + cw + 2, fy + 8);
                    nvgStrokeColor(vg, C(246, 241, 247)); nvgStrokeWidth(vg, 1.3f); nvgStroke(vg);
                }
            } else {
                Txt(vg, T(L"Listas gratuitas validadas automaticamente", L"Free lists validated automatically"), px + 262, fy, 12.f, 0, C(143, 131, 151));
            }
            AddHit(R_PROXY_FIELD, px + 250, fy - 15, 260, 30);
        }
        // Idioma
        {
            float cy = py + 412;
            Txt(vg, T(L"Idioma", L"Language"), px + 28, cy, 12.5f, 0, C(201, 191, 210));
            float x = px + 250;
            x += chip(x, cy, T(L"Automático", L"Automatic"), langEdit_ == 0, R_LANG0) + 8;
            x += chip(x, cy, L"Português", langEdit_ == 1, R_LANG1) + 8;
            chip(x, cy, L"English", langEdit_ == 2, R_LANG2);
        }
        // autostart
        {
            float cy = py + 454;
            FRect(vg, px + 250, cy - 9, 18, 18, 5, autostartEdit_ ? C(109, 94, 252) : C(255, 255, 255, 14));
            SRect(vg, px + 250, cy - 9, 18, 18, 5, autostartEdit_ ? C(160, 148, 255, 220) : C(255, 255, 255, 46), 1.f);
            if (autostartEdit_) {
                nvgBeginPath(vg); nvgMoveTo(vg, px + 254, cy); nvgLineTo(vg, px + 257.5f, cy + 3.5f); nvgLineTo(vg, px + 264.5f, cy - 4.f);
                nvgStrokeColor(vg, C(255, 255, 255)); nvgStrokeWidth(vg, 1.8f); nvgLineCap(vg, NVG_ROUND); nvgStroke(vg);
            }
            Txt(vg, T(L"Iniciar com o sistema", L"Start with the system"), px + 276, cy, 12.5f, 0, C(201, 191, 210));
            AddHit(R_AUTOSTART, px + 244, cy - 15, 260, 30);
            DrawWrap(vg, T(L"Alterar portas reinicia o proxy local e fecha ligações ativas.", L"Changing ports restarts the local proxy and closes active connections."),
                     px + 250, cy + 18, 340, 10.5f, 0, C(143, 131, 151), 3);
        }
        // proxy do sistema (navegadores)
        {
            float cy = py + 506;
            FRect(vg, px + 250, cy - 9, 18, 18, 5, sysProxyEdit_ ? C(109, 94, 252) : C(255, 255, 255, 14));
            SRect(vg, px + 250, cy - 9, 18, 18, 5, sysProxyEdit_ ? C(160, 148, 255, 220) : C(255, 255, 255, 46), 1.f);
            if (sysProxyEdit_) {
                nvgBeginPath(vg); nvgMoveTo(vg, px + 254, cy); nvgLineTo(vg, px + 257.5f, cy + 3.5f); nvgLineTo(vg, px + 264.5f, cy - 4.f);
                nvgStrokeColor(vg, C(255, 255, 255)); nvgStrokeWidth(vg, 1.8f); nvgLineCap(vg, NVG_ROUND); nvgStroke(vg);
            }
            Txt(vg, T(L"Proxy do sistema (navegadores)", L"System proxy (browsers)"), px + 276, cy, 12.5f, 0, C(201, 191, 210));
            AddHit(R_SYSPROXY, px + 244, cy - 15, 340, 30);
            DrawWrap(vg, T(L"Ao ligar, o Windows passa a encaminhar os navegadores por esta app (127.0.0.1:porta). Desligar restaura a configuracao anterior.",
                           L"When on, Windows routes browsers through this app (127.0.0.1:port). Disconnecting restores the previous setting."),
                     px + 250, cy + 20, 340, 10.5f, 0, C(143, 131, 151), 3);
        }
        // bindAll (acesso LAN/WSL2)
        {
            float cy = py + 558;
            FRect(vg, px + 250, cy - 9, 18, 18, 5, bindAllEdit_ ? C(109, 94, 252) : C(255, 255, 255, 14));
            SRect(vg, px + 250, cy - 9, 18, 18, 5, bindAllEdit_ ? C(160, 148, 255, 220) : C(255, 255, 255, 46), 1.f);
            if (bindAllEdit_) {
                nvgBeginPath(vg); nvgMoveTo(vg, px + 254, cy); nvgLineTo(vg, px + 257.5f, cy + 3.5f); nvgLineTo(vg, px + 264.5f, cy - 4.f);
                nvgStrokeColor(vg, C(255, 255, 255)); nvgStrokeWidth(vg, 1.8f); nvgLineCap(vg, NVG_ROUND); nvgStroke(vg);
            }
            Txt(vg, T(L"Acesso LAN/WSL2 (bind 0.0.0.0)", L"LAN/WSL2 access (bind 0.0.0.0)"), px + 276, cy, 12.5f, 0, C(201, 191, 210));
            AddHit(R_BINDALL, px + 244, cy - 15, 340, 30);
            DrawWrap(vg, T(L"AVISO: expoe o proxy na rede local. Usar apenas para WSL2/LAN. Por defeito: apenas loopback (127.0.0.1).",
                           L"WARNING: exposes the proxy on the local network. Use only for WSL2/LAN. Default: loopback only (127.0.0.1)."),
                     px + 250, cy + 18, 340, 10.5f, 0, C(255, 143, 160), 3);
        }
        if (!settingsMsg_.empty()) Txt(vg, settingsMsg_, px + 28, py + ph - 72, 11.5f, 0, C(255, 143, 160));
        // botoes
        {
            float bh = 40, by = py + ph - 28 - bh;
            float cw = 110, cxb = px + pw - 28 - 130 - 12 - cw;
            bool hvC = hover_ == R_PANEL_CANCEL;
            FRect(vg, cxb, by, cw, bh, 10, C(255, 255, 255, hvC ? 24 : 14));
            SRect(vg, cxb, by, cw, bh, 10, C(255, 255, 255, 28), 1.f);
            Txt(vg, T(L"Cancelar", L"Cancel"), cxb + cw * 0.5f, by + bh * 0.5f, 13.5f, 1, C(233, 225, 238), 1);
            AddHit(R_PANEL_CANCEL, cxb, by, cw, bh);
            float sw = 130, sxb = px + pw - 28 - sw;
            bool hvS = hover_ == R_PANEL_SAVE;
            nvgBeginPath(vg); nvgRoundedRect(vg, sxb, by, sw, bh, 10);
            nvgFillPaint(vg, nvgLinearGradient(vg, sxb, by, sxb, by + bh, C(122, 107, 255), C(99, 83, 244)));
            nvgFill(vg);
            if (hvS) FRect(vg, sxb, by, sw, bh, 10, C(255, 255, 255, 16));
            Txt(vg, T(L"Guardar", L"Save"), sxb + sw * 0.5f, by + bh * 0.5f, 13.5f, 1, C(255, 255, 255), 1);
            AddHit(R_PANEL_SAVE, sxb, by, sw, bh);
        }
    }
}
