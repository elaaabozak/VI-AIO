// VI Launcher and VI-MP (the same source; VI-MP.exe is built with VI_MP defined).
//
// VI Launcher: a menu of square tiles over Developper\assets\Launcher.jpg (built in):
// CONTINUE (NEW GAME when there is no save yet), UPDATES, VI-MP, SETTINGS. Settings
// are the launcher's own (mode, frame rate, player name, language) and every option of
// the runner's Content\data\7952987A\settings.ini, written back in place.
// PLAY starts Content\bin\IVGame.exe (else larp.exe) directly, without a console, then
// a full-screen cover hides the pipeline loading; when it is done the cover shows
// "Play" and the key of the connected input, and fades when that key is pressed (the
// key goes on to the game, which never loses the focus to the cover).
//
// VI-MP: the server browser (servers.json beside VI-MP.exe). Join connects to a VI-MP server
// (TCP 30120 by default); Host starts Server\Launch Server.exe on this PC and joins it. The
// lobby shows the players and the chat; Play starts the game as PLAY does.


#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <wincodec.h>
#include <mmsystem.h>
#include <Xinput.h>
#include <shellapi.h>
#include <winhttp.h>
#include "../common/version.h"
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    namespace fs = std::filesystem;
    using Microsoft::WRL::ComPtr;

#ifdef VI_MP
    constexpr bool kMp = true;
    constexpr const wchar_t* kAppTitle = L"VI-MP";
    constexpr const wchar_t* kClassName = L"VIMultiplayer";
    constexpr const wchar_t* kMutexName = L"Local\\VI-MP.SingleInstance";
#else
    constexpr bool kMp = false;
    constexpr const wchar_t* kAppTitle = L"VI Launcher";
    constexpr const wchar_t* kClassName = L"VILauncher";
    constexpr const wchar_t* kMutexName = L"Local\\VI-Launcher.SingleInstance";
#endif
    bool IsMp() { static volatile bool mp = kMp; return mp; }   // kMp, read at run time (no constant-condition warning)

    constexpr int kWidth = 1200, kHeight = 675;
    constexpr COLORREF kPink = RGB(233, 30, 140), kPurple = RGB(120, 50, 200), kWhite = RGB(255, 255, 255);
    constexpr UINT_PTR kSplashTimer = 1, kSaveTimer = 2, kAnimTimer = 3;
    constexpr UINT kPingDone = WM_APP + 1, kGameEnded = WM_APP + 2, kUpdateFound = WM_APP + 3, kBenchDone = WM_APP + 40;
    constexpr const wchar_t* kVersion = VI_VERSION_WSTR;
    constexpr const wchar_t* kDiscordUrl = L"https://discord.gg/RwxdJ8BHn7";
    constexpr const wchar_t* kUpdateChannelUrl = L"https://discord.com/channels/1580309277707342007/1580309279972528150";   // the Discord "Update" channel
    constexpr const wchar_t* kTitleId = L"7952987A";   // the game's data folder in Content\data

    // --- Language ------------------------------------------------------------------
    int g_lang = 0;   // 0 English, 1 French (launcher.ini lang=en|fr; else Windows' display language)
    const wchar_t* T(const wchar_t* en, const wchar_t* fr) { return g_lang == 1 ? fr : en; }

    // --- Small helpers -------------------------------------------------------------
    fs::path ExeDirectory()
    {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        return fs::path(path).parent_path();
    }

    std::wstring Trim(const std::wstring& s)
    {
        const auto b = s.find_first_not_of(L" \t\r\n");
        const auto e = s.find_last_not_of(L" \t\r\n");
        return b == std::wstring::npos ? std::wstring() : s.substr(b, e - b + 1);
    }

    std::wstring Widen(const std::string& s)
    {
        if (s.empty())
            return {};
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
        return w;
    }

    std::string Narrow(const std::wstring& w)
    {
        if (w.empty())
            return {};
        const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
        return s;
    }

    COLORREF Mix(COLORREF a, COLORREF b, float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        return RGB(static_cast<int>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t), static_cast<int>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
                   static_cast<int>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
    }

    // --- Images (WIC → a 32-bit DIB section) -----------------------------------------
    struct Image
    {
        HBITMAP bmp = nullptr;
        int w = 0, h = 0;
        explicit operator bool() const { return bmp != nullptr; }
    };

    Image MakeImage(IWICBitmapSource* source)
    {
        Image img;
        UINT w = 0, h = 0;
        source->GetSize(&w, &h);
        if (!w || !h)
            return img;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = static_cast<LONG>(w);
        bi.bmiHeader.biHeight = -static_cast<LONG>(h);
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp)
            return img;
        if (FAILED(source->CopyPixels(nullptr, w * 4, w * h * 4, static_cast<BYTE*>(bits))))
        {
            DeleteObject(bmp);
            return img;
        }
        img.bmp = bmp;
        img.w = static_cast<int>(w);
        img.h = static_cast<int>(h);
        return img;
    }

    // An image built into the exe (RCDATA id), at most maxW pixels wide (scaled by WIC).
    Image LoadImageResource(int id, UINT maxW)
    {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
        if (!data)
            return {};
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(wic->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(static_cast<BYTE*>(LockResource(data)), SizeofResource(nullptr, res))) ||
            FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
            FAILED(wic->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return {};
        UINT w = 0, h = 0;
        converter->GetSize(&w, &h);
        if (w > maxW && w && h)
        {
            ComPtr<IWICBitmapScaler> scaler;
            if (SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
                SUCCEEDED(scaler->Initialize(converter.Get(), maxW, std::max<UINT>(1, h * maxW / w), WICBitmapInterpolationModeFant)))
                return MakeImage(scaler.Get());
        }
        return MakeImage(converter.Get());
    }

    // The part of img that covers r (keeping proportions), around (fx, fy) in 0..1, zoomed in by zoom.
    void DrawCover(HDC dc, const RECT& r, const Image& img, float fx = 0.5f, float fy = 0.5f, float zoom = 1.0f)
    {
        const int tw = r.right - r.left, th = r.bottom - r.top;
        if (!img || tw <= 0 || th <= 0)
            return;
        const double scale = std::max(static_cast<double>(tw) / img.w, static_cast<double>(th) / img.h) * zoom;
        const int sw = std::min(img.w, static_cast<int>(tw / scale)), sh = std::min(img.h, static_cast<int>(th / scale));
        const int sx = static_cast<int>((img.w - sw) * fx), sy = static_cast<int>((img.h - sh) * fy);
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, img.bmp);
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchBlt(dc, r.left, r.top, tw, th, mem, sx, sy, sw, sh, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
    }

    // A gradient from (c0, a0) to (c1, a1), horizontal or vertical, alpha shaped by t^curve.
    void BlendGradient(HDC dc, const RECT& r, COLORREF c0, COLORREF c1, BYTE a0, BYTE a1, float curve = 1.0f, bool vertical = false)
    {
        const int w = r.right - r.left, h = r.bottom - r.top;
        if (w <= 0 || h <= 0)
            return;
        const int n = vertical ? h : w;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = vertical ? 1 : n;
        bi.bmiHeader.biHeight = vertical ? -n : 1;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp)
            return;
        auto* px = static_cast<std::uint32_t*>(bits);
        for (int i = 0; i < n; ++i)
        {
            const float t = n > 1 ? static_cast<float>(i) / (n - 1) : 0.0f;
            const float a = (a0 + (a1 - a0) * std::pow(t, curve)) / 255.0f;
            const COLORREF c = Mix(c0, c1, t);
            px[i] = (static_cast<std::uint32_t>(a * 255.0f) << 24) | (static_cast<std::uint32_t>(GetRValue(c) * a) << 16) |
                    (static_cast<std::uint32_t>(GetGValue(c) * a) << 8) | static_cast<std::uint32_t>(GetBValue(c) * a);
        }
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, bmp);
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(dc, r.left, r.top, w, h, mem, 0, 0, vertical ? 1 : n, vertical ? n : 1, bf);
        SelectObject(mem, old);
        DeleteDC(mem);
        DeleteObject(bmp);
    }

    void BlendRect(HDC dc, const RECT& r, COLORREF c, BYTE alpha)
    {
        BlendGradient(dc, r, c, c, alpha, alpha);
    }

    // Without pictures (the public build has none): a sunset gradient, a different
    // tint for each variant (0 background, 1.. tiles).
    void Backdrop(HDC dc, const RECT& r, int variant)
    {
        static const COLORREF top[5] = { RGB(58, 24, 92), RGB(120, 30, 110), RGB(70, 40, 140), RGB(150, 40, 90), RGB(40, 50, 120) };
        static const COLORREF bottom[5] = { RGB(236, 120, 110), RGB(250, 160, 90), RGB(230, 90, 150), RGB(250, 190, 120), RGB(200, 110, 200) };
        const int v = std::clamp(variant, 0, 4);
        BlendGradient(dc, r, top[v], bottom[v], 255, 255, 1.0f, true);
        // A soft pink glow from the left.
        BlendGradient(dc, r, kPink, kPurple, 90, 0, 0.7f);
    }

    // A square outline of thickness t, blended.
    void Outline(HDC dc, const RECT& r, COLORREF c, BYTE alpha, int t)
    {
        BlendRect(dc, RECT{ r.left, r.top, r.right, r.top + t }, c, alpha);
        BlendRect(dc, RECT{ r.left, r.bottom - t, r.right, r.bottom }, c, alpha);
        BlendRect(dc, RECT{ r.left, r.top + t, r.left + t, r.bottom - t }, c, alpha);
        BlendRect(dc, RECT{ r.right - t, r.top + t, r.right, r.bottom - t }, c, alpha);
    }

    void ShadowText(HDC dc, const std::wstring& text, RECT r, UINT format, COLORREF colour = kWhite)
    {
        SetBkMode(dc, TRANSPARENT);
        RECT s{ r.left + 2, r.top + 2, r.right + 2, r.bottom + 2 };
        SetTextColor(dc, RGB(15, 8, 22));
        DrawTextW(dc, text.c_str(), -1, &s, format);
        SetTextColor(dc, colour);
        DrawTextW(dc, text.c_str(), -1, &r, format);
    }

    int TextWidth(HDC dc, HFONT font, const std::wstring& text)
    {
        SelectObject(dc, font);
        SIZE size{};
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
        return size.cx;
    }

    // --- Fonts, images, state ------------------------------------------------------
    struct Fonts
    {
        HFONT tiny = nullptr, normal = nullptr, bold = nullptr, big = nullptr, tile = nullptr, title = nullptr, play = nullptr, glyph = nullptr;
    } g_font;

    Image g_background;          // Launcher.jpg (RCDATA 4)
    Image g_loading;             // loading.png (RCDATA 3)
    Image g_tileImage[4];        // optional tile_*.jpg (RCDATA 10..13)
    fs::path g_content;
    std::wstring g_status;
    HWND g_main = nullptr;
    HANDLE g_runner = nullptr;

    // --- Input: keyboard, Xbox pad (XInput), PlayStation pad (HID, Sony) ------------
    enum class Pad { Keyboard, Xbox, PlayStation };
    Pad g_pad = Pad::Keyboard;

    bool IsSony(HANDLE device)
    {
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        return GetRawInputDeviceInfoW(device, RIDI_DEVICEINFO, &info, &size) != static_cast<UINT>(-1) && info.dwType == RIM_TYPEHID &&
               info.hid.dwVendorId == 0x054C;
    }

    Pad DetectPad()
    {
        UINT count = 0;
        if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) == 0 && count)
        {
            std::vector<RAWINPUTDEVICELIST> list(count);
            const UINT got = GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST));
            for (UINT i = 0; i < got && got != static_cast<UINT>(-1); ++i)
                if (list[i].dwType == RIM_TYPEHID && IsSony(list[i].hDevice))
                    return Pad::PlayStation;
        }
        for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i)
        {
            XINPUT_STATE s{};
            if (XInputGetState(i, &s) == ERROR_SUCCESS)
                return Pad::Xbox;
        }
        return Pad::Keyboard;
    }

    // Any button of a Sony pad held in one HID report (DualShock 4 / DualSense, USB or
    // Bluetooth): the face buttons (high nibble of the first button byte) and the next byte.
    bool SonyAnyButton(const BYTE* r, DWORD n, DWORD product)
    {
        if (n < 12)
            return false;
        const bool dualSense = product == 0x0CE6 || product == 0x0DF2;
        std::size_t at = 0;
        if (r[0] == 0x01)
            at = dualSense ? 8 : 5;     // USB
        else if (r[0] == 0x31)
            at = 9;                     // DualSense Bluetooth
        else if (r[0] == 0x11)
            at = 7;                     // DualShock 4 Bluetooth
        return at && at + 1 < n && ((r[at] & 0xF0) != 0 || r[at + 1] != 0);
    }

    DWORD HidProduct(HANDLE device)
    {
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        return GetRawInputDeviceInfoW(device, RIDI_DEVICEINFO, &info, &size) != static_cast<UINT>(-1) && info.dwType == RIM_TYPEHID ? info.hid.dwProductId : 0;
    }

    // Glyph of the "confirm" (ok) or "back" input of the current pad; returns its width.
    int DrawGlyph(HDC dc, int x, int cy, bool ok, bool draw = true)
    {
        const int d = 26;
        if (g_pad == Pad::Keyboard)
        {
            const std::wstring key = ok ? T(L"Enter", L"Entrée") : T(L"Esc", L"Échap");
            const int w = TextWidth(dc, g_font.glyph, key) + 16;
            if (draw)
            {
                const RECT r{ x, cy - d / 2, x + w, cy + d / 2 };
                Outline(dc, r, kWhite, 230, 2);
                SetTextColor(dc, kWhite);
                SetBkMode(dc, TRANSPARENT);
                RECT t = r;
                DrawTextW(dc, key.c_str(), -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            return w;
        }
        if (draw)
        {
            const RECT r{ x, cy - d / 2, x + d, cy + d / 2 };
            if (g_pad == Pad::Xbox)
            {
                HBRUSH b = CreateSolidBrush(ok ? RGB(16, 124, 16) : RGB(200, 30, 30));
                HGDIOBJ ob = SelectObject(dc, b);
                HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
                Ellipse(dc, r.left, r.top, r.right + 1, r.bottom + 1);
                SelectObject(dc, op);
                SelectObject(dc, ob);
                DeleteObject(b);
                SelectObject(dc, g_font.glyph);
                SetTextColor(dc, kWhite);
                SetBkMode(dc, TRANSPARENT);
                RECT t = r;
                DrawTextW(dc, ok ? L"A" : L"B", -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            else
            {
                HPEN pen = CreatePen(PS_SOLID, 2, kWhite);
                HGDIOBJ op = SelectObject(dc, pen);
                HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Ellipse(dc, r.left, r.top, r.right, r.bottom);
                if (ok)
                {
                    // Cross.
                    MoveToEx(dc, r.left + 8, r.top + 8, nullptr);
                    LineTo(dc, r.right - 8, r.bottom - 8);
                    MoveToEx(dc, r.right - 9, r.top + 8, nullptr);
                    LineTo(dc, r.left + 7, r.bottom - 8);
                }
                else
                    Ellipse(dc, r.left + 7, r.top + 7, r.right - 7, r.bottom - 7);   // circle
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(pen);
            }
        }
        return d;
    }

    // --- launcher.ini (shared by VI Launcher and VI-MP) ------------------------------
    bool g_seriesS = false;                 // Performance Mode (Series S); Quality Mode (Series X) otherwise
    int g_controls = 0;                     // 0 automatic, 1 controller only (no mouse), 2 keyboard and mouse
    int g_display = 0;                      // 0 full screen, 1 windowed, 2 borderless (VI-SP)
    bool g_fps = false;                     // the FPS counter in the game's top right corner (Settings)
    std::wstring g_benchName;               // a benchmark runs: its files' name (benchmark-<date>_<time>)
    constexpr int kBenchSeconds = 240;      // the benchmark's recorded play (4 minutes)
    bool g_logs = false;                    // Content\logs\play.log written (Settings > Advanced; off: no log, crashes still reported)
    std::wstring g_playerName = L"Username";
    std::wstring g_rate = L"60";            // options.ini frame_rate

    fs::path PrefsFile() { return ExeDirectory() / L"launcher.ini"; }

    std::wstring CleanName(const std::wstring& s)
    {
        std::wstring out;
        for (wchar_t c : s)
            if (out.size() < 16 && (iswalnum(c) || c == L'_' || c == L'-'))
                out += c;
        return out;
    }

    void ReadPrefs()
    {
        std::ifstream in(PrefsFile());
        std::string line;
        int lang = -1;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.rfind("mode=", 0) == 0)
                g_seriesS = line.find("performance") != std::string::npos;
            else if (line.rfind("name=", 0) == 0)
                g_playerName = CleanName(Widen(line.substr(5)));
            else if (line.rfind("lang=", 0) == 0)
                lang = line.find("fr") != std::string::npos ? 1 : 0;
            else if (line.rfind("display=", 0) == 0)
                g_display = line.find("windowed") != std::string::npos ? 1 : line.find("borderless") != std::string::npos ? 2 : 0;
            else if (line.rfind("fps=", 0) == 0)
                g_fps = line.find("on") != std::string::npos;
            else if (line.rfind("logs=", 0) == 0)
                g_logs = line.find("on") != std::string::npos;
            else if (line.rfind("controls=", 0) == 0)
                g_controls = line.find("pad") != std::string::npos ? 1 : line.find("mnk") != std::string::npos ? 2 : 0;
        }
        if (g_playerName.empty())
            g_playerName = L"Username";
        g_lang = lang >= 0 ? lang : (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? 1 : 0);
    }

    void WritePrefs()
    {
        std::ofstream out(PrefsFile(), std::ios::trunc);
        out << "mode=" << (g_seriesS ? "performance" : "quality") << "\n";
        out << "name=" << Narrow(g_playerName.empty() ? std::wstring(L"Username") : g_playerName) << "\n";
        out << "lang=" << (g_lang == 1 ? "fr" : "en") << "\n";
        out << "controls=" << (g_controls == 1 ? "pad" : g_controls == 2 ? "mnk" : "auto") << "\n";
        out << "display=" << (g_display == 1 ? "windowed" : g_display == 2 ? "borderless" : "fullscreen") << "\n";
        out << "fps=" << (g_fps ? "on" : "off") << "\n";
        out << "logs=" << (g_logs ? "on" : "off") << "\n";
    }

    // --- Content\options.ini: exactly two lines --------------------------------------
    std::wstring Budget() { return g_seriesS ? L"3977" : L"6236"; }   // the game's own budget, Series S / Series X

    void ReadOptions()
    {
        std::ifstream in(g_content / L"options.ini", std::ios::binary);
        std::string line;
        while (std::getline(in, line))
        {
            std::wstring t = Trim(Widen(line));
            if (t.rfind(L"frame_rate", 0) == 0)
            {
                const auto eq = t.find(L'=');
                const std::wstring v = eq == std::wstring::npos ? L"" : Trim(t.substr(eq + 1));
                if (v == L"30" || v == L"40" || v == L"60")
                    g_rate = v;
            }
        }
    }

    bool WriteOptions()
    {
        const std::string text = "frame_rate=" + Narrow(g_rate) + "\r\nstream_budget=" + Narrow(Budget());
        const fs::path path = g_content / L"options.ini", temp = g_content / L"options.ini.tmp";
        {
            std::ofstream file(temp, std::ios::binary | std::ios::trunc);
            if (!file)
                return false;
            file.write(text.data(), static_cast<std::streamsize>(text.size()));
            if (!file)
                return false;
        }
        return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }

    // --- The runner's settings.ini (Content\data\7952987A\settings.ini) -------------
    // Each option is a "key = value" line after its comment: "; Label. Description." then
    // "; Values: a, b, c. Takes effect ...". Only the value of a line is ever rewritten.
    struct Option
    {
        std::wstring key, value, label, about, effect, section;
        std::vector<std::wstring> values;
        std::size_t line = 0;
    };
    struct FrText { const wchar_t* key; const wchar_t* label; const wchar_t* about; };
    const FrText kFr[] = {
#include "settings_fr.inc"
    };

    std::vector<std::string> g_iniLines;   // settings.ini, each line with its own ending
    std::vector<Option> g_options;
    bool g_iniDirty = false;

    fs::path SettingsFile() { return g_content / L"data" / kTitleId / L"settings.ini"; }

    const FrText* French(const std::wstring& key)
    {
        for (const FrText& f : kFr)
            if (key == f.key)
                return &f;
        return nullptr;
    }

    // Our own label and description of each option, in both languages (settings_text.inc).
    struct OurText { const wchar_t* key; const wchar_t* labelEn; const wchar_t* labelFr; const wchar_t* aboutEn; const wchar_t* aboutFr; };
    const OurText kOurs[] = {
#include "settings_text.inc"
    };

    const OurText* Ours(const std::wstring& key)
    {
        for (const OurText& t : kOurs)
            if (key == t.key)
                return &t;
        return nullptr;
    }

    std::wstring CutSentence(std::wstring& s)   // the text up to the first ". ", removed from s
    {
        const auto at = s.find(L". ");
        std::wstring head = at == std::wstring::npos ? s : s.substr(0, at + 1);
        s = at == std::wstring::npos ? L"" : Trim(s.substr(at + 2));
        if (!head.empty() && head.back() == L'.' && (head.size() < 2 || head[head.size() - 2] != L'.'))
            head.pop_back();
        return Trim(head);
    }

    void LoadSettingsIni()
    {
        g_iniLines.clear();
        g_options.clear();
        // No settings.ini yet (never played): the runner's own default file (built in,
        // RCDATA 5), written there at the first change; IVGame reads an existing file as is.
        std::string bytes;
        if (std::ifstream in(SettingsFile(), std::ios::binary); in)
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        else if (HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(5), RT_RCDATA))
            if (HGLOBAL data = LoadResource(nullptr, res))
                bytes.assign(static_cast<const char*>(LockResource(data)), SizeofResource(nullptr, res));
        if (bytes.empty())
            return;
        for (std::size_t at = 0; at < bytes.size();)
        {
            auto end = bytes.find('\n', at);
            end = end == std::string::npos ? bytes.size() : end + 1;
            g_iniLines.push_back(bytes.substr(at, end - at));
            at = end;
        }
        std::vector<std::wstring> comments;
        std::wstring section;
        for (std::size_t i = 0; i < g_iniLines.size(); ++i)
        {
            const std::wstring t = Trim(Widen(g_iniLines[i]));
            if (t.empty())
                comments.clear();
            else if (t[0] == L';' || t[0] == L'#')
                comments.push_back(Trim(t.substr(1)));
            else if (t[0] == L'[')
            {
                section = Trim(t.substr(1, t.find(L']') - 1));
                comments.clear();
            }
            else if (const auto eq = t.find(L'='); eq != std::wstring::npos && eq > 0)
            {
                Option o;
                o.key = Trim(t.substr(0, eq));
                o.value = Trim(t.substr(eq + 1));
                o.section = section;
                o.line = i;
                for (const std::wstring& c : comments)
                {
                    if (c.rfind(L"Values:", 0) == 0)
                    {
                        std::wstring rest = Trim(c.substr(7));
                        const std::wstring list = CutSentence(rest);
                        // The effect sentence, without "LARP_X wins over it.".
                        const auto larp = rest.find(L"LARP_");
                        o.effect = Trim(larp == std::wstring::npos ? rest : rest.substr(0, larp));
                        for (std::size_t a = 0; a <= list.size();)
                        {
                            auto b = list.find(L", ", a);
                            if (b == std::wstring::npos)
                                b = list.size();
                            const std::wstring v = Trim(list.substr(a, b - a));
                            const auto to = v.find(L" to ");
                            if (to != std::wstring::npos)
                            {
                                const int lo = _wtoi(v.substr(0, to).c_str()), hi = _wtoi(v.substr(to + 4).c_str());
                                for (int k = lo; k <= hi && hi - lo <= 100; ++k)
                                    o.values.push_back(std::to_wstring(k));
                            }
                            else if (!v.empty())
                                o.values.push_back(v);
                            a = b + 2;
                        }
                    }
                    else if (o.label.empty())
                    {
                        std::wstring rest = c;
                        o.label = CutSentence(rest);
                        o.about = rest;
                    }
                }
                if (o.label.empty())
                    o.label = o.key;
                if (std::find(o.values.begin(), o.values.end(), o.value) == o.values.end())
                    o.values.insert(o.values.begin(), o.value);
                comments.clear();
                if (o.key != L"frame_rate" && o.section != L"layer")   // frame_rate: the launcher's own (LARP_FRAME_RATE wins); [layer]: paths
                    g_options.push_back(std::move(o));
            }
        }
    }

    bool SaveSettingsIni()
    {
        g_iniDirty = false;
        if (g_iniLines.empty())
            return true;
        for (const Option& o : g_options)
        {
            std::string& line = g_iniLines[o.line];
            const auto eq = line.find('=');
            if (eq == std::string::npos)
                continue;
            std::size_t start = eq + 1;
            while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
                ++start;
            std::size_t end = line.size();
            while (end > start && (line[end - 1] == '\n' || line[end - 1] == '\r'))
                --end;
            line = line.substr(0, start) + Narrow(o.value) + line.substr(end);
        }
        std::string text;
        for (const std::string& l : g_iniLines)
            text += l;
        const fs::path path = SettingsFile(), temp = SettingsFile().wstring() + L".tmp";
        std::error_code dirError;
        fs::create_directories(path.parent_path(), dirError);   // data/7952987A (never the saves folder)
        {
            std::ofstream file(temp, std::ios::binary | std::ios::trunc);
            if (!file)
                return false;
            file.write(text.data(), static_cast<std::streamsize>(text.size()));
            if (!file)
                return false;
        }
        return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }

    std::wstring ShowValue(const std::wstring& v)
    {
        static const std::pair<const wchar_t*, const wchar_t*> words[] = {
            { L"dlss", L"DLSS" }, { L"fsr", L"FSR" }, { L"mvfg", L"MVFG" }, { L"dittosr", L"DittoSR" }, { L"ditto", L"DittoSR" },
            { L"en", L"English" }, { L"de", L"Deutsch" }, { L"fr", L"Français" }, { L"pl", L"Polski" }, { L"tr", L"Türkçe" },
            { L"zh-CN", L"简体中文" }, { L"zh-TW", L"繁體中文" }, { L"es", L"Español" }, { L"pt-BR", L"Português (Brasil)" },
        };
        for (const auto& p : words)
            if (v == p.first)
                return p.second;
        std::wstring out = v;
        if (g_lang == 1)
        {
            static const std::pair<const wchar_t*, const wchar_t*> fr[] = {
                { L"default", L"par défaut" }, { L"off", L"désactivé" }, { L"on", L"activé" }, { L"low", L"bas" }, { L"medium", L"moyen" },
                { L"high", L"élevé" }, { L"ultra", L"ultra" }, { L"full", L"complète" }, { L"1 level down", L"1 niveau en dessous" },
                { L"2 levels down", L"2 niveaux en dessous" }, { L"centered", L"centré" }, { L"screen edges", L"bords de l'écran" },
                { L"native", L"natif" }, { L"ultra quality", L"ultra qualité" }, { L"quality", L"qualité" }, { L"balanced", L"équilibré" },
                { L"performance", L"performance" }, { L"ultra performance", L"ultra performance" }, { L"boost", L"boost" },
            };
            for (const auto& p : fr)
                if (v == p.first)
                    out = p.second;
        }
        if (!out.empty())
            CharUpperBuffW(out.data(), 1);   // "Par défaut", "Élevé", "High" (accents too)
        return out;
    }

    // --- Saves: CONTINUE when Content\data\7952987A\saves holds anything --------------
    bool HasSave()
    {
        std::error_code ec;
        const fs::path saves = g_content / L"data" / kTitleId / L"saves";
        return fs::is_directory(saves, ec) && !fs::is_empty(saves, ec);
    }

    // --- Starting the game ---------------------------------------------------------
    // Content\bin\IVGame.exe (else larp.exe) runs Content\game_scarlett_master.exe:
    //   run "<game>" --execute [--console series-s] --stream-budget N   (the intro video plays)
    // in Content\, with only these LARP_* variables: cache and data folders in Content\,
    // the frame rate, the DLSS/FSR folders, DS triggers, automatic prompts, trainer.
    // Output goes to Content\logs\play.log, written anew.
    fs::path RunnerPath()
    {
        const fs::path bin = g_content / L"bin";
        if (fs::exists(bin / L"VI-SP.exe"))
            return bin / L"VI-SP.exe";
        return fs::exists(bin / L"IVGame.exe") ? bin / L"IVGame.exe" : bin / L"larp.exe";
    }

    bool IsRunnerName(const wchar_t* exe) { return _wcsicmp(exe, L"VI-SP.exe") == 0 || _wcsicmp(exe, L"IVGame.exe") == 0 || _wcsicmp(exe, L"larp.exe") == 0; }

    // The game: the runner this launcher started; else (a game already running, started by
    // VI-MP or the other launcher) the owner of a visible window whose program is the runner.
    // No list of every process is taken.
    DWORD FindGamePid()
    {
        if (g_runner && WaitForSingleObject(g_runner, 0) == WAIT_TIMEOUT)
            return GetProcessId(g_runner);
        DWORD found = 0;
        EnumWindows([](HWND h, LPARAM p) -> BOOL
        {
            if (!IsWindowVisible(h))
                return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!proc)
                return TRUE;
            wchar_t path[MAX_PATH] = {};
            DWORD n = MAX_PATH;
            const bool runner = QueryFullProcessImageNameW(proc, 0, path, &n) && IsRunnerName(fs::path(path).filename().c_str());
            CloseHandle(proc);
            if (runner)
            {
                *reinterpret_cast<DWORD*>(p) = pid;
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&found));
        return found;
    }

    HWND GameWindow(DWORD pid)
    {
        struct Find { DWORD pid; HWND hwnd; } f{ pid, nullptr };
        EnumWindows([](HWND h, LPARAM p) -> BOOL
        {
            auto* f = reinterpret_cast<Find*>(p);
            DWORD owner = 0;
            GetWindowThreadProcessId(h, &owner);
            RECT r{};
            if (owner == f->pid && IsWindowVisible(h) && GetWindowRect(h, &r) && r.right - r.left >= 320)
            {
                f->hwnd = h;
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&f));
        return f.hwnd;
    }

    // Content\game-dir.txt: rewritten before every launch from where this launcher is now
    // (portable folder). A stored .exe path keeps its file name; encoding and line ending kept.
    void UpdateGameDir()
    {
        const fs::path file = g_content / L"game-dir.txt";
        std::string bytes;
        {
            std::ifstream in(file, std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        const bool bom = bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB &&
                         static_cast<unsigned char>(bytes[2]) == 0xBF;
        std::string text = bom ? bytes.substr(3) : bytes;
        const auto end = text.find_first_of("\r\n");
        const std::string newline = end == std::string::npos ? std::string() : text.substr(end, text.size() > end + 1 && text[end] == '\r' && text[end + 1] == '\n' ? 2 : 1);
        std::wstring stored = Trim(Widen(text.substr(0, end)));
        const bool quoted = stored.size() >= 2 && stored.front() == L'"' && stored.back() == L'"';
        if (quoted)
            stored = stored.substr(1, stored.size() - 2);
        fs::path now = g_content;
        const fs::path old(stored);
        if (_wcsicmp(old.extension().c_str(), L".exe") == 0)
            now /= old.filename();
        std::wstring value = now.wstring();
        if (quoted)
            value = L"\"" + value + L"\"";
        if (value == stored && !quoted)
            return;
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        if (bom)
            out.write("\xEF\xBB\xBF", 3);
        out << Narrow(value) << newline;
    }

    // NVIDIA shader heap (the runner's own "nv-profile" command, from LarpCity): the driver
    // keeps compiled shaders in 512 MiB by default, too small for this game (Device Lost
    // crashes, 0x887A0005). The fix is a driver profile setting of 2048 MiB for the exe
    // names IVGame.exe and larp.exe: persistent, needs administrator rights once.
    // Before a launch: "IVGame.exe nv-profile" (read-only, hidden) tells the current value;
    // not NVIDIA: nothing; not 2048 MiB: the player is asked, then
    // "IVGame.exe nv-profile --mb 2048" runs with the administrator prompt (UAC).
    std::string RunHidden(const fs::path& exe, const std::wstring& args, DWORD timeoutMs, DWORD& exitCode)
    {
        exitCode = static_cast<DWORD>(-1);
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE readPipe = nullptr, writePipe = nullptr;
        if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
            return {};
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = writePipe;
        si.hStdError = writePipe;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + exe.wstring() + L"\" " + args;
        const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, exe.parent_path().c_str(), &si, &pi);
        CloseHandle(writePipe);
        std::string out;
        if (ok)
        {
            char buffer[1024];
            DWORD read = 0;
            const std::uint64_t until = GetTickCount64() + timeoutMs;
            while (GetTickCount64() < until)
            {
                DWORD avail = 0;
                if (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail)
                {
                    if (!ReadFile(readPipe, buffer, sizeof(buffer), &read, nullptr) || !read)
                        break;
                    out.append(buffer, read);
                }
                else if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0)
                {
                    while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail && ReadFile(readPipe, buffer, sizeof(buffer), &read, nullptr) && read)
                        out.append(buffer, read);
                    break;
                }
            }
            GetExitCodeProcess(pi.hProcess, &exitCode);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        CloseHandle(readPipe);
        return out;
    }

    // 1 = already 2048 MiB, 0 = NVIDIA but not set, -1 = no NVIDIA driver or unknown.
    int NvidiaHeapState(const fs::path& runner)
    {
        DWORD code = 0;
        const std::string out = RunHidden(runner, L"nv-profile", 8000, code);
        if (code != 0)
            return -1;   // no NVIDIA driver (the command fails), or an older runner
        const std::string own = Narrow(runner.filename().wstring()) + ":";
        const auto at = out.find(own);
        if (at == std::string::npos)
            return -1;
        const std::string line = out.substr(at, out.find('\n', at) - at);
        return line.find("2048 MiB") != std::string::npos ? 1 : 0;
    }

    bool g_nvAskedThisRun = false;

    void EnsureNvidiaHeap(const fs::path& runner)
    {
        if (g_nvAskedThisRun || NvidiaHeapState(runner) != 0)
            return;
        g_nvAskedThisRun = true;
        const int answer = MessageBoxW(
            g_main,
            T(L"NVIDIA graphics card: the driver's shader memory is still at 512 MB, which can make the game crash (\"Device Lost\").\n\n"
              L"Set it to 2048 MB now? (once, Windows asks for administrator rights; it only changes this game's NVIDIA profile)",
              L"Carte graphique NVIDIA : la mémoire des shaders du pilote est encore à 512 Mo, ce qui peut faire planter le jeu (« Device Lost »).\n\n"
              L"La passer à 2048 Mo maintenant ? (une seule fois, Windows demande les droits administrateur ; ça ne change que le profil NVIDIA de ce jeu)"),
            L"VI Launcher", MB_YESNO | MB_ICONINFORMATION);
        if (answer != IDYES)
            return;
        SHELLEXECUTEINFOW sei{ sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.hwnd = g_main;
        sei.lpVerb = L"runas";
        const std::wstring file = runner.wstring(), dir = runner.parent_path().wstring();
        sei.lpFile = file.c_str();
        sei.lpParameters = L"nv-profile --mb 2048";
        sei.lpDirectory = dir.c_str();
        sei.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei) && sei.hProcess)
        {
            WaitForSingleObject(sei.hProcess, 15000);
            CloseHandle(sei.hProcess);
        }
        g_status = NvidiaHeapState(runner) == 1 ? T(L"NVIDIA shader memory set to 2048 MB.", L"Mémoire des shaders NVIDIA réglée sur 2048 Mo.")
                                                : T(L"NVIDIA setting not applied (administrator rights refused?).",
                                                    L"Réglage NVIDIA non appliqué (droits administrateur refusés ?).");
    }

    fs::path ExtractMusic();

    // --- Benchmark (Settings) -------------------------------------------------------------
    fs::path BenchDir() { return g_content / L"data" / L"benchmark"; }

    std::wstring BenchNow(bool forFile)
    {
        SYSTEMTIME t{};
        GetLocalTime(&t);
        wchar_t b[64];
        swprintf_s(b, forFile ? L"%04u-%02u-%02u_%02u-%02u-%02u" : L"%04u-%02u-%02u %02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        return b;
    }

    std::wstring CpuName()
    {
        wchar_t name[256]{};
        DWORD size = sizeof(name);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) != ERROR_SUCCESS)
            return L"n/a";
        std::wstring s = name;
        while (!s.empty() && s.back() == L' ')
            s.pop_back();
        return s.substr(s.find_first_not_of(L' ') == std::wstring::npos ? 0 : s.find_first_not_of(L' '));
    }

    // The display adapter with the most memory of its own (the game's), from the registry's
    // display class: its name, memory and driver version (no device created).
    void GpuInfo(std::wstring& name, std::wstring& vram, std::wstring& driver)
    {
        name = vram = driver = L"n/a";
        HKEY cls{};
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}", 0, KEY_READ, &cls) != ERROR_SUCCESS)
            return;
        unsigned long long best = 0;
        wchar_t sub[256];
        for (DWORD i = 0;; ++i)
        {
            DWORD len = 256;
            if (RegEnumKeyExW(cls, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;
            unsigned long long mem = 0;
            DWORD size = sizeof(mem);
            if (RegGetValueW(cls, sub, L"HardwareInformation.qwMemorySize", RRF_RT_REG_QWORD, nullptr, &mem, &size) != ERROR_SUCCESS)
            {
                DWORD m32 = 0;
                size = sizeof(m32);
                if (RegGetValueW(cls, sub, L"HardwareInformation.MemorySize", RRF_RT_REG_DWORD | RRF_RT_REG_BINARY, nullptr, &m32, &size) != ERROR_SUCCESS)
                    continue;
                mem = m32;
            }
            if (mem <= best)
                continue;
            wchar_t text[256]{};
            size = sizeof(text);
            if (RegGetValueW(cls, sub, L"DriverDesc", RRF_RT_REG_SZ, nullptr, text, &size) != ERROR_SUCCESS)
                continue;
            best = mem;
            name = text;
            wchar_t ver[128]{};
            size = sizeof(ver);
            driver = RegGetValueW(cls, sub, L"DriverVersion", RRF_RT_REG_SZ, nullptr, ver, &size) == ERROR_SUCCESS ? ver : L"n/a";
        }
        RegCloseKey(cls);
        if (best)
            vram = std::to_wstring((best + (1ull << 29)) >> 30) + L" GB";
    }

    std::wstring OptionShown(const wchar_t* key)
    {
        for (const Option& o : g_options)
            if (o.key == key)
                return ShowValue(o.value);
        return L"n/a";
    }

    // The report, formatted as the Discord template, from VI-SP's measured figures.
    std::wstring BenchReport(const std::vector<std::pair<std::wstring, std::wstring>>& r)
    {
        auto get = [&](const wchar_t* k) -> std::wstring
        {
            for (const auto& p : r)
                if (p.first == k)
                    return p.second;
            return L"n/a";
        };
        auto gb = [&](const wchar_t* k) -> std::wstring
        {
            const std::wstring v = get(k);
            if (v == L"n/a")
                return v;
            wchar_t b[32];
            swprintf_s(b, L"%.1f GB", _wtof(v.c_str()) / 1024.0);
            return b;
        };
        MEMORYSTATUSEX m{ sizeof(m) };
        GlobalMemoryStatusEx(&m);
        std::wstring gpu, vram, driver;
        GpuInfo(gpu, vram, driver);
        LoadSettingsIni();
        std::wstring rt;
        for (const wchar_t* k : { L"rt_directional_shadows", L"rt_dynamic_shadows", L"rt_local_shadows", L"rt_lod_light_shadows" })
            if (const std::wstring v = OptionShown(k); v != L"n/a")
                rt += (rt.empty() ? L"" : L", ") + std::wstring(k + 3) + L" " + v;
        std::wstring s;
        s += L"VI-SP BENCHMARK  " + BenchNow(false) + L"  (VI " + std::wstring(VI_VERSION_WSTR) + L")\r\n\r\n";
        s += L"PC SPECIFICATIONS\r\n";
        s += L"CPU: " + CpuName() + L"\r\n";
        s += L"GPU: " + gpu + L" (driver " + driver + L")\r\n";
        s += L"VRAM: " + vram + L"\r\n";
        s += L"RAM: " + std::to_wstring((m.ullTotalPhys + (1ull << 29)) >> 30) + L" GB\r\n\r\n";
        s += L"TEST SETTINGS\r\n";
        s += L"Resolution: " + OptionShown(L"resolution") + L" (window " + get(L"resolution") + L", " +
             (g_display == 1 ? L"windowed" : g_display == 2 ? L"borderless" : L"full screen") + L")\r\n";
        s += L"Graphics Preset: " + OptionShown(L"graphics_quality_preset") + L" (" + (g_seriesS ? L"Performance" : L"Quality") + L" mode, " + g_rate + L" FPS cap)\r\n";
        s += L"DLSS / FSR / XeSS: " + OptionShown(L"upscaler") + L" " + OptionShown(L"upscaler_mode") + L"\r\n";
        s += L"Frame Generation: " + OptionShown(L"frame_generation") + L" (" + OptionShown(L"frame_generator") + L")\r\n";
        s += L"Ray Tracing: " + (rt.empty() ? std::wstring(L"n/a") : rt) + L"\r\n\r\n";
        s += L"RESULTS (" + get(L"duration_s") + L" s of play, " + get(L"frames") + L" frames)\r\n";
        s += L"Average FPS: " + get(L"avg_fps") + L"\r\n";
        s += L"Minimum FPS: " + get(L"min_fps") + L"\r\n";
        s += L"Maximum FPS: " + get(L"max_fps") + L"\r\n";
        s += L"1% low: " + get(L"low1_fps") + L" FPS / 0.1% low: " + get(L"low01_fps") + L" FPS\r\n";
        s += L"Frame time: " + get(L"avg_ms") + L" ms average, " + get(L"p99_ms") + L" ms 99th percentile, " + get(L"max_ms") + L" ms longest\r\n";
        s += L"Stutters: " + get(L"stutters") + L"\r\n";
        s += L"GPU Usage: " + get(L"gpu_avg") + L"% average, " + get(L"gpu_peak") + L"% peak\r\n";
        s += L"VRAM Usage: " + gb(L"vram_avg_mb") + L" average, " + gb(L"vram_peak_mb") + L" peak (of " + gb(L"vram_total_mb") + L")\r\n";
        s += L"CPU Usage: " + get(L"cpu_avg") + L"% average, " + get(L"cpu_peak") + L"% peak\r\n";
        s += L"RAM Usage: " + gb(L"ram_avg_mb") + L" average, " + gb(L"ram_peak_mb") + L" peak (of " + gb(L"ram_total_mb") + L")\r\n";
        return s;
    }

    void CopyText(HWND hwnd, const std::wstring& text)
    {
        if (!OpenClipboard(hwnd))
            return;
        EmptyClipboard();
        const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes))
        {
            memcpy(GlobalLock(h), text.c_str(), bytes);
            GlobalUnlock(h);
            if (!SetClipboardData(CF_UNICODETEXT, h))
                GlobalFree(h);
        }
        CloseClipboard();
    }

    // After the game: the report written beside VI-SP's figures and shown, with
    // "Copy for Discord" (Yes) and "Open folder" (No).
    void ShowBenchResults(HWND hwnd)
    {
        const std::wstring name = g_benchName;
        g_benchName.clear();
        const fs::path dir = BenchDir();
        std::ifstream in(dir / (name + L".results"));
        std::vector<std::pair<std::wstring, std::wstring>> r;
        for (std::string line; std::getline(in, line);)
            if (const auto eq = line.find('='); eq != std::string::npos)
                r.emplace_back(Widen(line.substr(0, eq)), Widen(line.substr(eq + 1)));
        if (r.empty())
        {
            MessageBoxW(hwnd, T(L"The benchmark did not finish: the game was closed before the end of the measure, so there are no results.",
                                L"Le benchmark n'est pas allé au bout : le jeu a été fermé avant la fin de la mesure, il n'y a donc pas de résultats."),
                        L"VI-SP Benchmark", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
            return;
        }
        const std::wstring report = BenchReport(r);
        {
            std::ofstream out(dir / (name + L".txt"), std::ios::binary | std::ios::trunc);
            const std::string utf8 = Narrow(report);
            out.write("\xEF\xBB\xBF", 3);
            out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
        }
        const std::wstring text = report + L"\r\n" +
            T(L"Saved in Content\\data\\benchmark.\r\nYes: copy for Discord    No: open the folder    Cancel: close",
              L"Enregistré dans Content\\data\\benchmark.\r\nOui : copier pour Discord    Non : ouvrir le dossier    Annuler : fermer");
        for (;;)
        {
            const int b = MessageBoxW(hwnd, text.c_str(), L"VI-SP Benchmark", MB_YESNOCANCEL | MB_ICONINFORMATION | MB_DEFBUTTON1 | MB_SETFOREGROUND | MB_TOPMOST);
            if (b == IDYES)
                CopyText(hwnd, L"```\r\n" + report + L"```");
            else if (b == IDNO)
                ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            else
                break;
        }
    }

    bool Launch()
    {
        if (FindGamePid())
        {
            g_status = T(L"The game is already running.", L"Le jeu est déjà lancé.");
            return false;
        }
        UpdateGameDir();
        WriteOptions();
        const fs::path content = g_content, bin = content / L"bin";
        const fs::path runner = RunnerPath(), title = content / L"game_scarlett_master.exe";
        if (!fs::exists(runner) || !fs::exists(title))
        {
            g_status = fs::exists(runner) ? T(L"Game not found: put VI Launcher in the folder that holds Content with your game files.",
                                              L"Jeu introuvable : place VI Launcher dans le dossier qui contient Content avec les fichiers du jeu.")
                                          : T(L"Content\\bin\\VI-SP.exe not found: install VI Launcher again.",
                                              L"Content\\bin\\VI-SP.exe introuvable : réinstalle VI Launcher.");
            return false;
        }
        EnsureNvidiaHeap(runner);   // NVIDIA: the shader heap at 2048 MiB (asks once if needed)
        std::error_code ec;
        fs::create_directories(content / L"cache", ec);
        fs::create_directories(content / L"data", ec);
        fs::create_directories(content / L"logs", ec);

        std::vector<std::wstring> vars;
        if (wchar_t* env = GetEnvironmentStringsW())
        {
            for (const wchar_t* v = env; *v; v += wcslen(v) + 1)
                if (_wcsnicmp(v, L"LARP_", 5) != 0 && _wcsnicmp(v, L"VI_", 3) != 0)
                    vars.emplace_back(v);
            FreeEnvironmentStringsW(env);
        }
        // VI-SP reads VI_<NAME> (its own names); an older runner (IVGame / larp) LARP_<NAME>.
        const std::wstring P = _wcsicmp(runner.filename().c_str(), L"VI-SP.exe") == 0 ? L"VI_" : L"LARP_";
        vars.push_back(P + L"CACHE_DIR=" + (content / L"cache").wstring());
        vars.push_back(P + L"DATA_DIR=" + (content / L"data").wstring());
        vars.push_back(P + L"FRAME_RATE=" + g_rate);
        vars.push_back(P + L"DLSS_PATH=" + (bin / L"dlss").wstring());
        vars.push_back(P + L"FSR_PATH=" + (bin / L"fsr").wstring());
        vars.push_back(P + L"DS_TRIGGERS=1");
        // Controls (Settings): the runner's own switch; "pad" never captures the mouse.
        vars.push_back(P + L"CONTROLS=" + (g_controls == 1 ? L"pad" : g_controls == 2 ? L"mnk" : L"auto"));
        vars.push_back(P + L"PROMPTS=" + (g_controls == 2 ? L"keys" : L"auto"));
        vars.push_back(P + L"TRAINER=1");
        // Display mode (Settings): windowed, borderless, or full screen (a borderless window over the monitor).
        vars.push_back(P + L"DISPLAY_MODE=" + (g_display == 1 ? L"windowed" : g_display == 2 ? L"borderless" : L"fullscreen"));
        // VI-SP: started from VI-MP (window title and icon).
        if (IsMp())
            vars.push_back(L"VI_MODE=mp");
        // Show FPS (Settings): the runner's small performance line (rate, frame time, 1 % low), top right.
        if (g_benchName.size())
        {
            // Benchmark (Settings): VI-SP records the play for kBenchSeconds, writes its figures
            // into Content\data\benchmark and closes the game; the performance panel shows meanwhile.
            vars.push_back(L"VI_BENCHMARK=" + std::to_wstring(kBenchSeconds));
            vars.push_back(L"VI_BENCHMARK_OUT=" + BenchDir().wstring());
            vars.push_back(L"VI_BENCHMARK_NAME=" + g_benchName);
            vars.push_back(P + L"PERF_OVERLAY=medium");
            vars.push_back(P + L"PANEL_CORNER=top-right");
        }
        else if (g_fps)
        {
            vars.push_back(P + L"PERF_OVERLAY=mini");
            vars.push_back(P + L"PANEL_CORNER=top-right");
        }
        // Logs off: only errors are even formatted (a little less work per frame).
        if (!g_logs)
            vars.push_back(P + L"LOG=error");
        // The loading screen's language (VI-SP).
        vars.push_back(std::wstring(L"VI_LANG=") + (g_lang == 1 ? L"fr" : L"en"));
        std::sort(vars.begin(), vars.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
        std::wstring block;
        for (const std::wstring& v : vars)
        {
            block += v;
            block += L'\0';
        }
        block += L'\0';

        std::wstring cmd = L"\"" + runner.wstring() + L"\" run \"" + title.wstring() + L"\" --execute";
        if (g_seriesS)
            cmd += L" --console series-s";
        cmd += L" --stream-budget " + Budget();
        // No -skipToIIS: the intro video plays (VI-SP shows it after its loading screen).

        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        // Logs off (Settings > Advanced): the runner's output goes nowhere; its crash reports
        // still go to Content\data\<title>\crashes.log.
        HANDLE log = g_logs ? CreateFileW((content / L"logs" / L"play.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)
                            : CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_SHOWNORMAL;
        si.hStdOutput = log;
        si.hStdError = log;
        PROCESS_INFORMATION pi{};
        const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, block.data(),
                                       content.c_str(), &si, &pi);
        if (log != INVALID_HANDLE_VALUE)
            CloseHandle(log);
        if (!ok)
        {
            g_status = T(L"Could not start the game (error ", L"Impossible de lancer le jeu (erreur ") + std::to_wstring(GetLastError()) + L").";
            return false;
        }
        AllowSetForegroundWindow(pi.dwProcessId);
        CloseHandle(pi.hThread);
        g_runner = pi.hProcess;
        return true;
    }

    // --- Cover while the pipelines load, then "Play" ---------------------------------
    struct Splash
    {
        HWND hwnd = nullptr;
        HANDLE game = nullptr;
        DWORD gamePid = 0;
        double angle = 0.0;
        std::uint64_t lastCompileLine = 0, start = 0;
        std::uintmax_t logRead = 0;
        int alpha = 255;
        bool fading = false, ready = false, preview = false;
        bool cacheStarted = false, cacheDone = false;
        bool padWasDown = true, crossDown = false;
        bool titled = false;
        double progress = -1.0;        // real share of pipelines made (IVGame's log), never goes back; < 0 unknown
        double shownProgress = 0.0;    // what the bar shows, easing toward progress
        std::uint64_t autoConfirmAt = 0;   // when the game's profile screen gets its confirm key
        bool autoConfirmed = false;
    } g_splash;

    void ReadPlayLog()
    {
        const fs::path path = g_content / L"logs" / L"play.log";
        std::error_code ec;
        const std::uintmax_t size = fs::file_size(path, ec);
        if (ec || size <= g_splash.logRead)
        {
            if (!ec && size < g_splash.logRead)
                g_splash.logRead = 0;
            return;
        }
        std::ifstream in(path, std::ios::binary);
        in.seekg(static_cast<std::streamoff>(g_splash.logRead));
        std::string line;
        while (std::getline(in, line))
        {
            std::string lower = line;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.find("pipelines:") != std::string::npos && lower.find("are queued") != std::string::npos)
                g_splash.cacheStarted = true;
            if (lower.find("every queued one is made") != std::string::npos)
            {
                g_splash.cacheDone = true;
                g_splash.progress = 1.0;
            }
            // IVGame: "ivgame progress: pipelines <made> / <of>".
            if (const auto p = lower.find("ivgame progress: pipelines "); p != std::string::npos && !g_splash.cacheDone)
            {
                double made = 0, of = 0;
                if (sscanf_s(lower.c_str() + p + 27, "%lf / %lf", &made, &of) == 2 && of > 0)
                    g_splash.progress = std::max(g_splash.progress, std::min(made / of, 0.99));   // 100 % only when all are made
            }
            if (lower.find("compil") != std::string::npos || lower.find("pipeline") != std::string::npos)
                g_splash.lastCompileLine = GetTickCount64();
        }
        g_splash.logRead = size;
    }

    void PaintSplash(HWND hwnd)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT c;
        GetClientRect(hwnd, &c);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, c.right, c.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        HBRUSH black = CreateSolidBrush(RGB(8, 6, 12));
        FillRect(mem, &c, black);
        DeleteObject(black);
        if (g_loading || g_background)
            DrawCover(mem, c, g_loading ? g_loading : g_background);
        else
            Backdrop(mem, c, 0);
        const int cy = c.bottom - 60;
        if (!g_splash.ready)
        {
            // Bottom left: a small spinning pink arc and the message.
            const int cx = 68, rad = 11;
            HPEN pen = CreatePen(PS_SOLID, 4, kPink);
            HGDIOBJ oldPen = SelectObject(mem, pen);
            const double a0 = g_splash.angle * 3.14159265 / 180.0, a1 = a0 + 4.2;
            SetArcDirection(mem, AD_CLOCKWISE);
            Arc(mem, cx - rad, cy - rad, cx + rad, cy + rad, cx + static_cast<int>(rad * std::cos(a0)), cy + static_cast<int>(rad * std::sin(a0)),
                cx + static_cast<int>(rad * std::cos(a1)), cy + static_cast<int>(rad * std::sin(a1)));
            SelectObject(mem, oldPen);
            DeleteObject(pen);
            SelectObject(mem, g_font.normal);
            ShadowText(mem, T(L"Compiling shaders, please wait. This may take a while.", L"Compilation des shaders, patiente. Cela peut prendre un moment."),
                       RECT{ cx + rad + 14, cy - 15, c.right - 460, cy + 15 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            // Bottom right: the real share of pipelines made (IVGame's count), and its percentage.
            if (g_splash.progress >= 0.0)
            {
                const double p = std::clamp(g_splash.cacheDone ? 1.0 : g_splash.shownProgress, 0.0, 1.0);
                const RECT bar{ c.right - 70 - 360, cy - 4, c.right - 70, cy + 4 };
                BlendRect(mem, bar, kWhite, 60);
                const int w = static_cast<int>((bar.right - bar.left) * p);
                if (w > 0)
                    BlendGradient(mem, RECT{ bar.left, bar.top, bar.left + w, bar.bottom }, kPink, kPurple, 255, 255);
                SelectObject(mem, g_font.bold);
                ShadowText(mem, std::to_wstring(static_cast<int>(p * 100.0)) + L" %", RECT{ bar.left, cy - 40, bar.right, cy - 10 },
                           DT_RIGHT | DT_BOTTOM | DT_SINGLELINE);
            }
        }
        else
        {
            // Bottom right, where the game shows its own prompt: "PLAY" and the key.
            const std::wstring play = T(L"PLAY", L"JOUER");
            const int glyphW = DrawGlyph(mem, 0, 0, true, false);
            const int textW = TextWidth(mem, g_font.play, play);
            const int x = c.right - 70 - glyphW - 16 - textW;
            SelectObject(mem, g_font.play);
            ShadowText(mem, play, RECT{ x, cy - 24, x + textW + 4, cy + 24 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(mem, g_font.glyph);
            DrawGlyph(mem, x + textW + 16, cy, true);
        }
        BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
    }

    // A key or mouse button pressed while the cover says "Play" (the game has the focus):
    // seen through raw input sent to the cover window (RIDEV_INPUTSINK), only as "something
    // was pressed", never which key. No keyboard hook, no key state polling.
    bool g_inputPressed = false;

    // From "Play" on: the cover is told when a key or mouse button goes down (raw input).
    void WatchInput(HWND hwnd)
    {
        RAWINPUTDEVICE rid[2] = { { 0x01, 0x06, RIDEV_INPUTSINK, hwnd },     // keyboard
                                  { 0x01, 0x02, RIDEV_INPUTSINK, hwnd } };   // mouse
        RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE));
    }

    // Any key, any pad button (Xbox through XInput, PlayStation through raw input) or a
    // mouse click since the cover said "Play".
    bool ConfirmPressed()
    {
        const bool keys = g_inputPressed;
        g_inputPressed = false;
        bool pad = g_splash.crossDown;
        constexpr WORD buttons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_START;
        for (DWORD i = 0; i < XUSER_MAX_COUNT && !pad; ++i)
        {
            XINPUT_STATE s{};
            if (XInputGetState(i, &s) == ERROR_SUCCESS && (s.Gamepad.wButtons & buttons))
                pad = true;
        }
        const bool pressed = keys || (pad && !g_splash.padWasDown);
        g_splash.padWasDown = pad;
        return pressed;
    }

    void SplashTick(HWND hwnd)
    {
        g_splash.angle = std::fmod(g_splash.angle + 12.0, 360.0);
        if (g_splash.preview)
        {
            if (ConfirmPressed())
                g_splash.fading = true;
        }
        else
        {
            if (!g_splash.game)
                if (const DWORD pid = FindGamePid())
                {
                    g_splash.gamePid = pid;
                    g_splash.game = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                }
            const bool gameGone = g_splash.game && WaitForSingleObject(g_splash.game, 0) == WAIT_OBJECT_0;
            const bool runnerGone = !g_splash.game && g_runner && WaitForSingleObject(g_runner, 0) == WAIT_OBJECT_0 && GetTickCount64() - g_splash.start > 15000;
            if (gameGone || runnerGone)
            {
                DestroyWindow(hwnd);
                return;
            }
            ReadPlayLog();
            HWND game = g_splash.gamePid ? GameWindow(g_splash.gamePid) : nullptr;
            if (game && !g_splash.titled)
            {
                DWORD_PTR r = 0;
                SendMessageTimeoutW(game, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"VI"), SMTO_ABORTIFHUNG, 200, &r);
                g_splash.titled = true;
            }
            const std::uint64_t since = GetTickCount64() - (g_splash.lastCompileLine ? g_splash.lastCompileLine : g_splash.start);
            const bool done = g_splash.cacheDone || (!g_splash.cacheStarted && since > 8000);
            if (g_splash.progress >= 0.0)
                g_splash.shownProgress += (g_splash.progress - g_splash.shownProgress) * 0.25;   // smooth, never back
            const std::uint64_t now = GetTickCount64();
            if (!g_splash.ready && !g_splash.autoConfirmAt && game && done)
            {
                // Pipelines done: the game's profile screen ("PLAYER") is passed by itself, with
                // the confirm key (Enter) a moment later, while the cover still hides it.
                SetForegroundWindow(game);
                g_splash.autoConfirmAt = now + 1500;
            }
            else if (g_splash.autoConfirmAt && !g_splash.ready && !g_splash.autoConfirmed && now >= g_splash.autoConfirmAt)
            {
                if (GetForegroundWindow() == game)
                {
                    INPUT keys[2] = {};
                    keys[0].type = keys[1].type = INPUT_KEYBOARD;
                    keys[0].ki.wVk = keys[1].ki.wVk = VK_RETURN;
                    keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(2, keys, sizeof(INPUT));
                    g_splash.autoConfirmed = true;
                    g_splash.autoConfirmAt = now + 1200;   // then the cover fades
                }
                else
                {
                    // The game does not have the focus (another window took it): the cover says
                    // "Play" with the player's key instead, and the player's own press goes on.
                    g_splash.ready = true;
                    g_pad = DetectPad();
                    ConfirmPressed();   // a key already down does not count
                    WatchInput(hwnd);
                    g_inputPressed = false;
                    SetForegroundWindow(game);
                }
            }
            else if (g_splash.autoConfirmed && now >= g_splash.autoConfirmAt)
                g_splash.fading = true;
            else if (g_splash.ready && ConfirmPressed())
                g_splash.fading = true;
            if (!g_splash.fading)
            {
                MONITORINFO mi{ sizeof(mi) };
                GetMonitorInfoW(MonitorFromWindow(game ? game : hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
                const RECT& m = mi.rcMonitor;
                SetWindowPos(hwnd, HWND_TOPMOST, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_NOACTIVATE);
            }
        }
        if (g_splash.fading)
        {
            g_splash.alpha = std::max(0, g_splash.alpha - 45);   // about 300 ms
            SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(g_splash.alpha), LWA_ALPHA);
            const std::wstring volume = L"setaudio bzmusic volume to " + std::to_wstring(g_splash.alpha * 50 / 255);
            mciSendStringW(volume.c_str(), nullptr, 0, nullptr);
            if (g_splash.alpha == 0)
            {
                if (HWND game = g_splash.gamePid ? GameWindow(g_splash.gamePid) : nullptr)
                    SetForegroundWindow(game);
                DestroyWindow(hwnd);
                return;
            }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    fs::path MusicFile()
    {
        wchar_t temp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, temp);
        return fs::path(temp) / (std::wstring(kAppTitle) + L" splash.mp3");
    }

    // The splash music (RCDATA 2) written to MusicFile(); empty when there is none.
    fs::path ExtractMusic()
    {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(2), RT_RCDATA);
        HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
        if (!data)
            return {};
        const fs::path music = MusicFile();
        std::error_code ec;
        if (fs::file_size(music, ec) == SizeofResource(nullptr, res))
            return music;   // already written (VI-SP may be playing it)
        std::ofstream out(music, std::ios::binary | std::ios::trunc);
        out.write(static_cast<const char*>(LockResource(data)), SizeofResource(nullptr, res));
        out.close();
        return out ? music : fs::path();
    }

    LRESULT CALLBACK SplashProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_PAINT:
            PaintSplash(hwnd);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            SplashTick(hwnd);
            return 0;
        case WM_INPUT:
        {
            // A PlayStation pad's Cross (the game reads the pad itself; this only watches it).
            UINT size = 0;
            GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
            std::vector<BYTE> buffer(size);
            if (size && GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) == size)
            {
                const auto* raw = reinterpret_cast<const RAWINPUT*>(buffer.data());
                if (raw->header.dwType == RIM_TYPEKEYBOARD && !(raw->data.keyboard.Flags & RI_KEY_BREAK))
                    g_inputPressed = g_splash.ready;   // a key went down (which one is not kept)
                else if (raw->header.dwType == RIM_TYPEMOUSE &&
                         (raw->data.mouse.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_DOWN)))
                    g_inputPressed = g_splash.ready;
                else if (raw->header.dwType == RIM_TYPEHID && IsSony(raw->header.hDevice) && raw->data.hid.dwCount)
                    g_splash.crossDown = SonyAnyButton(raw->data.hid.bRawData, raw->data.hid.dwSizeHid, HidProduct(raw->header.hDevice));
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        case WM_DESTROY:
        {
            KillTimer(hwnd, kSplashTimer);
            mciSendStringW(L"close bzmusic", nullptr, 0, nullptr);
            std::error_code ec;
            fs::remove(MusicFile(), ec);
            // VI-MP keeps the multiplayer layer for as long as the game runs.
            if (IsMp() && g_splash.game && WaitForSingleObject(g_splash.game, 0) == WAIT_TIMEOUT)
            {
                CreateThread(nullptr, 0, [](LPVOID) -> DWORD
                {
                    WaitForSingleObject(g_splash.game, INFINITE);
                    PostMessageW(g_main, kGameEnded, 0, 0);
                    return 0;
                }, nullptr, 0, nullptr);
            }
            else
                PostQuitMessage(0);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    void ShowSplash(bool readyPreview = false)
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = SplashProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"VILoadingCover";
        RegisterClassExW(&wc);
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoW(MonitorFromWindow(nullptr, MONITOR_DEFAULTTOPRIMARY), &mi);
        const RECT m = mi.rcMonitor;
        g_splash.start = GetTickCount64();
        g_splash.logRead = 0;
        g_splash.preview = readyPreview;
        g_splash.ready = readyPreview;
        if (readyPreview)
            g_pad = DetectPad();
        // Never active, mouse passes through: the game keeps the keyboard and the pad.
        g_splash.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, wc.lpszClassName, kAppTitle,
                                        WS_POPUP, m.left, m.top, m.right - m.left, m.bottom - m.top, nullptr, nullptr, wc.hInstance, nullptr);
        SetLayeredWindowAttributes(g_splash.hwnd, 0, 255, LWA_ALPHA);
        RAWINPUTDEVICE rid{ 0x01, 0x05, RIDEV_INPUTSINK, g_splash.hwnd };   // game pads
        RegisterRawInputDevices(&rid, 1, sizeof(rid));
        if (readyPreview)
            WatchInput(g_splash.hwnd);
        ShowWindow(g_splash.hwnd, SW_SHOWNOACTIVATE);
        SetTimer(g_splash.hwnd, kSplashTimer, 50, nullptr);
        // Music (assets/SplashAudio.mp3, RCDATA 2) looped at 5 % until the cover fades.
        if (const fs::path music = ExtractMusic(); !music.empty())
        {
            const std::wstring open = L"open \"" + music.wstring() + L"\" type mpegvideo alias bzmusic";
            if (mciSendStringW(open.c_str(), nullptr, 0, nullptr) == 0)
            {
                mciSendStringW(L"setaudio bzmusic volume to 50", nullptr, 0, nullptr);
                mciSendStringW(L"play bzmusic repeat", nullptr, 0, nullptr);
            }
        }
    }

    // --- Animations ----------------------------------------------------------------
    struct Anim
    {
        float hover = 0.0f, press = 0.0f;
        bool hot = false, down = false;
    };

    bool StepAnim(Anim& a, float dt)
    {
        const float speed = dt / 0.15f;
        const float h = a.hot ? 1.0f : 0.0f, p = a.down ? 1.0f : 0.0f;
        const float oh = a.hover, op = a.press;
        a.hover += std::clamp(h - a.hover, -speed, speed);
        a.press += std::clamp(p - a.press, -speed * 2.0f, speed * 2.0f);
        return oh != a.hover || op != a.press;
    }

    // --- Pad navigation in the menus (XInput) ------------------------------------------
    enum class Act { None, Up, Down, Left, Right, Ok, Back };
    WORD g_padPrev = 0;
    std::uint64_t g_padRepeat = 0;

    Act PollPad()
    {
        // Polling an empty slot is slow: the connected slot only, the others every 2 s.
        static int slot = -1;
        static std::uint64_t lastScan = 0;
        XINPUT_STATE s{};
        WORD b = 0;
        if (slot >= 0 && XInputGetState(static_cast<DWORD>(slot), &s) != ERROR_SUCCESS)
            slot = -1;
        if (slot < 0 && GetTickCount64() - lastScan > 2000)
        {
            lastScan = GetTickCount64();
            for (DWORD i = 0; i < XUSER_MAX_COUNT && slot < 0; ++i)
                if (XInputGetState(i, &s) == ERROR_SUCCESS)
                    slot = static_cast<int>(i);
        }
        if (slot >= 0)
            {
                b = s.Gamepad.wButtons;
                const SHORT x = s.Gamepad.sThumbLX, y = s.Gamepad.sThumbLY;
                if (y > 16000) b |= XINPUT_GAMEPAD_DPAD_UP;
                if (y < -16000) b |= XINPUT_GAMEPAD_DPAD_DOWN;
                if (x > 16000) b |= XINPUT_GAMEPAD_DPAD_RIGHT;
                if (x < -16000) b |= XINPUT_GAMEPAD_DPAD_LEFT;
            }
        const WORD pressed = b & ~g_padPrev;
        const WORD dirs = XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
        const std::uint64_t now = GetTickCount64();
        WORD fire = pressed;
        if (pressed & dirs)
            g_padRepeat = now + 380;
        else if ((b & dirs) && now >= g_padRepeat)
        {
            fire |= b & dirs;
            g_padRepeat = now + 110;
        }
        g_padPrev = b;
        if (fire & XINPUT_GAMEPAD_DPAD_UP) return Act::Up;
        if (fire & XINPUT_GAMEPAD_DPAD_DOWN) return Act::Down;
        if (fire & XINPUT_GAMEPAD_DPAD_LEFT) return Act::Left;
        if (fire & XINPUT_GAMEPAD_DPAD_RIGHT) return Act::Right;
        if (fire & XINPUT_GAMEPAD_A) return Act::Ok;
        if (fire & XINPUT_GAMEPAD_B) return Act::Back;
        return Act::None;
    }

    Act KeyAct(WPARAM vk)
    {
        switch (vk)
        {
        case VK_UP: return Act::Up;
        case VK_DOWN: return Act::Down;
        case VK_LEFT: return Act::Left;
        case VK_RIGHT: return Act::Right;
        case VK_RETURN: return Act::Ok;
        case VK_ESCAPE: return Act::Back;
        default: return Act::None;
        }
    }

    // --- Common drawing: title, bottom hints, status -----------------------------------
    void DrawTitle(HDC dc, const wchar_t* text, int cx, int y)
    {
        SelectObject(dc, g_font.title);
        SIZE size{};
        GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &size);
        const int x = cx - size.cx / 2;
        SetBkMode(dc, TRANSPARENT);
        // Soft shadow, then the letters filled with the pink-to-purple gradient.
        SetTextColor(dc, RGB(30, 12, 40));
        TextOutW(dc, x + 3, y + 3, text, static_cast<int>(wcslen(text)));
        BeginPath(dc);
        TextOutW(dc, x, y, text, static_cast<int>(wcslen(text)));
        EndPath(dc);
        SelectClipPath(dc, RGN_COPY);
        TRIVERTEX v[2] = { { x, y, static_cast<COLOR16>(255 << 8), static_cast<COLOR16>(70 << 8), static_cast<COLOR16>(170 << 8), 0 },
                           { x + size.cx, y + size.cy, static_cast<COLOR16>(110 << 8), static_cast<COLOR16>(60 << 8), static_cast<COLOR16>(230 << 8), 0 } };
        GRADIENT_RECT gr{ 0, 1 };
        GradientFill(dc, v, 2, &gr, 1, GRADIENT_FILL_RECT_V);
        SelectClipRgn(dc, nullptr);
    }

    // Bottom-right hint pills: "<label> [glyph]" for ok, then back; both clickable.
    RECT g_hint[2]{};       // 0 back, 1 ok (empty when not shown)
    POINT g_mouse{ -1, -1 };

    void DrawHints(HDC dc, const RECT& client, const wchar_t* okLabel, const wchar_t* backLabel)
    {
        const int h = 40, y = client.bottom - 22 - h;
        int x = client.right - 40;
        const wchar_t* labels[2] = { backLabel, okLabel };
        for (int i = 0; i < 2; ++i)
        {
            g_hint[i] = RECT{};
            if (!labels[i])
                continue;
            SelectObject(dc, g_font.glyph);
            const int gw = DrawGlyph(dc, 0, 0, i == 1, false);
            const int tw = TextWidth(dc, g_font.normal, labels[i]);
            const int w = 18 + tw + 12 + gw + 14;
            const RECT r{ x - w, y, x, y + h };
            g_hint[i] = r;
            const bool hot = PtInRect(&r, g_mouse) != 0;
            BlendRect(dc, r, hot ? kPink : RGB(20, 10, 28), static_cast<BYTE>(hot ? 200 : 150));
            if (hot)
                Outline(dc, r, kWhite, 255, 2);
            SelectObject(dc, g_font.normal);
            ShadowText(dc, labels[i], RECT{ r.left + 18, r.top, r.left + 18 + tw + 4, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, g_font.glyph);
            DrawGlyph(dc, r.left + 18 + tw + 12, (r.top + r.bottom) / 2, i == 1);
            x = r.left - 10;
        }
        if (!g_status.empty())
        {
            SelectObject(dc, g_font.normal);
            ShadowText(dc, g_status, RECT{ 40, y, x - 20, y + h }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, RGB(255, 225, 240));
        }
    }

    // The background, cover-fit, kept at the window size (made again when it changes).
    HBITMAP g_bgFrame = nullptr;
    SIZE g_bgSize{};

    void DrawBackground(HDC dc, const RECT& client)
    {
        if (!g_bgFrame || g_bgSize.cx != client.right || g_bgSize.cy != client.bottom)
        {
            if (g_bgFrame)
                DeleteObject(g_bgFrame);
            g_bgFrame = CreateCompatibleBitmap(dc, client.right, client.bottom);
            g_bgSize = { client.right, client.bottom };
            HDC mem = CreateCompatibleDC(dc);
            HGDIOBJ old = SelectObject(mem, g_bgFrame);
            HBRUSH b = CreateSolidBrush(RGB(12, 8, 16));
            FillRect(mem, &client, b);
            DeleteObject(b);
            if (g_background)
                DrawCover(mem, client, g_background);
            else
                Backdrop(mem, client, 0);
            // A light purple veil and a darker top for the title.
            BlendRect(mem, client, RGB(40, 16, 60), 70);
            BlendGradient(mem, RECT{ 0, 0, client.right, 140 }, RGB(20, 8, 30), RGB(20, 8, 30), 120, 0, 1.0f, true);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, g_bgFrame);
        BitBlt(dc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
    }

    // A square tile: its image, darker when not selected, a white outline when it is.
    void DrawTile(HDC dc, const RECT& base, int imageIndex, float fx, float fy, float zoom, const std::wstring& label, const std::wstring& sub,
                  const Anim& a, HFONT labelFont)
    {
        constexpr int kMargin = 6;
        const int grow = std::clamp(static_cast<int>(a.hover * 5.0f - a.press * 5.0f), -kMargin, kMargin);
        const RECT r{ base.left - grow, base.top - grow, base.right + grow, base.bottom + grow };
        // The picture is scaled once (smoothly) at the tile's largest size and kept; each
        // frame takes its centre at the current size, which reads as a slight zoom.
        static HBITMAP cache[4] = {};
        static SIZE cacheSize[4] = {};
        const SIZE full{ base.right - base.left + 2 * kMargin, base.bottom - base.top + 2 * kMargin };
        if (!cache[imageIndex] || cacheSize[imageIndex].cx != full.cx || cacheSize[imageIndex].cy != full.cy)
        {
            if (cache[imageIndex])
                DeleteObject(cache[imageIndex]);
            cache[imageIndex] = CreateCompatibleBitmap(dc, full.cx, full.cy);
            cacheSize[imageIndex] = full;
            HDC mem = CreateCompatibleDC(dc);
            HGDIOBJ old = SelectObject(mem, cache[imageIndex]);
            const RECT all{ 0, 0, full.cx, full.cy };
            if (g_tileImage[imageIndex])
                DrawCover(mem, all, g_tileImage[imageIndex]);
            else
                if (g_background)
                    DrawCover(mem, all, g_background, fx, fy, zoom);
                else
                    Backdrop(mem, all, imageIndex + 1);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, cache[imageIndex]);
        BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, mem, kMargin - grow, kMargin - grow, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
        BlendRect(dc, r, RGB(14, 6, 22), static_cast<BYTE>(std::clamp(90.0f * (1.0f - a.hover) + 60.0f * a.press, 0.0f, 255.0f)));
        const int h = r.bottom - r.top;
        BlendGradient(dc, RECT{ r.left, r.top + h * 2 / 5, r.right, r.bottom }, RGB(16, 6, 26), RGB(16, 6, 26), 0, 200, 1.3f, true);
        if (a.hover > 0.01f)
            Outline(dc, r, kWhite, static_cast<BYTE>(255 * a.hover), 3);
        SelectObject(dc, labelFont);
        const int bottom = r.bottom - (sub.empty() ? 18 : 62);
        ShadowText(dc, label, RECT{ r.left + 26, r.top, r.right - 20, bottom }, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);
        if (!sub.empty())
        {
            const int tw = TextWidth(dc, g_font.normal, sub);
            const RECT pill{ r.left + 22, r.bottom - 54, r.left + 22 + tw + 24, r.bottom - 22 };
            BlendRect(dc, pill, RGB(20, 10, 28), 150);
            SelectObject(dc, g_font.normal);
            ShadowText(dc, sub, RECT{ pill.left + 12, pill.top, pill.right, pill.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // --- Settings list (VI Launcher) ---------------------------------------------------
    enum class RowKind { Header, Mode, Rate, Controls, Display, Name, Lang, Option, Fps, Bench, Logs, Back };
    struct Row
    {
        RowKind kind;
        std::size_t option = 0;     // index in g_options
        std::wstring header;
    };
    std::vector<Row> g_rows;
    std::vector<Anim> g_rowAnim;
    int g_rowFocus = 1, g_scroll = 0;
    constexpr int kRowH = 42;
    RECT g_list{}, g_track{}, g_info{};
    bool g_dragThumb = false;

    void BuildRows()
    {
        g_rows.clear();
        g_rows.push_back({ RowKind::Header, 0, L"launcher" });
        g_rows.push_back({ RowKind::Mode });
        g_rows.push_back({ RowKind::Rate });
        g_rows.push_back({ RowKind::Name });
        g_rows.push_back({ RowKind::Controls });
        g_rows.push_back({ RowKind::Display });
        g_rows.push_back({ RowKind::Fps });
        g_rows.push_back({ RowKind::Bench });
        g_rows.push_back({ RowKind::Lang });
        std::wstring section = L"-";
        for (std::size_t i = 0; i < g_options.size(); ++i)
        {
            if (g_options[i].section != section)
            {
                section = g_options[i].section;
                g_rows.push_back({ RowKind::Header, 0, section });
            }
            g_rows.push_back({ RowKind::Option, i });
        }
        g_rows.push_back({ RowKind::Header, 0, L"advanced" });
        g_rows.push_back({ RowKind::Logs });
        g_rowAnim.assign(g_rows.size(), Anim{});
        g_rowFocus = 1;
        g_scroll = 0;
    }

    std::wstring HeaderText(const std::wstring& h)
    {
        if (h == L"launcher")
            return T(L"LAUNCHER", L"LAUNCHER");
        if (h == L"picture")
            return T(L"PICTURE", L"IMAGE");
        if (h == L"advanced")
            return T(L"ADVANCED", L"AVANCÉ");
        if (h == L"untested")
            return T(L"ADVANCED SETTINGS", L"PARAMÈTRES AVANCÉS");
        std::wstring u = h;
        for (wchar_t& c : u)
            c = towupper(c);
        return u;
    }

    std::wstring RowLabel(const Row& r)
    {
        switch (r.kind)
        {
        case RowKind::Header: return HeaderText(r.header);
        case RowKind::Mode: return T(L"Mode", L"Mode");
        case RowKind::Rate: return T(L"Frame rate", L"Images par seconde");
        case RowKind::Name: return T(L"Player name", L"Nom du joueur");
        case RowKind::Controls: return T(L"Controls", L"Contrôles");
        case RowKind::Display: return T(L"Display", L"Affichage");
        case RowKind::Lang: return T(L"Language", L"Langue");
        case RowKind::Fps: return T(L"Show FPS", L"Afficher les FPS");
        case RowKind::Bench: return T(L"Benchmark  \x25B8", L"Benchmark  \x25B8");
        case RowKind::Logs: return T(L"Logs", L"Journaux (logs)");
        case RowKind::Back: return T(L"Back", L"Retour");
        case RowKind::Option:
        {
            const Option& o = g_options[r.option];
            if (const OurText* t = Ours(o.key))
                return T(t->labelEn, t->labelFr);
            if (g_lang == 1)
                if (const FrText* f = French(o.key); f && *f->label)
                    return f->label;
            return o.label;
        }
        }
        return {};
    }

    std::wstring RowDescription(const Row& r)
    {
        switch (r.kind)
        {
        case RowKind::Mode:
            return T(L"Quality: Xbox Series X settings, the best image.\n\nPerformance: Xbox Series S settings, lighter and more stable.",
                     L"Qualité : réglages Xbox Series X, la meilleure image.\n\nPerformance : réglages Xbox Series S, plus léger et plus stable.");
        case RowKind::Rate: return T(L"Frame rate cap: 30, 40 or 60 frames per second.", L"Limite d'images par seconde : 30, 40 ou 60.");
        case RowKind::Name:
            return T(L"Name shown to other players in VI-MP.\n\nUp to 16 letters, digits, _ or -. Type it when this row is selected.",
                     L"Nom affiché aux autres joueurs dans VI-MP.\n\n16 lettres, chiffres, _ ou - au maximum. Tape-le quand cette ligne est sélectionnée.");
        case RowKind::Controls:
            return T(L"Controller: the game is played with a pad only; the mouse is never captured, so it cannot take over from the pad.\n\nKeyboard and mouse: the game is played with keyboard and mouse, keys shown on screen.\n\nAutomatic: keyboard and mouse until a pad is used.",
                     L"Manette : le jeu se joue uniquement à la manette ; la souris n'est jamais capturée, elle ne peut donc plus prendre la main sur la manette.\n\nClavier et souris : le jeu se joue au clavier et à la souris, avec les touches affichées à l'écran.\n\nAutomatique : clavier et souris jusqu'à ce qu'une manette soit utilisée.");
        case RowKind::Display:
            return T(L"How the game is shown: full screen (a borderless window over the whole screen), in a window, or borderless in its window size.",
                     L"Comment le jeu s'affiche : plein écran (une fenêtre sans bordure sur tout l'écran), en fenêtre, ou sans bordure à la taille de sa fenêtre.");
        case RowKind::Lang: return T(L"Language of the launcher.", L"Langue du launcher.");
        case RowKind::Bench:
            return T(L"Measures your PC in the game: it launches the game, you play normally for 4 minutes, the game closes by itself and the results are shown (average, minimum and maximum FPS, 1% low, frame time, GPU, VRAM, CPU and RAM use). Saved in Content\\data\\benchmark.",
                     L"Mesure ton PC dans le jeu : lance le jeu, tu joues normalement 4 minutes, le jeu se ferme tout seul et les résultats s'affichent (FPS moyens, minimum et maximum, 1 % low, temps par image, utilisation GPU, VRAM, CPU et RAM). Enregistré dans Content\\data\\benchmark.");
        case RowKind::Fps:
            return T(L"Shows the frame rate in the top right corner of the game: FPS, frame time (ms) and 1 % low.",
                     L"Affiche les images par seconde en haut à droite du jeu : FPS, temps par image (ms) et 1 % low.");
        case RowKind::Logs:
            return T(L"Enable only if asked, for troubleshooting. Off: no log file (a little faster); crashes are still reported.",
                     L"À activer seulement si on te le demande, pour le dépannage. Désactivé : aucun fichier log (un peu plus rapide) ; les plantages sont quand même enregistrés.");
        case RowKind::Back: return T(L"Back to the main menu.", L"Retour au menu principal.");
        case RowKind::Option:
        {
            const Option& o = g_options[r.option];
            if (const OurText* t = Ours(o.key))
                return T(t->aboutEn, t->aboutFr);
            if (g_lang == 1)
                if (const FrText* f = French(o.key); f && *f->about)
                    return f->about;
            return o.about + (o.effect.empty() ? L"" : L"\n\n" + o.effect);
        }
        default: return {};
        }
    }

    bool RowHasValue(const Row& r) { return r.kind == RowKind::Mode || r.kind == RowKind::Rate || r.kind == RowKind::Lang || r.kind == RowKind::Controls || r.kind == RowKind::Display || r.kind == RowKind::Fps || r.kind == RowKind::Logs || r.kind == RowKind::Option; }

    std::wstring RowValue(const Row& r)
    {
        switch (r.kind)
        {
        case RowKind::Mode: return g_seriesS ? L"Performance" : T(L"Quality", L"Qualité");
        case RowKind::Rate: return g_rate;
        case RowKind::Display: return g_display == 1 ? T(L"Windowed", L"Fenêtre") : g_display == 2 ? T(L"Borderless", L"Sans bordure") : T(L"Full screen", L"Plein écran");
        case RowKind::Controls: return g_controls == 1 ? T(L"Controller", L"Manette") : g_controls == 2 ? T(L"Keyboard and mouse", L"Clavier et souris") : T(L"Automatic", L"Automatique");
        case RowKind::Lang: return g_lang == 1 ? L"Français" : L"English";
        case RowKind::Fps: return g_fps ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Logs: return g_logs ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Name: return g_playerName;
        case RowKind::Option: return ShowValue(g_options[r.option].value);
        default: return {};
        }
    }

    void ChangeRow(HWND hwnd, const Row& r, int dir)
    {
        switch (r.kind)
        {
        case RowKind::Mode:
            g_seriesS = !g_seriesS;
            WritePrefs();
            WriteOptions();
            break;
        case RowKind::Rate:
        {
            static const wchar_t* rates[3] = { L"30", L"40", L"60" };
            int k = 2;
            for (int i = 0; i < 3; ++i)
                if (g_rate == rates[i])
                    k = i;
            g_rate = rates[(k + dir + 3) % 3];
            WriteOptions();
            break;
        }
        case RowKind::Display:
            g_display = (g_display + dir + 3) % 3;
            WritePrefs();
            break;
        case RowKind::Fps:
            g_fps = !g_fps;
            WritePrefs();
            break;
        case RowKind::Logs:
            g_logs = !g_logs;
            WritePrefs();
            break;
        case RowKind::Controls:
            g_controls = (g_controls + dir + 3) % 3;
            WritePrefs();
            break;
        case RowKind::Lang:
            g_lang = g_lang == 1 ? 0 : 1;
            WritePrefs();
            g_status.clear();
            break;
        case RowKind::Option:
        {
            Option& o = g_options[r.option];
            if (o.values.empty())
                break;
            auto at = std::find(o.values.begin(), o.values.end(), o.value);
            const int n = static_cast<int>(o.values.size());
            const int k = at == o.values.end() ? 0 : static_cast<int>(at - o.values.begin());
            o.value = o.values[(k + dir + n) % n];
            g_iniDirty = true;
            SetTimer(hwnd, kSaveTimer, 400, nullptr);
            break;
        }
        default:
            break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    int VisibleRows() { return (g_list.bottom - g_list.top) / kRowH; }
    int MaxScroll() { return std::max(0, static_cast<int>(g_rows.size()) - VisibleRows()); }

    void EnsureVisible()
    {
        if (g_rowFocus < g_scroll + 1)
            g_scroll = std::max(0, g_rowFocus - 1);
        if (g_rowFocus >= g_scroll + VisibleRows() - 1)
            g_scroll = g_rowFocus - VisibleRows() + 2;
        g_scroll = std::clamp(g_scroll, 0, MaxScroll());
    }

    void MoveRowFocus(int dir)
    {
        int i = g_rowFocus;
        do
            i = (i + dir + static_cast<int>(g_rows.size())) % static_cast<int>(g_rows.size());
        while (g_rows[i].kind == RowKind::Header);
        g_rowFocus = i;
        EnsureVisible();
    }

    RECT RowRect(int i) { return RECT{ g_list.left, g_list.top + (i - g_scroll) * kRowH, g_list.right, g_list.top + (i - g_scroll + 1) * kRowH }; }
    RECT ValueRect(const RECT& row) { return RECT{ row.right - 300, row.top, row.right - 14, row.bottom }; }

    int RowAt(POINT pt)
    {
        if (!PtInRect(&g_list, pt))
            return -1;
        const int i = g_scroll + (pt.y - g_list.top) / kRowH;
        return i >= 0 && i < static_cast<int>(g_rows.size()) && g_rows[i].kind != RowKind::Header ? i : -1;
    }

    RECT ThumbRect()
    {
        const int total = static_cast<int>(g_rows.size()), vis = VisibleRows();
        const int th = g_track.bottom - g_track.top;
        if (total <= vis)
            return g_track;
        const int h = std::max(30, th * vis / total);
        const int y = g_track.top + (th - h) * g_scroll / std::max(1, MaxScroll());
        return RECT{ g_track.left, y, g_track.right, y + h };
    }

    void PaintSettings(HDC dc, const RECT& client)
    {
        SelectObject(dc, g_font.big);
        ShadowText(dc, T(L"SETTINGS", L"PARAMÈTRES"), RECT{ g_list.left, 92, g_list.right, 124 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kWhite);
        BlendRect(dc, g_list, RGB(16, 8, 24), 120);
        const int saved = SaveDC(dc);
        IntersectClipRect(dc, g_list.left, g_list.top, g_list.right, g_list.bottom);
        const int last = std::min(static_cast<int>(g_rows.size()), g_scroll + VisibleRows() + 1);
        for (int i = g_scroll; i < last; ++i)
        {
            const Row& row = g_rows[i];
            const RECT r = RowRect(i);
            if (row.kind == RowKind::Header)
            {
                SelectObject(dc, g_font.tiny);
                ShadowText(dc, RowLabel(row), RECT{ r.left + 18, r.top + 8, r.right, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(255, 120, 190));
                BlendRect(dc, RECT{ r.left + 18, r.bottom - 6, r.right - 18, r.bottom - 5 }, kPink, 120);
                continue;
            }
            const float a = g_rowAnim[i].hover;
            if (a > 0.01f)
                BlendGradient(dc, RECT{ r.left, r.top + 3, r.right, r.bottom - 3 }, kPink, kPurple, static_cast<BYTE>(230 * a), static_cast<BYTE>(60 * a), 0.9f);
            SelectObject(dc, g_font.bold);
            const RECT v = ValueRect(r);
            ShadowText(dc, RowLabel(row), RECT{ r.left + 18 + static_cast<int>(6 * a), r.top, v.left - 10, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (row.kind == RowKind::Name)
            {
                // Semi-transparent box with the name (and a caret when selected).
                const RECT box{ v.left + 40, r.top + 7, v.right - 40, r.bottom - 7 };
                BlendRect(dc, box, kWhite, static_cast<BYTE>(40 + 30 * a));
                Outline(dc, box, kWhite, static_cast<BYTE>(90 + 120 * a), 1);
                std::wstring text = g_playerName;
                if (i == g_rowFocus && (GetTickCount64() / 500) % 2 == 0)
                    text += L"|";
                SelectObject(dc, g_font.normal);
                ShadowText(dc, text, box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            else if (RowHasValue(row))
            {
                SelectObject(dc, g_font.normal);
                const COLORREF col = Mix(RGB(215, 200, 230), kWhite, a);
                ShadowText(dc, L"\x2039", RECT{ v.left, v.top, v.left + 30, v.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, col);
                ShadowText(dc, L"\x203A", RECT{ v.right - 30, v.top, v.right, v.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, col);
                ShadowText(dc, RowValue(row), RECT{ v.left + 30, v.top, v.right - 30, v.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, col);
            }
        }
        RestoreDC(dc, saved);
        // Vertical scroll bar.
        BlendRect(dc, g_track, kWhite, 40);
        BlendRect(dc, ThumbRect(), kPink, 230);
        // Description on the right.
        BlendRect(dc, g_info, RGB(16, 8, 24), 170);
        const Row& focus = g_rows[g_rowFocus];
        SelectObject(dc, g_font.big);
        ShadowText(dc, RowLabel(focus), RECT{ g_info.left + 26, g_info.top + 20, g_info.right - 26, g_info.top + 56 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kPink);
        BlendRect(dc, RECT{ g_info.left + 26, g_info.top + 62, g_info.left + 86, g_info.top + 65 }, kPink, 255);
        SelectObject(dc, g_font.normal);
        RECT body{ g_info.left + 26, g_info.top + 82, g_info.right - 26, g_info.bottom - 20 };
        SetTextColor(dc, RGB(238, 230, 245));
        DrawTextW(dc, RowDescription(focus).c_str(), -1, &body, DT_LEFT | DT_WORDBREAK);
        if (focus.kind == RowKind::Option)
        {
            const Option& o = g_options[focus.option];
            std::wstring values;
            for (const std::wstring& v : o.values)
                values += (values.empty() ? L"" : L", ") + ShowValue(v);
            RECT vr{ g_info.left + 26, g_info.bottom - 96, g_info.right - 26, g_info.bottom - 20 };
            SelectObject(dc, g_font.tiny);
            SetTextColor(dc, RGB(200, 180, 215));
            DrawTextW(dc, (std::wstring(T(L"Values: ", L"Valeurs : ")) + values).c_str(), -1, &vr, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        }
        (void)client;
    }

    // --- Main menu (VI Launcher) ----------------------------------------------------------
    enum class Screen { Menu, Settings, Updates, Browser, Lobby };
    Screen g_screen = IsMp() ? Screen::Browser : Screen::Menu;
    RECT g_tiles[4]{};
    Anim g_tileAnim[4];
    int g_tileFocus = 0, g_rightFocus = 1;
    bool g_hasSave = false;

    std::wstring TileLabel(int i)
    {
        switch (i)
        {
        case 0: return g_hasSave ? T(L"CONTINUE", L"CONTINUER") : T(L"NEW GAME", L"NOUVELLE PARTIE");
        case 1: return L"DISCORD";
        case 2: return L"VI-MP";
        default: return T(L"SETTINGS", L"PARAMÈTRES");
        }
    }

    std::wstring TileSub(int i)
    {
        return i == 1 ? T(L"Join the community", L"Rejoins la communauté") : L"";
    }

    // --- Update check ------------------------------------------------------------------
    // At start, in the background: the tag of the latest GitHub release of the project
    // (GET api.github.com/repos/elaaabozak/VI-SP/releases/latest, no account, nothing
    // of the user's sent, 5 s at most, silent on failure). Newer than this exe: a pink
    // banner "Update available" that opens the Discord, where the update is published.
    std::wstring g_newVersion;      // e.g. "1.0.3", empty when up to date or unknown
    RECT g_updateBanner{};

    std::vector<int> VersionParts(const std::wstring& v)
    {
        std::vector<int> parts;
        int n = -1;
        for (wchar_t c : v)
            if (iswdigit(c))
                n = (n < 0 ? 0 : n * 10) + (c - L'0');
            else if (n >= 0)
            {
                parts.push_back(n);
                n = -1;
            }
        if (n >= 0)
            parts.push_back(n);
        return parts;
    }

    DWORD WINAPI CheckUpdate(LPVOID)
    {
        HINTERNET session = WinHttpOpen(L"VI-Launcher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session)
            return 0;
        WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
        std::string body;
        if (HINTERNET connect = WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0))
        {
            if (HINTERNET request = WinHttpOpenRequest(connect, L"GET", L"/repos/elaaabozak/VI-SP/releases/latest", nullptr, WINHTTP_NO_REFERER,
                                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE))
            {
                if (WinHttpSendRequest(request, L"Accept: application/vnd.github+json\r\n", static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                    WinHttpReceiveResponse(request, nullptr))
                {
                    char buffer[4096];
                    DWORD read = 0;
                    while (body.size() < 512 * 1024 && WinHttpReadData(request, buffer, sizeof(buffer), &read) && read)
                        body.append(buffer, read);
                }
                WinHttpCloseHandle(request);
            }
            WinHttpCloseHandle(connect);
        }
        WinHttpCloseHandle(session);
        const auto at = body.find("\"tag_name\"");
        if (at == std::string::npos)
            return 0;
        const auto q1 = body.find('"', body.find(':', at) + 1), q2 = q1 == std::string::npos ? q1 : body.find('"', q1 + 1);
        if (q2 == std::string::npos)
            return 0;
        const std::wstring tag = Widen(body.substr(q1 + 1, q2 - q1 - 1));
        if (VersionParts(tag) > VersionParts(kVersion))
        {
            auto* copy = new std::wstring(tag);
            if (!PostMessageW(g_main, kUpdateFound, 0, reinterpret_cast<LPARAM>(copy)))
                delete copy;
        }
        return 0;
    }

    // The banner: "Update available: vX" and two buttons, the Discord "Update" channel (for
    // members) and the invite (for everyone else).
    RECT g_updateButton[2]{};

    void DrawUpdateBanner(HDC dc, const RECT& client)
    {
        g_updateBanner = g_updateButton[0] = g_updateButton[1] = RECT{};
        if (g_newVersion.empty())
            return;
        // Room: the right column, clear of the title (x 660 .. right - 40). The text gets
        // smaller, then shorter, then cut with "..." until text and buttons fit inside.
        const int left = 660, right = static_cast<int>(client.right) - 40, room = right - left;
        const wchar_t* labels[2] = { T(L"Update channel", L"Salon Update"), T(L"Join", L"Rejoindre") };
        const int bw0 = TextWidth(dc, g_font.tiny, labels[0]) + 20, bw1 = TextWidth(dc, g_font.tiny, labels[1]) + 20;
        const int buttons = 12 + bw0 + 6 + bw1 + 6;
        std::wstring text = std::wstring(T(L"Update ", L"Mise à jour ")) + g_newVersion + T(L" available", L" dispo");
        HFONT font = g_font.bold;
        if (16 + TextWidth(dc, font, text) + buttons > room)
            font = g_font.normal;
        if (16 + TextWidth(dc, font, text) + buttons > room)
            text = std::wstring(T(L"Update ", L"Mise à jour ")) + g_newVersion;
        const int tw = std::min(TextWidth(dc, font, text), room - 16 - buttons);
        g_updateBanner = RECT{ right - (16 + tw + buttons), 84, right, 120 };
        BlendGradient(dc, g_updateBanner, kPink, kPurple, 245, 245);
        SelectObject(dc, font);
        ShadowText(dc, text, RECT{ g_updateBanner.left + 12, g_updateBanner.top, g_updateBanner.left + 12 + tw + 4, g_updateBanner.bottom },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        int x = g_updateBanner.left + 16 + tw + 12;
        for (int i = 0; i < 2; ++i)
        {
            const int bw = i == 0 ? bw0 : bw1;
            g_updateButton[i] = RECT{ x, g_updateBanner.top + 6, x + bw, g_updateBanner.bottom - 6 };
            const bool hot = PtInRect(&g_updateButton[i], g_mouse) != 0;
            BlendRect(dc, g_updateButton[i], hot ? kWhite : RGB(20, 10, 28), static_cast<BYTE>(hot ? 230 : 150));
            SelectObject(dc, g_font.tiny);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, hot ? kPink : kWhite);
            RECT t = g_updateButton[i];
            DrawTextW(dc, labels[i], -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            x += bw + 6;
        }
    }

    // A pink "IN DEVELOPMENT" badge with its top-right corner at (right, top).
    void DrawDevBadge(HDC dc, int right, int top)
    {
        const std::wstring text = T(L"IN DEVELOPMENT", L"EN DÉVELOPPEMENT");
        const int w = TextWidth(dc, g_font.tiny, text) + 24;
        const RECT r{ right - w, top, right, top + 26 };
        BlendGradient(dc, r, kPink, kPurple, 240, 240);
        SelectObject(dc, g_font.tiny);
        ShadowText(dc, text, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void PaintMenu(HDC dc)
    {
        // Tile pictures: parts of the background unless tile images were built in.
        static const float fx[4] = { 0.02f, 0.95f, 0.75f, 0.45f }, fy[4] = { 0.35f, 0.1f, 0.6f, 0.55f }, zoom[4] = { 1.15f, 1.9f, 2.2f, 2.0f };
        for (int i = 0; i < 4; ++i)
        {
            const std::wstring sub = i == 0 ? (g_hasSave ? T(L"Continue from where you left.", L"Reprends là où tu t'es arrêté.")
                                                         : T(L"Start a new story.", L"Commence une nouvelle histoire."))
                                            : TileSub(i);
            if (i != g_tileFocus)
                DrawTile(dc, g_tiles[i], i, fx[i], fy[i], zoom[i], TileLabel(i), sub, g_tileAnim[i], i == 0 ? g_font.tile : g_font.play);
        }
        // The selected one last, over its neighbours.
        const int i = g_tileFocus;
        const std::wstring sub = i == 0 ? (g_hasSave ? T(L"Continue from where you left.", L"Reprends là où tu t'es arrêté.")
                                                     : T(L"Start a new story.", L"Commence une nouvelle histoire."))
                                        : TileSub(i);
        DrawTile(dc, g_tiles[i], i, fx[i], fy[i], zoom[i], TileLabel(i), sub, g_tileAnim[i], i == 0 ? g_font.tile : g_font.play);
        const int grow = static_cast<int>(g_tileAnim[2].hover * 5.0f - g_tileAnim[2].press * 5.0f);
        DrawDevBadge(dc, g_tiles[2].right + grow - 12, g_tiles[2].top - grow + 12);
    }

    // --- Updates (placeholder patch notes; updates.txt next to the exe replaces them) ---
    RECT g_updatesPanel{};

    std::wstring UpdatesText()
    {
        std::ifstream in(ExeDirectory() / L"updates.txt", std::ios::binary);
        if (in)
        {
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0)
                text.erase(0, 3);
            return Widen(text);
        }
        return T(L"VI Launcher\n\n"
                 L"\x2022 New menu: Continue / New game, Updates, VI-MP, Settings.\n"
                 L"\x2022 Settings: every option of the game's settings.ini, in English and French.\n"
                 L"\x2022 Loading screen: \"Play\" with the key of your keyboard or pad when the game is ready.\n"
                 L"\x2022 VI-MP: server browser (multiplayer in development).\n\n"
                 L"Our patch notes will be shown here.",
                 L"VI Launcher\n\n"
                 L"\x2022 Nouveau menu : Continuer / Nouvelle partie, Mises à jour, VI-MP, Paramètres.\n"
                 L"\x2022 Paramètres : toutes les options du settings.ini du jeu, en anglais et en français.\n"
                 L"\x2022 Écran de chargement : « Jouer » avec la touche de ton clavier ou de ta manette quand le jeu est prêt.\n"
                 L"\x2022 VI-MP : liste des serveurs (multijoueur en développement).\n\n"
                 L"Nos notes de mise à jour s'afficheront ici.");
    }

    void PaintUpdates(HDC dc)
    {
        BlendRect(dc, g_updatesPanel, RGB(16, 8, 24), 185);
        SelectObject(dc, g_font.big);
        ShadowText(dc, T(L"UPDATES", L"MISES À JOUR"), RECT{ g_updatesPanel.left + 32, g_updatesPanel.top + 24, g_updatesPanel.right, g_updatesPanel.top + 60 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, kPink);
        BlendRect(dc, RECT{ g_updatesPanel.left + 32, g_updatesPanel.top + 66, g_updatesPanel.left + 92, g_updatesPanel.top + 69 }, kPink, 255);
        SelectObject(dc, g_font.normal);
        RECT body{ g_updatesPanel.left + 32, g_updatesPanel.top + 88, g_updatesPanel.right - 32, g_updatesPanel.bottom - 24 };
        SetTextColor(dc, RGB(238, 230, 245));
        DrawTextW(dc, UpdatesText().c_str(), -1, &body, DT_LEFT | DT_WORDBREAK);
    }

    // --- VI-MP: server browser ----------------------------------------------------------
    struct ServerRow
    {
        std::wstring name, address, mode;
        int players = 0, maxPlayers = 0;
        std::atomic<int> ping{ -2 };   // -2 not measured yet, -1 unreachable, else ms
        ServerRow() = default;
        ServerRow(const ServerRow& o) : name(o.name), address(o.address), mode(o.mode), players(o.players), maxPlayers(o.maxPlayers), ping(o.ping.load()) {}
    };
    std::vector<ServerRow> g_servers;
    std::wstring g_address;            // Direct connect
    RECT g_serverList{}, g_side{}, g_addressBox{}, g_buttons[5]{}, g_lobbyButtons[2]{}, g_chatBox{};
    Anim g_lobbyAnim[2];
    int g_lobbyFocus = 0;              // 0 Play, 1 Leave
    Anim g_serverAnim[10], g_buttonAnim[5];
    int g_mpFocus = 0;                 // 0..n-1 servers, n address, n+1.. buttons
    int g_selected = -1;
    constexpr int kServerRowH = 44, kMaxServers = 8;
    SOCKET g_listen = INVALID_SOCKET;

    fs::path ServersJson() { return ExeDirectory() / L"servers.json"; }

    std::string JsonField(const std::string& obj, const char* key)
    {
        const std::string k = std::string("\"") + key + "\"";
        auto at = obj.find(k);
        if (at == std::string::npos)
            return {};
        at = obj.find(':', at + k.size());
        if (at == std::string::npos)
            return {};
        ++at;
        while (at < obj.size() && (obj[at] == ' ' || obj[at] == '\t'))
            ++at;
        if (at < obj.size() && obj[at] == '"')
        {
            const auto end = obj.find('"', at + 1);
            return end == std::string::npos ? std::string() : obj.substr(at + 1, end - at - 1);
        }
        auto end = at;
        while (end < obj.size() && (std::isdigit(static_cast<unsigned char>(obj[end])) || obj[end] == '-'))
            ++end;
        return obj.substr(at, end - at);
    }

    void LoadServers()
    {
        g_servers.clear();
        if (!fs::exists(ServersJson()))
        {
            std::ofstream out(ServersJson(), std::ios::trunc);
            out << "{\n  \"_comment\": \"EXAMPLES only: replace with real servers. Fields: name, address (host:port), mode, players, max_players.\",\n"
                   "  \"servers\": [\n"
                   "    { \"name\": \"Local server (example)\", \"address\": \"127.0.0.1:30120\", \"mode\": \"Free roam\", \"players\": 0, \"max_players\": 32 }\n"
                   "  ]\n}\n";
        }
        std::ifstream in(ServersJson(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto list = text.find("\"servers\"");
        for (auto at = text.find('{', list == std::string::npos ? 0 : list); at != std::string::npos && g_servers.size() < kMaxServers; at = text.find('{', at + 1))
        {
            const auto end = text.find('}', at);
            if (end == std::string::npos)
                break;
            const std::string obj = text.substr(at, end - at + 1);
            ServerRow row;
            row.name = Widen(JsonField(obj, "name"));
            row.address = Widen(JsonField(obj, "address"));
            row.mode = Widen(JsonField(obj, "mode"));
            row.players = std::atoi(JsonField(obj, "players").c_str());
            row.maxPlayers = std::atoi(JsonField(obj, "max_players").c_str());
            if (!row.address.empty())
                g_servers.push_back(row);
            at = end;
        }
    }

    int TcpPing(const std::wstring& address)
    {
        const auto colon = address.rfind(L':');
        if (colon == std::wstring::npos)
            return -1;
        const std::string host = Narrow(address.substr(0, colon)), port = Narrow(address.substr(colon + 1));
        addrinfo hints{}, *res = nullptr;
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res)
            return -1;
        int result = -1;
        SOCKET s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (s != INVALID_SOCKET)
        {
            u_long nb = 1;
            ioctlsocket(s, FIONBIO, &nb);
            const auto t0 = GetTickCount64();
            connect(s, res->ai_addr, static_cast<int>(res->ai_addrlen));
            fd_set w, e;
            FD_ZERO(&w);
            FD_ZERO(&e);
            FD_SET(s, &w);
            FD_SET(s, &e);
            timeval tv{ 1, 0 };
            if (select(0, nullptr, &w, &e, &tv) > 0 && FD_ISSET(s, &w))
                result = static_cast<int>(GetTickCount64() - t0);
            closesocket(s);
        }
        freeaddrinfo(res);
        return result;
    }

    void RefreshPings()
    {
        LoadServers();
        for (std::size_t i = 0; i < g_servers.size(); ++i)
            CreateThread(nullptr, 0, [](LPVOID p) -> DWORD
            {
                auto* job = static_cast<std::pair<std::size_t, std::wstring>*>(p);
                const int ms = TcpPing(job->second);
                PostMessageW(g_main, kPingDone, job->first, static_cast<LPARAM>(ms));
                delete job;
                return 0;
            }, new std::pair<std::size_t, std::wstring>(i, g_servers[i].address), 0, nullptr);
    }

    // The multiplayer layer (placeholder): a log, and for Host a TCP listener on 7777.
    void LayerLog(const std::wstring& text)
    {
        std::error_code ec;
        fs::create_directories(g_content / L"logs", ec);
        std::ofstream out(g_content / L"logs" / L"vi-mp.log", std::ios::app);
        SYSTEMTIME t;
        GetLocalTime(&t);
        char stamp[32];
        sprintf_s(stamp, "%02u:%02u:%02u ", t.wHour, t.wMinute, t.wSecond);
        out << stamp << Narrow(text) << "\n";
    }

    // --- VI-MP networking: our dedicated server (Server\Launch Server.exe, src/server/server.cpp) ----
    // One TCP connection; lines "<COMMAND>\t<fields...>\n" both ways. The reading thread posts
    // each line to the window (kNetLine). Discord sign-in, when the server asks: the browser
    // opens Discord's authorize page, which sends the player back to 127.0.0.1:53134/callback;
    // the code goes to the server, which alone holds the app's secret.
    constexpr UINT kNetLine = WM_APP + 4;
    constexpr int kDefaultPort = 30120;
    SOCKET g_net = INVALID_SOCKET;
    HANDLE g_serverProc = nullptr;     // the server Host started
    std::wstring g_lobbyName, g_lobbyMotd, g_netStatus, g_chatInput, g_discordName;
    std::vector<std::wstring> g_lobbyPlayers, g_chat;

    void NetSend(const std::wstring& line)
    {
        if (g_net == INVALID_SOCKET)
            return;
        const std::string data = Narrow(line) + "\n";
        send(g_net, data.data(), static_cast<int>(data.size()), 0);
    }

    void PostLine(const std::string& line)
    {
        auto* copy = new std::wstring(Widen(line));
        if (!PostMessageW(g_main, kNetLine, 0, reinterpret_cast<LPARAM>(copy)))
            delete copy;
    }

    // Connects to host[:port] and reads lines until the server closes (then "CLOSED").
    void NetConnect(const std::wstring& address)
    {
        auto* job = new std::wstring(address);
        CreateThread(nullptr, 0, [](LPVOID p) -> DWORD
        {
            std::wstring address = *static_cast<std::wstring*>(p);
            delete static_cast<std::wstring*>(p);
            // password@host:port: a server with a password.
            std::wstring password;
            if (const auto at = address.rfind(L'@'); at != std::wstring::npos)
            {
                password = address.substr(0, at);
                address = address.substr(at + 1);
            }
            std::wstring host = address, port = std::to_wstring(kDefaultPort);
            if (const auto colon = address.rfind(L':'); colon != std::wstring::npos)
            {
                host = address.substr(0, colon);
                port = address.substr(colon + 1);
            }
            addrinfo hints{}, *res = nullptr;
            hints.ai_family = AF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            if (getaddrinfo(Narrow(host).c_str(), Narrow(port).c_str(), &hints, &res) != 0 || !res)
            {
                PostLine("FAILED");
                return 0;
            }
            SOCKET s = INVALID_SOCKET;
            for (addrinfo* a = res; a && s == INVALID_SOCKET; a = a->ai_next)
            {
                s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
                if (s != INVALID_SOCKET && connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) != 0)
                {
                    closesocket(s);
                    s = INVALID_SOCKET;
                }
            }
            freeaddrinfo(res);
            if (s == INVALID_SOCKET)
            {
                PostLine("FAILED");
                return 0;
            }
            g_net = s;
            NetSend(L"HELLO\t1\t" + g_playerName + (password.empty() ? L"" : L"\t" + password));
            std::string buffer;
            char chunk[2048];
            for (int n; (n = recv(s, chunk, sizeof(chunk), 0)) > 0;)
            {
                buffer.append(chunk, n);
                for (auto nl = buffer.find('\n'); nl != std::string::npos; nl = buffer.find('\n'))
                {
                    std::string line = buffer.substr(0, nl);
                    buffer.erase(0, nl + 1);
                    if (!line.empty() && line.back() == '\r')
                        line.pop_back();
                    PostLine(line);
                }
            }
            closesocket(s);
            if (g_net == s)
                g_net = INVALID_SOCKET;
            PostLine("CLOSED");
            return 0;
        }, job, 0, nullptr);
    }

    void NetLeave()
    {
        if (g_net != INVALID_SOCKET)
        {
            NetSend(L"BYE");
            shutdown(g_net, SD_BOTH);
        }
        if (g_serverProc)
        {
            TerminateProcess(g_serverProc, 0);   // the server this VI-MP started (by its handle)
            CloseHandle(g_serverProc);
            g_serverProc = nullptr;
        }
    }

    // Discord sign-in: the browser, then the code caught on 127.0.0.1:53134 and sent to the server.
    void DiscordLogin(const std::wstring& clientId, const std::wstring& redirect)
    {
        auto* job = new std::wstring(redirect);
        SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(53134);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (listener == INVALID_SOCKET || bind(listener, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(listener, 1) != 0)
        {
            if (listener != INVALID_SOCKET)
                closesocket(listener);
            delete job;
            g_netStatus = T(L"Discord sign-in: port 53134 is busy.", L"Connexion Discord : le port 53134 est occupé.");
            return;
        }
        std::wstring encoded;
        for (wchar_t ch : redirect)
        {
            if (iswalnum(ch) || ch == L'-' || ch == L'_' || ch == L'.' || ch == L'~')
                encoded += ch;
            else
            {
                wchar_t hex[4];
                swprintf_s(hex, L"%%%02X", static_cast<unsigned>(ch) & 0xFF);
                encoded += hex;
            }
        }
        const std::wstring url = L"https://discord.com/oauth2/authorize?client_id=" + clientId + L"&response_type=code&scope=identify&redirect_uri=" + encoded;
        ShellExecuteW(g_main, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        g_netStatus = T(L"Sign in with Discord in your browser...", L"Connecte-toi avec Discord dans ton navigateur...");
        static SOCKET s_listener;
        s_listener = listener;
        CreateThread(nullptr, 0, [](LPVOID p) -> DWORD
        {
            delete static_cast<std::wstring*>(p);
            const SOCKET l = s_listener;
            fd_set set;
            FD_ZERO(&set);
            FD_SET(l, &set);
            timeval tv{ 180, 0 };
            std::string code;
            if (select(0, &set, nullptr, nullptr, &tv) > 0)
            {
                SOCKET c = accept(l, nullptr, nullptr);
                char buf[4096] = {};
                const int n = c == INVALID_SOCKET ? 0 : recv(c, buf, sizeof(buf) - 1, 0);
                const std::string req(buf, n > 0 ? n : 0);
                if (const auto at = req.find("code="); at != std::string::npos)
                    code = req.substr(at + 5, req.find_first_of("& \r\n", at + 5) - at - 5);
                const std::string page = code.empty() ? "Sign-in cancelled. / Connexion annulée." : "VI-MP: you are signed in, you can close this tab. / Tu es connecté, tu peux fermer cet onglet.";
                const std::string reply = "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                                          std::to_string(page.size()) + "\r\n\r\n" + page;
                if (c != INVALID_SOCKET)
                {
                    send(c, reply.data(), static_cast<int>(reply.size()), 0);
                    closesocket(c);
                }
            }
            closesocket(l);
            PostLine(code.empty() ? "LOGINFAILED" : "LOGINCODE\t" + code);
            return 0;
        }, job, 0, nullptr);
    }

    std::vector<std::wstring> Fields(const std::wstring& line)
    {
        std::vector<std::wstring> f;
        std::size_t at = 0;
        for (auto tab = line.find(L'\t'); ; tab = line.find(L'\t', at))
        {
            f.push_back(line.substr(at, tab == std::wstring::npos ? std::wstring::npos : tab - at));
            if (tab == std::wstring::npos)
                break;
            at = tab + 1;
        }
        return f;
    }

    void AddChat(const std::wstring& text)
    {
        g_chat.push_back(text);
        if (g_chat.size() > 60)
            g_chat.erase(g_chat.begin());
    }

    int ServerCount() { return static_cast<int>(g_servers.size()); }
    const wchar_t* ButtonText(int b)
    {
        switch (b)
        {
        case 0: return T(L"JOIN", L"REJOINDRE");
        case 1: return T(L"HOST", L"HÉBERGER");
        case 2: return T(L"REFRESH", L"ACTUALISER");
        case 3: return T(L"SETTINGS", L"PARAMÈTRES");
        default: return T(L"BACK", L"RETOUR");
        }
    }

    RECT ServerRect(int i)
    {
        const int y = g_serverList.top + 60 + i * kServerRowH;
        return RECT{ g_serverList.left + 10, y, g_serverList.right - 10, y + kServerRowH - 6 };
    }

    void PaintBrowser(HDC dc)
    {
        // Server list.
        BlendRect(dc, g_serverList, RGB(16, 8, 24), 130);
        SelectObject(dc, g_font.big);
        ShadowText(dc, T(L"SERVERS", L"SERVEURS"), RECT{ g_serverList.left + 24, g_serverList.top + 14, g_serverList.right, g_serverList.top + 46 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, kPink);
        const int cName = g_serverList.left + 24, cPlayers = g_serverList.right - 330, cPing = g_serverList.right - 210, cMode = g_serverList.right - 120;
        SelectObject(dc, g_font.tiny);
        const int hy = g_serverList.top + 34;
        ShadowText(dc, T(L"Players", L"Joueurs"), RECT{ cPlayers, hy, cPing, hy + 24 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(200, 180, 215));
        ShadowText(dc, L"Ping", RECT{ cPing, hy, cMode, hy + 24 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(200, 180, 215));
        ShadowText(dc, L"Mode", RECT{ cMode, hy, g_serverList.right - 10, hy + 24 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(200, 180, 215));
        for (int i = 0; i < ServerCount(); ++i)
        {
            const ServerRow& s = g_servers[i];
            const RECT r = ServerRect(i);
            const float a = g_serverAnim[i].hover;
            BlendRect(dc, r, RGB(40, 24, 56), 120);
            if (i == g_selected)
                BlendRect(dc, r, kPink, 90);
            if (a > 0.01f)
            {
                BlendGradient(dc, r, kPink, kPurple, static_cast<BYTE>(220 * a), static_cast<BYTE>(70 * a), 0.9f);
                Outline(dc, r, kWhite, static_cast<BYTE>(255 * a), 2);
            }
            SelectObject(dc, g_font.bold);
            ShadowText(dc, s.name, RECT{ cName, r.top, cPlayers - 10, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            SelectObject(dc, g_font.normal);
            ShadowText(dc, std::to_wstring(s.players) + L" / " + std::to_wstring(s.maxPlayers), RECT{ cPlayers, r.top, cPing, r.bottom },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            const int ping = s.ping.load();
            ShadowText(dc, ping == -2 ? L"..." : (ping < 0 ? L"\x2014" : std::to_wstring(ping) + L" ms"), RECT{ cPing, r.top, cMode, r.bottom },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            ShadowText(dc, s.mode, RECT{ cMode, r.top, r.right - 6, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        if (g_servers.empty())
        {
            SelectObject(dc, g_font.normal);
            ShadowText(dc, T(L"No server in servers.json.", L"Aucun serveur dans servers.json."), ServerRect(0), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        // Under the list: what VI-MP is for now.
        {
            const int top = ServerRect(std::max(1, ServerCount())).top + 20;
            RECT note{ g_serverList.left + 24, top, g_serverList.right - 24, g_serverList.bottom - 20 };
            BlendRect(dc, RECT{ note.left, note.top, note.left + 4, note.top + 110 }, kPink, 255);
            note.left += 18;
            SelectObject(dc, g_font.big);
            ShadowText(dc, T(L"VI-MP is in development", L"VI-MP est en développement"), RECT{ note.left, note.top, note.right, note.top + 30 },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, g_font.normal);
            RECT body{ note.left, note.top + 38, note.right, note.bottom };
            SetTextColor(dc, RGB(238, 230, 245));
            DrawTextW(dc, T(L"Join and Host already start the game. Playing together (other players in your world) is not there yet: it will come with the next updates.",
                            L"Rejoindre et Héberger lancent déjà le jeu. Jouer ensemble (voir les autres joueurs dans ton monde) n'est pas encore là : ça arrivera avec les prochaines mises à jour."),
                      -1, &body, DT_LEFT | DT_WORDBREAK);
        }
        // Side: player, direct connect, buttons.
        BlendRect(dc, g_side, RGB(16, 8, 24), 130);
        SelectObject(dc, g_font.tiny);
        ShadowText(dc, T(L"PLAYER", L"JOUEUR"), RECT{ g_side.left + 22, g_side.top + 14, g_side.right, g_side.top + 34 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(255, 120, 190));
        SelectObject(dc, g_font.big);
        ShadowText(dc, g_playerName, RECT{ g_side.left + 22, g_side.top + 34, g_side.right - 20, g_side.top + 68 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, g_font.tiny);
        ShadowText(dc, T(L"DIRECT CONNECT", L"CONNEXION DIRECTE"), RECT{ g_side.left + 22, g_addressBox.top - 24, g_side.right, g_addressBox.top - 4 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(255, 120, 190));
        const bool addrFocus = g_mpFocus == ServerCount();
        BlendRect(dc, g_addressBox, kWhite, static_cast<BYTE>(addrFocus ? 70 : 40));
        Outline(dc, g_addressBox, kWhite, static_cast<BYTE>(addrFocus ? 230 : 90), addrFocus ? 2 : 1);
        std::wstring addr = g_address.empty() && !addrFocus ? T(L"host:port", L"hôte:port") : g_address;
        if (addrFocus && (GetTickCount64() / 500) % 2 == 0)
            addr += L"|";
        SelectObject(dc, g_font.normal);
        ShadowText(dc, addr, RECT{ g_addressBox.left + 12, g_addressBox.top, g_addressBox.right - 8, g_addressBox.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                   g_address.empty() && !addrFocus ? RGB(190, 175, 205) : kWhite);
        for (int b = 0; b < 5; ++b)
        {
            const Anim& a = g_buttonAnim[b];
            const int grow = static_cast<int>(a.hover * 3.0f - a.press * 3.0f);
            const RECT r{ g_buttons[b].left - grow, g_buttons[b].top - grow, g_buttons[b].right + grow, g_buttons[b].bottom + grow };
            if (b == 0)
                BlendGradient(dc, r, kPink, kPurple, static_cast<BYTE>(200 + 55 * a.hover), static_cast<BYTE>(150 + 60 * a.hover));
            else
            {
                BlendRect(dc, r, RGB(40, 24, 56), 170);
                if (a.hover > 0.01f)
                    BlendGradient(dc, r, kPink, kPurple, static_cast<BYTE>(200 * a.hover), static_cast<BYTE>(60 * a.hover), 0.9f);
            }
            if (a.press > 0.01f)
                BlendRect(dc, r, RGB(0, 0, 0), static_cast<BYTE>(80 * a.press));
            if (a.hover > 0.01f)
                Outline(dc, r, kWhite, static_cast<BYTE>(255 * a.hover), 3);
            SelectObject(dc, b == 0 ? g_font.play : g_font.bold);
            ShadowText(dc, ButtonText(b), r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // --- Layout ---------------------------------------------------------------------------
    void Layout(const RECT& c)
    {
        // Menu: one big tile on the left, three on the right.
        g_tiles[0] = { 40, 130, 650, 585 };
        const int top = 130, gap = 18, h = (585 - top - 2 * gap) / 3;
        for (int i = 1; i < 4; ++i)
            g_tiles[i] = { 690, top + (i - 1) * (h + gap), c.right - 40, top + (i - 1) * (h + gap) + h };
        // Settings.
        g_list = { 40, 130, 700, 130 + ((585 - 130) / kRowH) * kRowH };
        g_track = { g_list.right + 8, g_list.top, g_list.right + 14, g_list.bottom };
        g_info = { g_track.right + 26, 130, c.right - 40, g_list.bottom };
        g_updatesPanel = { 40, 130, c.right - 40, 585 };
        // VI-MP.
        g_serverList = { 40, 130, 790, 585 };
        g_side = { 820, 130, c.right - 40, 585 };
        g_addressBox = { g_side.left + 22, g_side.top + 112, g_side.right - 22, g_side.top + 150 };
        const int by = g_addressBox.bottom + 26;
        g_buttons[0] = { g_side.left + 22, by, g_side.right - 22, by + 70 };
        for (int b = 1; b < 5; ++b)
            g_buttons[b] = { g_side.left + 22, by + 82 + (b - 1) * 46, g_side.right - 22, by + 82 + (b - 1) * 46 + 38 };
        // VI-MP lobby: the chat on the left (its input at the bottom), players and buttons on the right.
        g_chatBox = { g_serverList.left + 18, g_serverList.bottom - 56, g_serverList.right - 18, g_serverList.bottom - 18 };
        g_lobbyButtons[0] = { g_side.left + 22, g_side.bottom - 150, g_side.right - 22, g_side.bottom - 80 };
        g_lobbyButtons[1] = { g_side.left + 22, g_side.bottom - 66, g_side.right - 22, g_side.bottom - 22 };
    }

    // VI-MP lobby: the server's name and message, the chat, the players, Play and Leave.
    void PaintLobby(HDC dc)
    {
        BlendRect(dc, g_serverList, RGB(16, 8, 24), 150);
        SelectObject(dc, g_font.big);
        ShadowText(dc, g_lobbyName, RECT{ g_serverList.left + 24, g_serverList.top + 14, g_serverList.right - 24, g_serverList.top + 46 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kPink);
        SelectObject(dc, g_font.normal);
        ShadowText(dc, g_lobbyMotd, RECT{ g_serverList.left + 24, g_serverList.top + 46, g_serverList.right - 24, g_serverList.top + 72 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, RGB(220, 205, 235));
        // Chat lines, newest at the bottom.
        int y = g_chatBox.top - 12;
        for (auto it = g_chat.rbegin(); it != g_chat.rend() && y - 24 > g_serverList.top + 84; ++it, y -= 26)
            ShadowText(dc, *it, RECT{ g_serverList.left + 24, y - 24, g_serverList.right - 24, y }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        BlendRect(dc, g_chatBox, kWhite, 50);
        Outline(dc, g_chatBox, kWhite, 200, 1);
        std::wstring input = g_chatInput.empty() ? std::wstring(T(L"Type a message, Enter to send", L"Écris un message, Entrée pour envoyer")) : g_chatInput;
        if ((GetTickCount64() / 500) % 2 == 0)
            input += g_chatInput.empty() ? L"" : L"|";
        ShadowText(dc, input, RECT{ g_chatBox.left + 12, g_chatBox.top, g_chatBox.right - 8, g_chatBox.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                   g_chatInput.empty() ? RGB(190, 175, 205) : kWhite);
        // Players and buttons.
        BlendRect(dc, g_side, RGB(16, 8, 24), 150);
        SelectObject(dc, g_font.tiny);
        ShadowText(dc, std::wstring(T(L"PLAYERS", L"JOUEURS")) + L"  " + std::to_wstring(g_lobbyPlayers.size()),
                   RECT{ g_side.left + 22, g_side.top + 14, g_side.right, g_side.top + 34 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(255, 120, 190));
        SelectObject(dc, g_font.bold);
        int py = g_side.top + 42;
        for (const std::wstring& p : g_lobbyPlayers)
        {
            if (py + 30 > g_lobbyButtons[0].top - 10)
                break;
            ShadowText(dc, (p == g_playerName ? L"\x25B8 " : L"  ") + p, RECT{ g_side.left + 22, py, g_side.right - 20, py + 28 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            py += 30;
        }
        if (!g_discordName.empty())
        {
            SelectObject(dc, g_font.tiny);
            ShadowText(dc, L"Discord : " + g_discordName, RECT{ g_side.left + 22, g_lobbyButtons[0].top - 30, g_side.right - 20, g_lobbyButtons[0].top - 8 },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, RGB(200, 180, 215));
        }
        const wchar_t* labels[2] = { T(L"PLAY", L"JOUER"), T(L"LEAVE", L"QUITTER") };
        for (int b = 0; b < 2; ++b)
        {
            const Anim& a = g_lobbyAnim[b];
            const int grow = static_cast<int>(a.hover * 3.0f - a.press * 3.0f);
            const RECT r{ g_lobbyButtons[b].left - grow, g_lobbyButtons[b].top - grow, g_lobbyButtons[b].right + grow, g_lobbyButtons[b].bottom + grow };
            if (b == 0)
                BlendGradient(dc, r, kPink, kPurple, static_cast<BYTE>(200 + 55 * a.hover), static_cast<BYTE>(150 + 60 * a.hover));
            else
                BlendRect(dc, r, RGB(40, 24, 56), 170);
            if (a.hover > 0.01f)
                Outline(dc, r, kWhite, static_cast<BYTE>(255 * a.hover), 3);
            SelectObject(dc, b == 0 ? g_font.play : g_font.bold);
            ShadowText(dc, labels[b], r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    void AfterLaunch(HWND hwnd);

    void LobbyButton(HWND hwnd, int b)
    {
        if (b == 0)
        {
            AllowSetForegroundWindow(ASFW_ANY);
            if (Launch())
                AfterLaunch(hwnd);   // VI-MP stays (hidden) with the connection while the game runs
        }
        else
        {
            NetLeave();
            g_screen = Screen::Browser;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void Paint(HWND hwnd)
    {
        PAINTSTRUCT ps;
        HDC target = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC dc = CreateCompatibleDC(target);
        HBITMAP frame = CreateCompatibleBitmap(target, client.right, client.bottom);
        HGDIOBJ oldFrame = SelectObject(dc, frame);
        DrawBackground(dc, client);
        SetBkMode(dc, TRANSPARENT);
        DrawTitle(dc, IsMp() ? L"VI-MP" : L"VI", client.right / 2, 6);
        if (IsMp())
        {
            // "IN DEVELOPMENT" right of the title.
            const int titleW = TextWidth(dc, g_font.title, L"VI-MP");
            const int badgeW = TextWidth(dc, g_font.tiny, T(L"IN DEVELOPMENT", L"EN DÉVELOPPEMENT")) + 24;
            DrawDevBadge(dc, client.right / 2 + titleW / 2 + 18 + badgeW, 52);
        }
        switch (g_screen)
        {
        case Screen::Menu:
            PaintMenu(dc);
            DrawUpdateBanner(dc, client);
            DrawHints(dc, client, T(L"Select", L"Choisir"), T(L"Quit", L"Quitter"));
            break;
        case Screen::Settings:
            PaintSettings(dc, client);
            DrawHints(dc, client, nullptr, T(L"Back", L"Retour"));
            break;
        case Screen::Updates:
            PaintUpdates(dc);
            DrawHints(dc, client, nullptr, T(L"Back", L"Retour"));
            break;
        case Screen::Browser:
            PaintBrowser(dc);
            DrawHints(dc, client, T(L"Select", L"Choisir"), T(L"Back", L"Retour"));
            break;
        case Screen::Lobby:
            PaintLobby(dc);
            DrawHints(dc, client, T(L"Send", L"Envoyer"), T(L"Leave", L"Quitter"));
            break;
        }
        BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldFrame);
        DeleteObject(frame);
        DeleteDC(dc);
        EndPaint(hwnd, &ps);
    }

    // --- Actions ---------------------------------------------------------------------------
    bool StartSibling(const wchar_t* exe)
    {
        const fs::path path = ExeDirectory() / exe;
        if (!fs::exists(path))
            return false;
        std::wstring cmd = L"\"" + path.wstring() + L"\"";
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, ExeDirectory().c_str(), &si, &pi))
            return false;
        AllowSetForegroundWindow(pi.dwProcessId);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }

    // After a launch: VI-SP shows its own loading screen in the game's window, so the launcher
    // just goes (VI-MP stays, hidden, for the multiplayer layer, until the game ends). An older
    // runner (IVGame / larp) still gets the launcher's full-screen cover.
    void AfterLaunch(HWND hwnd)
    {
        ShowWindow(hwnd, SW_HIDE);
        if (_wcsicmp(RunnerPath().filename().c_str(), L"VI-SP.exe") != 0)
        {
            ShowSplash();
            return;
        }
        // The loading screen's music, played here (hidden) while VI-SP compiles its shaders:
        // VI-SP sets the event "Local\VI-SP.MusicStop" when its intro starts or its loading
        // screen goes; the music then fades out. Solo: the launcher ends after that.
        static HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, L"Local\\VI-SP.MusicStop");
        if (stop)
            ResetEvent(stop);
        const bool mp = IsMp();
        if (HANDLE t = CreateThread(nullptr, 0, [](LPVOID mpFlag) -> DWORD
            {
                const fs::path music = ExtractMusic();
                const bool playing = !music.empty() &&
                    mciSendStringW((L"open \"" + music.wstring() + L"\" type mpegvideo alias vimusic").c_str(), nullptr, 0, nullptr) == 0;
                if (playing)
                {
                    mciSendStringW(L"setaudio vimusic volume to 50", nullptr, 0, nullptr);
                    mciSendStringW(L"play vimusic repeat", nullptr, 0, nullptr);
                    HANDLE waits[2]{};
                    DWORD n = 0;
                    for (HANDLE h : { stop, g_runner })
                        if (h)
                            waits[n++] = h;
                    if (n)
                        WaitForMultipleObjects(n, waits, FALSE, 60 * 60 * 1000);
                    for (int v = 50; v > 0; v -= 5)
                    {
                        mciSendStringW((L"setaudio vimusic volume to " + std::to_wstring(v)).c_str(), nullptr, 0, nullptr);
                        Sleep(100);
                    }
                    mciSendStringW(L"close vimusic", nullptr, 0, nullptr);
                }
                if (!mpFlag && g_benchName.empty())
                    PostMessageW(g_main, kGameEnded, 0, 0);   // solo: the launcher's work is done
                return 0;
            }, mp ? reinterpret_cast<LPVOID>(1) : nullptr, 0, nullptr))
            CloseHandle(t);
        else if (!mp)
            DestroyWindow(hwnd);
        if (!g_benchName.empty() && g_runner)
        {
            // Benchmark: the results once the game has closed.
            CreateThread(nullptr, 0, [](LPVOID) -> DWORD
            {
                WaitForSingleObject(g_runner, INFINITE);
                PostMessageW(g_main, kBenchDone, 0, 0);
                return 0;
            }, nullptr, 0, nullptr);
        }
        if (mp && g_runner)
        {
            CreateThread(nullptr, 0, [](LPVOID) -> DWORD
            {
                WaitForSingleObject(g_runner, INFINITE);
                PostMessageW(g_main, kGameEnded, 0, 0);
                return 0;
            }, nullptr, 0, nullptr);
        }
    }

    void Play(HWND hwnd)
    {
        if (g_iniDirty)
            SaveSettingsIni();
        AllowSetForegroundWindow(ASFW_ANY);
        if (Launch())
        {
            AfterLaunch(hwnd);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Settings > Benchmark: explained first, then the game with VI-SP's measure on.
    void StartBenchmark(HWND hwnd)
    {
        const wchar_t* about = T(
            L"The benchmark launches the game.\n\n"
            L"1. Wait for the loading screen and the intro: nothing is measured there.\n"
            L"2. Play normally (drive, walk around the city) for 4 minutes: the measure starts by itself once you are in the game world.\n"
            L"3. The game closes by itself at the end, and the results are shown: average, minimum and maximum FPS, 1% and 0.1% low, frame time (ms), stutters, GPU, VRAM, CPU and RAM use, your settings and your PC.\n\n"
            L"The results are saved in Content\\data\\benchmark (text and frame times in CSV). Closing the game earlier cancels the benchmark.\n\nStart?",
            L"Le benchmark lance le jeu.\n\n"
            L"1. Attends l'écran de chargement et l'intro : rien n'est mesuré pendant ce temps.\n"
            L"2. Joue normalement (roule, balade-toi en ville) pendant 4 minutes : la mesure démarre toute seule une fois dans le monde du jeu.\n"
            L"3. Le jeu se ferme tout seul à la fin et les résultats s'affichent : FPS moyens, minimum et maximum, 1 % et 0,1 % low, temps par image (ms), saccades, utilisation GPU, VRAM, CPU et RAM, tes réglages et ton PC.\n\n"
            L"Les résultats sont enregistrés dans Content\\data\\benchmark (texte et temps par image en CSV). Fermer le jeu avant annule le benchmark.\n\nLancer ?");
        if (MessageBoxW(hwnd, about, L"VI-SP Benchmark", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
            return;
        g_benchName = L"benchmark-" + BenchNow(true);
        if (g_iniDirty)
            SaveSettingsIni();
        AllowSetForegroundWindow(ASFW_ANY);
        if (Launch())
            AfterLaunch(hwnd);
        else
            g_benchName.clear();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void ShowScreen(HWND hwnd, Screen s)
    {
        g_screen = s;
        g_status.clear();
        if (s == Screen::Settings)
        {
            LoadSettingsIni();
            BuildRows();
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void ActivateTile(HWND hwnd, int i)
    {
        switch (i)
        {
        case 0: Play(hwnd); break;
        case 1: ShellExecuteW(hwnd, L"open", kDiscordUrl, nullptr, nullptr, SW_SHOWNORMAL); break;   // the community: news and updates
        case 2:
            if (StartSibling(L"VI-MP.exe"))
                DestroyWindow(hwnd);
            else
                g_status = T(L"VI-MP.exe not found next to VI Launcher.exe.", L"VI-MP.exe introuvable à côté de VI Launcher.exe.");
            break;
        default: ShowScreen(hwnd, Screen::Settings); break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void MpButton(HWND hwnd, int b)
    {
        switch (b)
        {
        case 0:   // Join: the server, then its lobby (players, chat); the game from the lobby's Play
            if (g_address.empty())
                g_status = T(L"Choose a server or type an address.", L"Choisis un serveur ou tape une adresse.");
            else if (g_net == INVALID_SOCKET)
            {
                g_netStatus = T(L"Connecting...", L"Connexion...");
                g_status = g_netStatus;
                NetConnect(g_address);
            }
            break;
        case 1:   // Host: our dedicated server on this PC, then join it
        {
            const fs::path server = ExeDirectory() / L"Server" / L"Launch Server.exe";
            if (!fs::exists(server))
            {
                g_status = T(L"Server\\Launch Server.exe not found next to VI-MP.exe.", L"Server\\Launch Server.exe introuvable à côté de VI-MP.exe.");
                break;
            }
            if (!g_serverProc)
            {
                // Hidden, no setup questions: server.cfg is written with defaults the first time.
                std::wstring cmd = L"\"" + server.wstring() + L"\" --no-setup";
                STARTUPINFOW si{ sizeof(si) };
                PROCESS_INFORMATION pi{};
                if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, server.parent_path().c_str(), &si, &pi))
                {
                    CloseHandle(pi.hThread);
                    g_serverProc = pi.hProcess;
                    Sleep(600);   // the server listens
                }
            }
            g_address = L"127.0.0.1:" + std::to_wstring(kDefaultPort);
            g_netStatus = T(L"Starting your server...", L"Démarrage de ton serveur...");
            g_status = g_netStatus;
            NetConnect(g_address);
            break;
        }
        case 2:
            RefreshPings();
            break;
        case 3:
            ShowScreen(hwnd, Screen::Settings);
            break;
        default:
            NetLeave();
            StartSibling(L"VI Launcher.exe");
            DestroyWindow(hwnd);
            break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // A line from the server.
    void OnNetLine(HWND hwnd, const std::wstring& line)
    {
        const std::vector<std::wstring> f = Fields(line);
        const std::wstring& cmd = f[0];
        if (cmd == L"NEEDAUTH" && f.size() >= 3)
            DiscordLogin(f[1], f[2]);
        else if (cmd == L"LOGINCODE" && f.size() >= 2)
            NetSend(L"AUTH\t" + f[1]);
        else if (cmd == L"LOGINFAILED")
        {
            g_status = T(L"Discord sign-in cancelled.", L"Connexion Discord annulée.");
            NetLeave();
        }
        else if (cmd == L"AUTHOK" && f.size() >= 2)
            g_discordName = f[1];
        else if (cmd == L"AUTHFAIL" || cmd == L"KICK")
            g_status = f.size() >= 2 ? f[1] : cmd;
        else if (cmd == L"WELCOME")
        {
            g_lobbyName = f.size() >= 2 ? f[1] : L"";
            g_lobbyMotd = f.size() >= 3 ? f[2] : L"";
            g_chat.clear();
            g_status.clear();
            g_screen = Screen::Lobby;
        }
        else if (cmd == L"PLAYERS")
            g_lobbyPlayers.assign(f.begin() + 1, f.end());
        else if (cmd == L"CHAT" && f.size() >= 3)
            AddChat(f[1] == L"*" ? L"\x2022 " + f[2] : f[1] + L" : " + f[2]);
        else if (cmd == L"FAILED")
            g_status = T(L"Could not reach the server.", L"Impossible de joindre le serveur.");
        else if (cmd == L"CLOSED")
        {
            if (g_screen == Screen::Lobby)
                g_screen = Screen::Browser;
            if (g_status.empty())
                g_status = T(L"Disconnected from the server.", L"Déconnecté du serveur.");
            g_lobbyPlayers.clear();
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }


    void OnAct(HWND hwnd, Act act)
    {
        if (act == Act::None)
            return;
        switch (g_screen)
        {
        case Screen::Menu:
            if (act == Act::Left && g_tileFocus != 0)
                g_tileFocus = 0;
            else if (act == Act::Right && g_tileFocus == 0)
                g_tileFocus = g_rightFocus;
            else if ((act == Act::Up || act == Act::Down) && g_tileFocus != 0)
                g_tileFocus = g_rightFocus = std::clamp(g_tileFocus + (act == Act::Up ? -1 : 1), 1, 3);
            else if (act == Act::Ok)
                ActivateTile(hwnd, g_tileFocus);
            else if (act == Act::Back)
                DestroyWindow(hwnd);
            break;
        case Screen::Settings:
            if (act == Act::Up || act == Act::Down)
                MoveRowFocus(act == Act::Up ? -1 : 1);
            else if ((act == Act::Left || act == Act::Right) && RowHasValue(g_rows[g_rowFocus]))
                ChangeRow(hwnd, g_rows[g_rowFocus], act == Act::Left ? -1 : 1);
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::Back)
                act = Act::Back;
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::Bench)
                StartBenchmark(hwnd);
            else if (act == Act::Ok && RowHasValue(g_rows[g_rowFocus]))
                ChangeRow(hwnd, g_rows[g_rowFocus], 1);
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::Name)
                MoveRowFocus(1);
            if (act == Act::Back)
            {
                if (g_iniDirty)
                    SaveSettingsIni();
                g_screen = IsMp() ? Screen::Browser : Screen::Menu;
                g_tileFocus = 3;
            }
            break;
        case Screen::Updates:
            if (act == Act::Back || act == Act::Ok)
            {
                g_screen = Screen::Menu;
                g_tileFocus = 1;
            }
            break;
        case Screen::Browser:
        {
            const int n = ServerCount(), total = n + 6;   // servers, address, 5 buttons
            if (act == Act::Up || act == Act::Down)
                g_mpFocus = (g_mpFocus + (act == Act::Up ? total - 1 : 1)) % total;
            else if (act == Act::Ok)
            {
                if (g_mpFocus < n)
                {
                    g_selected = g_mpFocus;
                    g_address = g_servers[g_mpFocus].address;
                    g_mpFocus = n + 1;   // to Join
                }
                else if (g_mpFocus == n)
                    g_mpFocus = n + 1;
                else
                    MpButton(hwnd, g_mpFocus - n - 1);
            }
            else if (act == Act::Back)
                MpButton(hwnd, 4);
            break;
        }
        case Screen::Lobby:
            if (act == Act::Up || act == Act::Down)
                g_lobbyFocus = 1 - g_lobbyFocus;
            else if (act == Act::Ok && !g_chatInput.empty())
            {
                NetSend(L"CHAT	" + g_chatInput);
                g_chatInput.clear();
            }
            else if (act == Act::Ok)
                LobbyButton(hwnd, g_lobbyFocus);
            else if (act == Act::Back)
                LobbyButton(hwnd, 1);
            break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Mouse: what is under the point, as a focus.
    void HoverAt(POINT pt)
    {
        switch (g_screen)
        {
        case Screen::Menu:
            for (int i = 0; i < 4; ++i)
                if (PtInRect(&g_tiles[i], pt))
                {
                    g_tileFocus = i;
                    if (i)
                        g_rightFocus = i;
                }
            break;
        case Screen::Settings:
            if (const int i = RowAt(pt); i >= 0)
                g_rowFocus = i;
            break;
        case Screen::Browser:
        {
            const int n = ServerCount();
            for (int i = 0; i < n; ++i)
            {
                const RECT r = ServerRect(i);
                if (PtInRect(&r, pt))
                    g_mpFocus = i;
            }
            if (PtInRect(&g_addressBox, pt))
                g_mpFocus = n;
            for (int b = 0; b < 5; ++b)
                if (PtInRect(&g_buttons[b], pt))
                    g_mpFocus = n + 1 + b;
            break;
        }
        case Screen::Lobby:
            for (int b = 0; b < 2; ++b)
                if (PtInRect(&g_lobbyButtons[b], pt))
                    g_lobbyFocus = b;
            break;
        default:
            break;
        }
    }

    bool OverSomething(POINT pt)
    {
        if (PtInRect(&g_hint[0], pt) || PtInRect(&g_hint[1], pt) || (g_screen == Screen::Menu && (PtInRect(&g_updateButton[0], pt) || PtInRect(&g_updateButton[1], pt))))
            return true;
        switch (g_screen)
        {
        case Screen::Menu:
            for (const RECT& r : g_tiles)
                if (PtInRect(&r, pt))
                    return true;
            return false;
        case Screen::Settings:
            return RowAt(pt) >= 0 || PtInRect(&g_track, pt);
        case Screen::Browser:
        {
            for (int i = 0; i < ServerCount(); ++i)
            {
                const RECT r = ServerRect(i);
                if (PtInRect(&r, pt))
                    return true;
            }
            for (const RECT& r : g_buttons)
                if (PtInRect(&r, pt))
                    return true;
            return false;
        }
        case Screen::Lobby:
            return PtInRect(&g_lobbyButtons[0], pt) || PtInRect(&g_lobbyButtons[1], pt);
        default:
            return false;
        }
    }

    void ScrollTo(int y)
    {
        const RECT thumb = ThumbRect();
        const int span = (g_track.bottom - g_track.top) - (thumb.bottom - thumb.top);
        if (span > 0)
            g_scroll = std::clamp(static_cast<int>((y - g_track.top - (thumb.bottom - thumb.top) / 2) * MaxScroll() / span), 0, MaxScroll());
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_CREATE:
        {
            g_main = hwnd;
            RECT c;
            GetClientRect(hwnd, &c);
            Layout(c);
            SetTimer(hwnd, kAnimTimer, 16, nullptr);
            if (!IsMp())
            {
                if (HANDLE t = CreateThread(nullptr, 0, CheckUpdate, nullptr, 0, nullptr))
                    CloseHandle(t);
            }
            return 0;
        }
        case WM_SETCURSOR:
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (LOWORD(lp) == HTCLIENT && OverSomething(pt))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        }
        case WM_MOUSEMOVE:
        {
            const POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            g_mouse = pt;
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            if (g_dragThumb)
                ScrollTo(pt.y);
            else
                HoverAt(pt);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (g_screen == Screen::Settings)
            {
                g_scroll = std::clamp(g_scroll - GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * 3, 0, MaxScroll());
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN:
        {
            const POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            SetCapture(hwnd);
            if (g_screen == Screen::Settings && PtInRect(&g_track, pt))
            {
                g_dragThumb = true;
                ScrollTo(pt.y);
                return 0;
            }
            HoverAt(pt);
            if (g_screen == Screen::Menu)
                for (int i = 0; i < 4; ++i)
                    g_tileAnim[i].down = PtInRect(&g_tiles[i], pt) != 0;
            if (g_screen == Screen::Browser)
                for (int b = 0; b < 5; ++b)
                    g_buttonAnim[b].down = PtInRect(&g_buttons[b], pt) != 0;
            if (g_screen == Screen::Lobby)
                for (int b = 0; b < 2; ++b)
                    g_lobbyAnim[b].down = PtInRect(&g_lobbyButtons[b], pt) != 0;
            return 0;
        }
        case WM_LBUTTONUP:
        {
            const POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            ReleaseCapture();
            if (g_dragThumb)
            {
                g_dragThumb = false;
                return 0;
            }
            // The update banner: the Discord, where updates are published.
            if (g_screen == Screen::Menu && (PtInRect(&g_updateButton[0], pt) || PtInRect(&g_updateButton[1], pt)))
            {
                ShellExecuteW(hwnd, L"open", PtInRect(&g_updateButton[0], pt) ? kUpdateChannelUrl : kDiscordUrl, nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            // The hint pills: Back / Select.
            if (PtInRect(&g_hint[0], pt) || PtInRect(&g_hint[1], pt))
            {
                for (Anim& a : g_tileAnim)
                    a.down = false;
                for (Anim& a : g_buttonAnim)
                    a.down = false;
                OnAct(hwnd, PtInRect(&g_hint[0], pt) ? Act::Back : Act::Ok);
                return 0;
            }
            switch (g_screen)
            {
            case Screen::Menu:
                for (int i = 0; i < 4; ++i)
                    if (g_tileAnim[i].down)
                    {
                        g_tileAnim[i].down = false;
                        if (PtInRect(&g_tiles[i], pt))
                            ActivateTile(hwnd, i);
                    }
                break;
            case Screen::Settings:
                if (const int i = RowAt(pt); i >= 0)
                {
                    g_rowFocus = i;
                    const Row& row = g_rows[i];
                    const RECT v = ValueRect(RowRect(i));
                    if (row.kind == RowKind::Back)
                        OnAct(hwnd, Act::Back);
                    else if (row.kind == RowKind::Bench)
                        StartBenchmark(hwnd);
                    else if (RowHasValue(row))
                        ChangeRow(hwnd, row, PtInRect(&v, pt) && pt.x < (v.left + v.right) / 2 ? -1 : 1);
                }
                break;
            case Screen::Updates:
                OnAct(hwnd, Act::Back);
                break;
            case Screen::Browser:
            {
                const int n = ServerCount();
                for (int i = 0; i < n; ++i)
                {
                    const RECT r = ServerRect(i);
                    if (PtInRect(&r, pt))
                    {
                        g_selected = i;
                        g_address = g_servers[i].address;
                    }
                }
                for (int b = 0; b < 5; ++b)
                    if (g_buttonAnim[b].down)
                    {
                        g_buttonAnim[b].down = false;
                        if (PtInRect(&g_buttons[b], pt))
                            MpButton(hwnd, b);
                    }
                break;
            }
            case Screen::Lobby:
                for (int b = 0; b < 2; ++b)
                    if (g_lobbyAnim[b].down)
                    {
                        g_lobbyAnim[b].down = false;
                        if (PtInRect(&g_lobbyButtons[b], pt))
                            LobbyButton(hwnd, b);
                    }
                break;
            default:
                break;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_RBUTTONUP:   // right click: back (not on the main menu, where back quits)
            if (g_screen != Screen::Menu)
                OnAct(hwnd, Act::Back);
            return 0;
        case WM_XBUTTONUP:   // the mouse's back button
            if (GET_XBUTTON_WPARAM(wp) == XBUTTON1 && g_screen != Screen::Menu)
                OnAct(hwnd, Act::Back);
            return TRUE;
        case WM_MOUSELEAVE:
            g_mouse = { -1, -1 };
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_TAB)
                wp = (GetKeyState(VK_SHIFT) & 0x8000) ? VK_UP : VK_DOWN;
            OnAct(hwnd, KeyAct(wp));
            return 0;
        case WM_CHAR:
        {
            const wchar_t ch = static_cast<wchar_t>(wp);
            std::wstring* field = nullptr;
            if (g_screen == Screen::Settings && g_rows[g_rowFocus].kind == RowKind::Name)
                field = &g_playerName;
            else if (g_screen == Screen::Browser && g_mpFocus == ServerCount())
                field = &g_address;
            else if (g_screen == Screen::Lobby)
            {
                // The chat line: any printable character (Enter sends, from WM_KEYDOWN).
                if (ch == 8 && !g_chatInput.empty())
                    g_chatInput.pop_back();
                else if (ch >= 32 && g_chatInput.size() < 200)
                    g_chatInput += ch;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (!field)
                return 0;
            if (ch == 8)
            {
                if (!field->empty())
                    field->pop_back();
            }
            else if (field == &g_playerName && field->size() < 16 && (iswalnum(ch) || ch == L'_' || ch == L'-'))
                *field += ch;
            else if (field == &g_address && field->size() < 64 && ch > 32 && ch < 127)
                *field += ch;
            if (field == &g_playerName && !g_playerName.empty())
                WritePrefs();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kNetLine:
        {
            auto* line = reinterpret_cast<std::wstring*>(lp);
            OnNetLine(hwnd, *line);
            delete line;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kPingDone:
            if (wp < g_servers.size())
                g_servers[wp].ping = static_cast<int>(lp);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case kUpdateFound:
        {
            auto* v = reinterpret_cast<std::wstring*>(lp);
            g_newVersion = *v;
            delete v;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kBenchDone:
            LayerLog(L"benchmark: game ended");
            ShowBenchResults(hwnd);
            DestroyWindow(hwnd);
            return 0;
        case kGameEnded:
            LayerLog(L"game ended");
            if (g_listen != INVALID_SOCKET)
                closesocket(g_listen);
            DestroyWindow(hwnd);
            return 0;
        case WM_TIMER:
            if (wp == kAnimTimer)
            {
                if (IsWindowVisible(hwnd))
                {
                    OnAct(hwnd, PollPad());
                    static std::uint64_t lastDetect = 0;
                    if (GetTickCount64() - lastDetect > 2000)
                    {
                        lastDetect = GetTickCount64();
                        const Pad p = DetectPad();
                        if (p != g_pad)
                        {
                            g_pad = p;
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                    }
                }
                bool moved = false;
                for (int i = 0; i < 4; ++i)
                {
                    g_tileAnim[i].hot = g_screen == Screen::Menu && g_tileFocus == i;
                    moved = StepAnim(g_tileAnim[i], 0.016f) || moved;
                }
                for (std::size_t i = 0; i < g_rowAnim.size(); ++i)
                {
                    g_rowAnim[i].hot = g_screen == Screen::Settings && g_rowFocus == static_cast<int>(i);
                    moved = StepAnim(g_rowAnim[i], 0.016f) || moved;
                }
                for (int i = 0; i < kMaxServers; ++i)
                {
                    g_serverAnim[i].hot = g_screen == Screen::Browser && g_mpFocus == i && i < ServerCount();
                    moved = StepAnim(g_serverAnim[i], 0.016f) || moved;
                }
                for (int b = 0; b < 5; ++b)
                {
                    g_buttonAnim[b].hot = g_screen == Screen::Browser && g_mpFocus == ServerCount() + 1 + b;
                    moved = StepAnim(g_buttonAnim[b], 0.016f) || moved;
                }
                for (int b = 0; b < 2; ++b)
                {
                    g_lobbyAnim[b].hot = g_screen == Screen::Lobby && g_lobbyFocus == b;
                    moved = StepAnim(g_lobbyAnim[b], 0.016f) || moved;
                }
                const bool typing = (g_screen == Screen::Settings && !g_rows.empty() && g_rows[g_rowFocus].kind == RowKind::Name) ||
                                    (g_screen == Screen::Browser && g_mpFocus == ServerCount()) || g_screen == Screen::Lobby;
                static std::uint64_t lastBlink = 0;
                if (typing && GetTickCount64() / 500 != lastBlink)
                {
                    lastBlink = GetTickCount64() / 500;
                    moved = true;
                }
                if (moved)
                    InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == kSaveTimer)
            {
                KillTimer(hwnd, kSaveTimer);
                if (g_iniDirty)
                    g_status = SaveSettingsIni() ? T(L"Saved automatically.", L"Enregistré automatiquement.")
                                                 : T(L"Could not save settings.ini.", L"Impossible d'enregistrer settings.ini.");
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_PAINT:
            Paint(hwnd);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            if (g_iniDirty)
                SaveSettingsIni();
            if (!g_splash.hwnd || !IsWindow(g_splash.hwnd))
                PostQuitMessage(0);
            return 0;
        default:
            break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show)
{
    // One instance: a second start brings the first one's window forward.
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (HWND other = FindWindowW(kClassName, nullptr); other && IsWindowVisible(other))
        {
            if (IsIconic(other))
                ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    g_content = ExeDirectory() / L"Content";
    ReadPrefs();
    ReadOptions();
    WriteOptions();   // options.ini: the two lines, nothing else
    g_hasSave = HasSave();
    g_pad = DetectPad();
    g_background = LoadImageResource(4, 1920);
    g_loading = LoadImageResource(3, 2560);
    for (int i = 0; i < 4; ++i)
        g_tileImage[i] = LoadImageResource(10 + i, 1280);
    g_font.tiny = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.normal = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.bold = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.glyph = CreateFontW(-14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.big = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.tile = CreateFontW(-60, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift SemiBold Condensed");
    g_font.play = CreateFontW(-40, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift SemiBold Condensed");
    g_font.title = CreateFontW(-96, 0, 0, 0, FW_BLACK, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Bahnschrift Bold Condensed");
    if (IsMp())
        RefreshPings();

    const wchar_t* previewProgress = wcsstr(GetCommandLineW(), L"--preview-progress=");
    if (wcsstr(GetCommandLineW(), L"--preview-ready") || previewProgress)
    {
        ShowSplash(true);   // test: the "Play" cover alone (Enter / A / Cross closes it)
        if (previewProgress)
        {
            // test: the loading cover with its progress bar at a given share (0..1)
            g_splash.ready = false;
            g_splash.progress = g_splash.shownProgress = std::clamp(_wtof(previewProgress + 19), 0.0, 1.0);
        }
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return 0;
    }

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    const UINT dpi = GetDpiForSystem();
    RECT r{ 0, 0, MulDiv(kWidth, 96, 96), MulDiv(kHeight, 96, 96) };
    (void)dpi;
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    const int w = r.right - r.left, h = r.bottom - r.top;
    HWND hwnd = CreateWindowW(kClassName, kAppTitle, style, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h,
                              nullptr, nullptr, inst, nullptr);
    if (!hwnd)
        return 1;
    const wchar_t* cmd = GetCommandLineW();
    if (const wchar_t* t = wcsstr(cmd, L"--preview-update="))
        g_newVersion = std::wstring(t + 17).substr(0, std::wstring(t + 17).find(L' '));
    else if (wcsstr(cmd, L"--preview-update"))
        g_newVersion = L"v9.9.9";   // test: the update banner
    if (wcsstr(cmd, L"--screen settings"))
        ShowScreen(hwnd, Screen::Settings);
    else if (wcsstr(cmd, L"--screen updates"))
        ShowScreen(hwnd, Screen::Updates);
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (mutex)
        CloseHandle(mutex);
    WSACleanup();
    CoUninitialize();
    return 0;
}
