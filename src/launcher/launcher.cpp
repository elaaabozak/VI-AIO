// VI Launcher and VI-Browser, VI-MP's menus (the same source; VI-Browser.exe is built with VI_MP defined).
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
// VI-MP: the server browser (servers.json in Content\config). Join connects to a VI-MP server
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
#include <commdlg.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <winhttp.h>
#include <wincrypt.h>
#include "../../vi-mp/common/vimp_secure.h"   // VI-MP's encrypted connections (security review, finding 1)
#include <tlhelp32.h>
#include "../common/version.h"
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cwctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <deque>
#include <memory>
#if defined(VI_MP) && defined(VIMP_SOCIAL_SDK)
// Discord's Social SDK (assets\DiscordSocialSdk-*, see CMakeLists.txt): friends, Rich Presence, global chat.
#define DISCORDPP_IMPLEMENTATION
#include "discordpp.h"
#endif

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
    // The game's log in Content\logs: VI-SP.log for the solo game, VI-MP.log for VI-MP's.
    const wchar_t* RunLogName() { return IsMp() ? L"VI-MP.log" : L"VI-SP.log"; }

    constexpr int kWidth = 1200, kHeight = 675;
    // VI-MP: the menus are drawn at the screen's DPI scale (GDI's world transform, so text and
    // shapes stay sharp), the same size as the launcher's at that DPI, and laid out over the
    // whole window (full screen or a window): a bigger screen shows more, not bigger menus.
    bool g_full = false;
    bool Scaled() { return IsMp(); }
    struct View { float scale = 1; int x = 0, y = 0; };
    View ViewOf(HWND hwnd)
    {
        RECT c{};
        GetClientRect(hwnd, &c);
        if (!Scaled() || c.right <= 0 || c.bottom <= 0)
            return {};
        // The screen's scale, a little more on very big screens (1440p and up), so the menus
        // keep their proportions instead of looking lost.
        const float dpi = GetDpiForWindow(hwnd) / 96.0f * std::max(1.0f, c.bottom / (1200.0f * GetDpiForWindow(hwnd) / 96.0f));
        const float s = std::max(0.5f, std::min({ dpi, c.right / static_cast<float>(kWidth), c.bottom / static_cast<float>(kHeight) }));
        return { s, 0, 0 };
    }
    // The menus' layout area (the window in unscaled units).
    RECT LogicalRect(HWND hwnd)
    {
        RECT c{};
        GetClientRect(hwnd, &c);
        const View v = ViewOf(hwnd);
        if (!Scaled() || c.right <= 0 || c.bottom <= 0)
            return Scaled() ? RECT{ 0, 0, kWidth, kHeight } : c;
        return { 0, 0, std::max(kWidth, static_cast<int>(c.right / v.scale)), std::max(kHeight, static_cast<int>(c.bottom / v.scale)) };
    }
    // A point of the window as a point of the menus' layout.
    POINT ToLayout(HWND hwnd, POINT p)
    {
        const View v = ViewOf(hwnd);
        if (!Scaled())
            return p;
        return { static_cast<LONG>((p.x - v.x) / v.scale), static_cast<LONG>((p.y - v.y) / v.scale) };
    }
    constexpr COLORREF kPink = RGB(233, 30, 140), kPurple = RGB(120, 50, 200), kWhite = RGB(255, 255, 255);
    constexpr UINT_PTR kSplashTimer = 1, kSaveTimer = 2, kAnimTimer = 3;
    constexpr int kMpNavW = 0;     // VI-MP: no side bar any more (its pages are tabs at the top, vimp_client.inc)
    constexpr UINT kPingDone = WM_APP + 1, kGameEnded = WM_APP + 2, kUpdateFound = WM_APP + 3, kBenchDone = WM_APP + 40;
    // VI-MP: the game's "Disconnect" (its pause menu, VI-MP.asi) posts this to our window just before it closes:
    // once the game has ended, VI-MP leaves the server and shows the server browser again instead of closing.
    constexpr UINT kBackToBrowser = WM_APP + 60;
    bool g_backToBrowser = false;
    constexpr const wchar_t* kVersion = VI_VERSION_WSTR;
    constexpr const wchar_t* kDiscordUrl = L"https://discord.gg/RwxdJ8BHn7";
    constexpr const wchar_t* kUpdateChannelUrl = L"https://discord.com/channels/1580309277707342007/1580771737019220038";   // the Discord "Update" channel
    constexpr const wchar_t* kTitleId = L"7952987A";   // the game's data folder in Content\data

    // --- Language ------------------------------------------------------------------
    int g_lang = 0;   // 0 English, 1 French, 2 Russian, 3 Italian, 4 Spanish, 5 German (launcher.ini lang=en|fr|ru|it|es|de; else Windows' display language)
    constexpr int kLangs = 6;

    // Russian: the English text looked up in lang_ru.inc (not there: English).
    struct RuText { const wchar_t* en; const wchar_t* ru; };
    const RuText kRu[] = {
#include "lang_ru.inc"
    };
    const wchar_t* Russian(const wchar_t* en)
    {
        static const std::map<std::wstring, const wchar_t*> table = [] {
            std::map<std::wstring, const wchar_t*> m;
            for (const RuText& t : kRu)
                m.emplace(t.en, t.ru);
            return m;
        }();
        const auto it = table.find(en);
        return it != table.end() ? it->second : en;
    }
    // Italian, Spanish, German: the English text looked up in lang_eu.inc (not there: English).
    struct EuText { const wchar_t* en; const wchar_t* it; const wchar_t* es; const wchar_t* de; };
    const EuText kEu[] = {
#include "lang_eu.inc"
    };
    const wchar_t* European(const wchar_t* en, int lang)
    {
        static const std::map<std::wstring, const EuText*> table = [] {
            std::map<std::wstring, const EuText*> m;
            for (const EuText& t : kEu)
                m.emplace(t.en, &t);
            return m;
        }();
        const auto it = table.find(en);
        if (it == table.end())
            return en;
        return lang == 3 ? it->second->it : lang == 4 ? it->second->es : it->second->de;
    }
    const wchar_t* T(const wchar_t* en, const wchar_t* fr) { return g_lang == 1 ? fr : g_lang == 2 ? Russian(en) : g_lang >= 3 ? European(en, g_lang) : en; }
    const wchar_t* LangCode() { static const wchar_t* codes[kLangs] = { L"en", L"fr", L"ru", L"it", L"es", L"de" }; return codes[std::clamp(g_lang, 0, kLangs - 1)]; }

    // --- Small helpers -------------------------------------------------------------
    // The game folder (Content, Server and VI Launcher.exe): VI Launcher's own folder; VI-MP
    // (VI-Browser.exe) lives in Content\App, two folders under it.
    fs::path ExeDirectory()
    {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        const fs::path dir = fs::path(path).parent_path();
        if ((_wcsicmp(dir.filename().c_str(), L"App") == 0 || _wcsicmp(dir.filename().c_str(), L"bin") == 0) &&
            _wcsicmp(dir.parent_path().filename().c_str(), L"Content") == 0)
            return dir.parent_path().parent_path();
        return dir;
    }

    // The launchers' settings and lists: Content\config (the files once beside the exes move there).
    fs::path ConfigFile(const wchar_t* name)
    {
        const fs::path dir = ExeDirectory() / L"Content" / L"config", file = dir / name, old = ExeDirectory() / name;
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (!fs::exists(file, ec) && fs::exists(old, ec))
        {
            fs::rename(old, file, ec);
            if (ec)
            {
                ec.clear();
                if (fs::copy_file(old, file, ec))
                    fs::remove(old, ec);
            }
        }
        return file;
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

    Image DecodeImageBytes(const void* bytes, std::size_t size, UINT maxW);

    // An image built into the exe (RCDATA id), at most maxW pixels wide (scaled by WIC).
    Image LoadImageResource(int id, UINT maxW)
    {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
        if (!data)
            return {};
        return DecodeImageBytes(LockResource(data), SizeofResource(nullptr, res), maxW);
    }

    // An image file's bytes (PNG, JPEG...) decoded, at most maxW pixels wide (any thread with COM).
    Image DecodeImageBytes(const void* bytes, std::size_t size, UINT maxW)
    {
        if (!bytes || !size)
            return {};
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(wic->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(static_cast<BYTE*>(const_cast<void*>(bytes)), static_cast<DWORD>(size))) ||
            FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
            FAILED(wic->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return {};
        UINT w = 0, h = 0;
        converter->GetSize(&w, &h);
        // Pictures from servers and the web: nothing huge (at most 16384 a side, 64 million pixels, and
        // never more than four times as tall as the width kept), refused before any pixel is made
        // (security review, finding 12).
        const UINT keptW = std::min(w, maxW);
        if (!w || !h || w > 16384 || h > 16384 || static_cast<unsigned long long>(w) * h > 64ull * 1024 * 1024 ||
            static_cast<unsigned long long>(h) * keptW / w > 4ull * std::max<UINT>(keptW, 1080))
            return {};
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

    // --- Boxes, outlines, shadows and glows (anti-aliased, drawn at the device's resolution) ---------
    // The menus are laid out in their own units; VI-MP scales them with GDI's world transform.
    // These shapes are made at the device's size and blended without the transform, so their
    // edges stay as sharp as the text at any scale.
    struct DeviceBox { int x = 0, y = 0, w = 0, h = 0; float s = 1; };
    DeviceBox ToDevice(HDC dc, const RECT& r)
    {
        XFORM x{ 1, 0, 0, 1, 0, 0 };
        if (GetGraphicsMode(dc) == GM_ADVANCED)
            GetWorldTransform(dc, &x);
        POINT org{};
        GetViewportOrgEx(dc, &org);
        DeviceBox b;
        b.s = x.eM11 > 0 ? x.eM11 : 1.0f;
        b.x = static_cast<int>(std::floor(r.left * b.s + x.eDx)) + org.x;
        b.y = static_cast<int>(std::floor(r.top * b.s + x.eDy)) + org.y;
        b.w = std::max(0, static_cast<int>(std::ceil((r.right - r.left) * b.s)));
        b.h = std::max(0, static_cast<int>(std::ceil((r.bottom - r.top) * b.s)));
        return b;
    }

    // Blends a premultiplied 32-bit DIB (device pixels) at a device position, ignoring the world transform.
    void BlendDevice(HDC dc, HDC src, const DeviceBox& b, BYTE alpha = 255, bool opaque = false)
    {
        const bool advanced = GetGraphicsMode(dc) == GM_ADVANCED;
        XFORM saved{};
        POINT org{};
        if (advanced)
        {
            GetWorldTransform(dc, &saved);
            ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
        }
        SetViewportOrgEx(dc, 0, 0, &org);
        if (opaque)
            BitBlt(dc, b.x, b.y, b.w, b.h, src, 0, 0, SRCCOPY);
        else
        {
            BLENDFUNCTION bf{ AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA };
            AlphaBlend(dc, b.x, b.y, b.w, b.h, src, 0, 0, b.w, b.h, bf);
        }
        SetViewportOrgEx(dc, org.x, org.y, nullptr);
        if (advanced)
            SetWorldTransform(dc, &saved);
    }

    // Signed distance from (px, py) to a rounded box of half size (hx, hy) centred at 0 (negative inside).
    float RoundBoxDistance(float px, float py, float hx, float hy, float radius)
    {
        const float qx = std::fabs(px) - (hx - radius), qy = std::fabs(py) - (hy - radius);
        const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
        return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
    }

    // A box (square corners when radius is 0, as the menus use) filled with a gradient from (c0, a0) to (c1, a1) (left to right, or top to
    // bottom), or only its outline when ring > 0 (thickness). feather > 1 softens the edge over that
    // many units (shadows, glows).
    // A gradient strip (1 x n or n x 1, premultiplied) stretched over a device box: square, sharp
    // boxes cost one AlphaBlend instead of a pass over every pixel.
    void RampDevice(HDC dc, const DeviceBox& b, COLORREF c0, COLORREF c1, BYTE a0, BYTE a1, bool vertical)
    {
        if (b.w <= 0 || b.h <= 0)
            return;
        const int n = c0 == c1 && a0 == a1 ? 1 : vertical ? b.h : b.w;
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
            const COLORREF c = Mix(c0, c1, t);
            const float a = (a0 + (a1 - a0) * t) / 255.0f;
            px[i] = (static_cast<std::uint32_t>(a * 255.0f + 0.5f) << 24) | (static_cast<std::uint32_t>(GetRValue(c) * a) << 16) |
                    (static_cast<std::uint32_t>(GetGValue(c) * a) << 8) | static_cast<std::uint32_t>(GetBValue(c) * a);
        }
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, bmp);
        const bool advanced = GetGraphicsMode(dc) == GM_ADVANCED;
        XFORM saved{};
        POINT org{};
        if (advanced)
        {
            GetWorldTransform(dc, &saved);
            ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
        }
        SetViewportOrgEx(dc, 0, 0, &org);
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(dc, b.x, b.y, b.w, b.h, mem, 0, 0, vertical ? 1 : n, vertical ? n : 1, bf);
        SetViewportOrgEx(dc, org.x, org.y, nullptr);
        if (advanced)
            SetWorldTransform(dc, &saved);
        SelectObject(mem, old);
        DeleteDC(mem);
        DeleteObject(bmp);
    }

    // Soft shapes (shadows, glows) are kept once made (by size, colours, softness): an animation
    // changes only how strongly they are blended, so they are not made again every frame.
    struct SoftShape
    {
        int w = 0, h = 0;
        COLORREF c0 = 0, c1 = 0;
        BYTE a0 = 0, a1 = 0;
        bool vertical = false;
        float ring = 0, feather = 0, radius = 0;
        HBITMAP bmp = nullptr;
        std::uint64_t used = 0;
    };
    std::vector<SoftShape> g_softShapes;
    std::uint64_t g_softClock = 0;

    void BoxShape(HDC dc, const RECT& r, float radius, COLORREF c0, COLORREF c1, BYTE a0, BYTE a1, bool vertical = false, float ring = 0,
                    float feather = 1)
    {
        const DeviceBox b = ToDevice(dc, r);
        if (b.w <= 0 || b.h <= 0)
            return;
        // Square and sharp (nearly everything): gradient strips, no pass over the pixels.
        if (radius * b.s < 0.5f && feather * b.s <= 1.0f)
        {
            if (ring <= 0)
            {
                RampDevice(dc, b, c0, c1, a0, a1, vertical);
                return;
            }
            const int t = std::max(1, static_cast<int>(ring * b.s + 0.5f));
            if (2 * t >= b.w || 2 * t >= b.h)
            {
                RampDevice(dc, b, c0, c1, a0, a1, vertical);
                return;
            }
            const DeviceBox top{ b.x, b.y, b.w, t, b.s }, bottom{ b.x, b.y + b.h - t, b.w, t, b.s };
            const DeviceBox left{ b.x, b.y + t, t, b.h - 2 * t, b.s }, right{ b.x + b.w - t, b.y + t, t, b.h - 2 * t, b.s };
            if (vertical)
            {
                RampDevice(dc, top, c0, c0, a0, a0, false);
                RampDevice(dc, bottom, c1, c1, a1, a1, false);
                RampDevice(dc, left, c0, c1, a0, a1, true);
                RampDevice(dc, right, c0, c1, a0, a1, true);
            }
            else
            {
                RampDevice(dc, top, c0, c1, a0, a1, false);
                RampDevice(dc, bottom, c0, c1, a0, a1, false);
                RampDevice(dc, left, c0, c0, a0, a0, true);
                RampDevice(dc, right, c1, c1, a1, a1, true);
            }
            return;
        }
        // Soft: from the cache, made at full strength; one alpha for the whole shape blends it.
        const bool flat = a0 == a1;
        const BYTE k0 = flat ? 255 : a0, k1 = flat ? 255 : a1;
        SoftShape* hit = nullptr;
        for (SoftShape& sh : g_softShapes)
            if (sh.w == b.w && sh.h == b.h && sh.c0 == c0 && sh.c1 == c1 && sh.a0 == k0 && sh.a1 == k1 && sh.vertical == vertical && sh.ring == ring &&
                sh.feather == feather && sh.radius == radius)
                hit = &sh;
        if (!hit)
        {
            if (g_softShapes.size() >= 48)
            {
                auto oldest = std::min_element(g_softShapes.begin(), g_softShapes.end(), [](const SoftShape& x, const SoftShape& y) { return x.used < y.used; });
                DeleteObject(oldest->bmp);
                g_softShapes.erase(oldest);
            }
            g_softShapes.push_back(SoftShape{ b.w, b.h, c0, c1, k0, k1, vertical, ring, feather, radius, nullptr, 0 });
            hit = &g_softShapes.back();
            BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = b.w;
        bi.bmiHeader.biHeight = -b.h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp)
        {
            g_softShapes.pop_back();
            return;
        }
        auto* px = static_cast<std::uint32_t*>(bits);
        const float hx = b.w * 0.5f, hy = b.h * 0.5f;
        const float rad = std::clamp(radius * b.s, 0.0f, std::min(hx, hy));
        const float th = ring * b.s, fe = std::max(1.0f, feather * b.s);
        const int n = vertical ? b.h : b.w;
        std::vector<std::uint32_t> ramp(n);   // the gradient's colour per column or row, premultiplied later
        std::vector<float> rampA(n);
        for (int i = 0; i < n; ++i)
        {
            const float t = n > 1 ? static_cast<float>(i) / (n - 1) : 0.0f;
            const COLORREF c = Mix(c0, c1, t);
            ramp[i] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));   // BGR order for the DIB
            rampA[i] = (k0 + (k1 - k0) * t) / 255.0f;
        }
        for (int y = 0; y < b.h; ++y)
        {
            const float py = y + 0.5f - hy;
            for (int x = 0; x < b.w; ++x)
            {
                const float d = RoundBoxDistance(x + 0.5f - hx, py, hx, hy, rad);
                // fe > 1: the edge fades from d = -fe to 0, so a shadow's box is where it is fully gone.
                float cover = fe > 1.0f ? std::clamp(-d / fe, 0.0f, 1.0f) : std::clamp(0.5f - d, 0.0f, 1.0f);
                if (th > 0)
                    cover = std::min(cover, std::clamp(0.5f + d + th, 0.0f, 1.0f));
                const int i = vertical ? y : x;
                const float a = cover * rampA[i];
                const std::uint32_t c = ramp[i];
                px[y * b.w + x] = (static_cast<std::uint32_t>(a * 255.0f + 0.5f) << 24) |
                                  (static_cast<std::uint32_t>(((c >> 16) & 255) * a) << 16) |
                                  (static_cast<std::uint32_t>(((c >> 8) & 255) * a) << 8) | static_cast<std::uint32_t>((c & 255) * a);
            }
        }
        hit->bmp = bmp;
        }
        hit->used = ++g_softClock;
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, hit->bmp);
        BlendDevice(dc, mem, b, flat ? a0 : 255);
        SelectObject(mem, old);
        DeleteDC(mem);
    }

    void FillBox(HDC dc, const RECT& r, float radius, COLORREF c, BYTE alpha) { BoxShape(dc, r, radius, c, c, alpha, alpha); }
    void BoxOutline(HDC dc, const RECT& r, float radius, COLORREF c, BYTE alpha, float t) { BoxShape(dc, r, radius, c, c, alpha, alpha, false, t); }

    // A soft shadow under a box: dark, spread by 'blur', pushed down by 'drop'.
    void SoftShadow(HDC dc, const RECT& r, float radius, int blur, int drop, BYTE alpha)
    {
        const RECT s{ r.left - blur, r.top - blur + drop, r.right + blur, r.bottom + blur + drop };
        BoxShape(dc, s, radius + blur, RGB(6, 2, 12), RGB(6, 2, 12), alpha, alpha, false, 0, static_cast<float>(blur) * 2);
    }

    // An offscreen layer: drawing into layer.dc uses the same coordinates as the target (same scale),
    // and End() blends it back (with its corners cut, anti-aliased, when radius > 0).
    struct BoxLayer
    {
        HDC target = nullptr, dc = nullptr;
        HBITMAP bmp = nullptr;
        HGDIOBJ old = nullptr;
        std::uint32_t* px = nullptr;
        DeviceBox box;
        RECT r{};

        BoxLayer(HDC t, const RECT& rect) : target(t), r(rect)
        {
            box = ToDevice(t, rect);
            if (box.w <= 0 || box.h <= 0)
                return;
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = box.w;
            bi.bmiHeader.biHeight = -box.h;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            void* bits = nullptr;
            bmp = CreateDIBSection(t, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!bmp)
                return;
            px = static_cast<std::uint32_t*>(bits);
            dc = CreateCompatibleDC(t);
            old = SelectObject(dc, bmp);
            SetGraphicsMode(dc, GM_ADVANCED);
            const XFORM x{ box.s, 0, 0, box.s, -r.left * box.s, -r.top * box.s };
            SetWorldTransform(dc, &x);
            SetStretchBltMode(dc, HALFTONE);
            SetBkMode(dc, TRANSPARENT);
        }

        void End(float radius, BYTE alpha = 255)
        {
            if (!dc)
                return;
            GdiFlush();
            const float hx = box.w * 0.5f, hy = box.h * 0.5f, rad = std::clamp(radius * box.s, 0.0f, std::min(hx, hy));
            if (rad < 0.5f && alpha == 255)
            {
                // Square and opaque: copied as it is (no pass over its pixels).
                ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
                BlendDevice(target, dc, box, 255, true);
                return;
            }
            const float a = alpha / 255.0f;
            for (int y = 0; y < box.h; ++y)
            {
                const float py = y + 0.5f - hy;
                const bool corner = std::fabs(py) > hy - rad - 1;
                for (int x = 0; x < box.w; ++x)
                {
                    std::uint32_t& p = px[y * box.w + x];
                    float cover = a;
                    if (corner && std::fabs(x + 0.5f - hx) > hx - rad - 1)
                        cover *= std::clamp(0.5f - RoundBoxDistance(x + 0.5f - hx, py, hx, hy, rad), 0.0f, 1.0f);
                    if (cover >= 0.999f)
                        p |= 0xFF000000u;
                    else
                        p = (static_cast<std::uint32_t>(cover * 255.0f + 0.5f) << 24) | (static_cast<std::uint32_t>(((p >> 16) & 255) * cover) << 16) |
                            (static_cast<std::uint32_t>(((p >> 8) & 255) * cover) << 8) | static_cast<std::uint32_t>((p & 255) * cover);
                }
            }
            // The layer's own transform must be gone before it is read back: GDI applies a source
            // DC's world transform when blending from it (the tile's pixels would be read off its bitmap).
            ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
            BlendDevice(target, dc, box);
        }

        ~BoxLayer()
        {
            if (dc)
            {
                SelectObject(dc, old);
                DeleteDC(dc);
            }
            if (bmp)
                DeleteObject(bmp);
        }
        BoxLayer(const BoxLayer&) = delete;
        BoxLayer& operator=(const BoxLayer&) = delete;
    };

    void ShadowText(HDC dc, const std::wstring& text, RECT r, UINT format, COLORREF colour = kWhite)
    {
        SetBkMode(dc, TRANSPARENT);
        RECT s{ r.left + 1, r.top + 1, r.right + 1, r.bottom + 1 };
        SetTextColor(dc, RGB(8, 5, 14));
        DrawTextW(dc, text.c_str(), -1, &s, format);
        SetTextColor(dc, colour);
        DrawTextW(dc, text.c_str(), -1, &r, format);
    }

    // The menus' colours: dark panels, light text, a muted grey-violet for labels, pink as the accent.
    constexpr COLORREF kPanel = RGB(13, 11, 20), kText = RGB(236, 232, 244), kMuted = RGB(146, 136, 166), kSoftPink = RGB(255, 132, 196);

    // Text with no shadow (on the dark panels).
    void PlainText(HDC dc, const std::wstring& text, RECT r, UINT format, COLORREF colour = kText)
    {
        SetBkMode(dc, TRANSPARENT);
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

    // 1.3.0 style (the menus' concept): the menus' colours for cards, tabs and key caps.
    constexpr COLORREF kCard = RGB(38, 14, 50), kTabOff = RGB(34, 14, 46), kTabText = RGB(240, 230, 245), kTabOnText = RGB(40, 20, 50),
                       kSubTitle = RGB(214, 180, 222);

    // A key cap: a small white box with the key's name in dark capitals (ENTER, ESC, Q, E, LB...).
    // Draws it with its left at x, centred on cy, h tall; returns its width.
    int KeyCap(HDC dc, HFONT font, int x, int cy, int h, const std::wstring& key, bool draw = true)
    {
        std::wstring up = key;
        CharUpperBuffW(up.data(), static_cast<DWORD>(up.size()));
        const int w = std::max(h, TextWidth(dc, font, up) + 14);
        if (draw)
        {
            const RECT r{ x, cy - h / 2, x + w, cy + h / 2 };
            FillBox(dc, r, 4, RGB(250, 246, 252), 245);
            SelectObject(dc, font);
            PlainText(dc, up, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE, kTabOnText);
        }
        return w;
    }

    // --- Fonts, images, state ------------------------------------------------------
    struct Fonts
    {
        HFONT row = nullptr, head = nullptr, tab = nullptr, tiny = nullptr, normal = nullptr, bold = nullptr, big = nullptr, tile = nullptr, title = nullptr, play = nullptr, glyph = nullptr,
              logo = nullptr, icon = nullptr, iconBig = nullptr;   // logo: VI-MP's side bar; icon: Segoe MDL2 Assets
    } g_font;

    Image g_background;          // Launcher.jpg (RCDATA 4)
    Image g_loading;             // loading.png (RCDATA 3)
    Image g_serverCover;         // VI-MP: the joined server's loading picture (LOADING), if it has one
    Image g_tileImage[4];        // optional tile_*.jpg (RCDATA 10..13)
    Image g_mpCard[2];           // VI-MP's cards, our own pictures (RCDATA 20, 21)
    Image g_mpBanner;            // VI-MP's default server banner (RCDATA 25, src/launcher/art/vimp_banner.jpg)
    Image g_worldMap;            // VI-MP Home's neon world map (RCDATA 26, src/launcher/art/vimp_worldmap.jpg)
    fs::path g_content;
    // The runner's folder: Content\App (Content\bin before 1.2.0, used while it is still there alone).
    fs::path BinDir()
    {
        std::error_code ec;
        const fs::path app = g_content / L"App";
        return fs::exists(app, ec) || !fs::exists(g_content / L"bin", ec) ? app : g_content / L"bin";
    }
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
    // The shoulder buttons' names for the input in use: LB / RB (Xbox), L1 / R1 (PlayStation), the
    // page keys on the keyboard.
    const wchar_t* ShoulderLabel(bool right)
    {
        if (g_pad == Pad::Keyboard)
            return right ? L"PgDn" : L"PgUp";
        if (g_pad == Pad::Xbox)
            return right ? L"RB" : L"LB";
        return right ? L"R1" : L"L1";
    }

    int DrawGlyph(HDC dc, int x, int cy, bool ok, bool draw = true)
    {
        const int d = 26;
        if (g_pad == Pad::Keyboard)
        {
            const std::wstring key = ok ? T(L"Enter", L"Entrée") : T(L"Esc", L"Échap");
            return KeyCap(dc, g_font.glyph, x, cy, d, key, draw);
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

    // --- launcher.ini (VI Launcher) / VI-MP.ini (VI-MP) -------------------------------
    bool g_seriesS = false;                 // Performance Mode (Series S); Quality Mode (Series X) otherwise
    int g_controls = 0;                     // 0 automatic, 1 controller only (no mouse), 2 keyboard and mouse
    int g_display = 0;                      // 0 full screen, 1 windowed, 2 borderless (VI-SP)
    void StatJoin(const std::wstring& address);   // VI-MP's achievements (vimp_client.inc)
    void StatHost();
    void StatMinute();
    bool g_streamer = false;                // VI-MP streamer mode: the Discord name hidden (Home, Profile, the top right)
    int g_mpDisplay = 1;                    // VI-MP (borderless at the first start): 0 full screen, 1 borderless (full screen, not on top), 2 window (Settings)
    int g_music = 50;                       // the music's volume, 0..100 (Settings)
    bool g_menuMusicOn = true;              // VI-MP: its menus' music (the button at the top right)
    int g_menuMusicVol = 2;                 // VI-MP: that music's volume, 0..100 (low at first)
    bool g_fps = false;                     // the FPS counter in the game's top right corner (Settings)
    std::wstring g_benchName;               // a benchmark runs: its files' name (benchmark-<date>_<time>)
    std::atomic<bool> g_benchActive{ false };   // from the start of a benchmark until its results screen is closed
    std::wstring g_benchReport;             // the results screen's text
    int g_benchScroll = 0, g_benchMax = 0;  // the results text, scrolled (pixels)
    bool g_benchOk = false;                 // the benchmark went to the end (there are results)
    int g_benchMinutes = 4;                 // the benchmark's recorded play, in minutes (Settings > Benchmark length: 1, 2, 4 or 8)
    constexpr int kBenchLengths[] = { 1, 2, 4, 8 };
    bool g_mods = true;                     // solo: the mods of Content\mods loaded (Settings > Advanced)
    bool g_debug = false;                   // debug mode: the full performance panel (profiler) and the log file
    // VI-SP's texture streaming fixes (iPixzl / VODKA), each on by default: Settings > Advanced turns one
    // off (VI_<env>=0) if it misbehaves. Kept in launcher.ini / VI-MP.ini as engine_<key>=on|off.
    struct EngineFix { const char* key; const wchar_t* env; const wchar_t* labelEn; const wchar_t* labelFr; const wchar_t* aboutEn; const wchar_t* aboutFr; };
    constexpr EngineFix kEngineFixes[] = {
        { "texture_precreate", L"TEXTURE_PRECREATE", L"Textures made ahead", L"Textures préparées à l'avance",
          L"Makes the graphics card's copy of a streamed texture before the game needs it, so aiming and gunfights do not stall while textures arrive. Applied at the next start.",
          L"Prépare la copie d'une texture sur la carte graphique avant que le jeu en ait besoin, pour que la visée et les fusillades ne saccadent pas pendant l'arrivée des textures. Appliqué au prochain lancement." },
        { "async_resident", L"ASYNC_RESIDENT", L"Textures loaded in the background", L"Textures chargées en arrière-plan",
          L"New textures are made resident on the graphics card in the background instead of in the middle of a frame. Fewer hitches. Applied at the next start.",
          L"Les nouvelles textures sont placées sur la carte graphique en arrière-plan plutôt qu'au milieu d'une image. Moins de saccades. Appliqué au prochain lancement." },
        { "upload_arena_shared", L"UPLOAD_ARENA_SHARED", L"Shared texture uploads", L"Envois de textures partagés",
          L"Textures share their upload memory instead of each taking its own, which saves memory and time when many arrive at once. Applied at the next start.",
          L"Les textures partagent leur mémoire d'envoi au lieu d'en prendre chacune une, ce qui économise mémoire et temps quand beaucoup arrivent en même temps. Appliqué au prochain lancement." },
        { "heap_grow_one", L"HEAP_GROW_ONE", L"Graphics memory grown smoothly", L"Mémoire graphique agrandie en douceur",
          L"The graphics memory pools grow one at a time, and the upload ones ahead of need, instead of many at once in the middle of play. Applied at the next start.",
          L"Les réserves de mémoire graphique grandissent une à la fois, et celles d'envoi en avance, au lieu de plusieurs d'un coup en pleine partie. Appliqué au prochain lancement." },
        { "clzero_patch", L"CLZERO_PATCH", L"Fast memory clearing", L"Effacement mémoire rapide",
          L"Runs the game's memory clearing loops natively instead of emulating each instruction. Faster loading and fewer stalls. Applied at the next start.",
          L"Exécute directement les boucles d'effacement mémoire du jeu au lieu d'émuler chaque instruction. Chargements plus rapides et moins de blocages. Appliqué au prochain lancement." },
    };
    constexpr std::size_t kEngineFixCount = sizeof(kEngineFixes) / sizeof(kEngineFixes[0]);
    bool g_engineOn[kEngineFixCount] = { true, true, true, true, true };
    bool g_logs = false;                    // Content\logs\VI-SP.log (VI-MP.log in multiplayer) written (Settings > Advanced; off: no log, crashes still reported)
    std::wstring g_playerName = L"Username";
    float g_downloadShare = -1.0f;          // VI-MP: a server's files arriving (0..1), -1 none
    std::wstring g_mpServer, g_mpSession;   // VI-MP: the joined server and our session (vimp_client.inc)
    std::wstring g_mpServerKeyW;            // VI-MP: the joined server's identity key, checked again by the game (finding 1)
    std::wstring g_lobbyName;               // VI-MP: the joined server's name (WELCOME)
    // VI-MP: the joined server's loading screen (LOADING): its picture and music (by hash, kept in
    // Content\data\servers), its line and its Discord invite.
    struct ServerLoading { std::string image, music; std::wstring text, discord; bool known = false; } g_srvLoading;
    // A server's files (loading picture, music...): Content\cache\vi-mp\<server's id>\, one folder per server
    // (its id from WELCOME; an older server: a hash of its address). Names with emoji never make a path.
    std::wstring g_serverId;
    fs::path ServerCacheDir()
    {
        std::wstring id = g_serverId;
        if (id.empty())
        {
            unsigned long long h = 1469598103934665603ull;
            for (const wchar_t ch : g_mpServer)
                h = (h ^ static_cast<unsigned>(ch)) * 1099511628211ull;
            wchar_t hex[17];
            swprintf(hex, 17, L"%016llx", h);
            id = hex;
        }
        return g_content / L"cache" / L"vi-mp" / id;
    }
    fs::path ServerFile(const std::string& hash, const wchar_t* ext) { return ServerCacheDir() / (Widen(hash) + ext); }
    fs::path FilesDir() { return ServerCacheDir() / L"files"; }   // the resources' downloaded files (vimp_client.inc)
    fs::path ServerMusicFile()
    {
        std::error_code ec;
        const fs::path f = g_srvLoading.music.empty() ? fs::path() : ServerFile(g_srvLoading.music, L".mp3");
        return !f.empty() && fs::exists(f, ec) ? f : fs::path();
    }
    std::string g_masterUrl = "http://93.113.206.32:30110";   // VI-MP: the master server list (launcher.ini master_list=)
    constexpr const wchar_t* kMpVersion = L"0.1.0";      // VI-MP's own version
    void LayerLog(const std::wstring& text);   // Content\logs\VI-Launcher.log (vimp_client.inc)
    void MenuMusicStop();                      // VI-MP's menus' music (vimp_client.inc)
    void MenuMusicApply();
    std::wstring g_rate = L"60";            // options.ini frame_rate

    // VI Launcher's choices in launcher.ini, VI-MP's in VI-MP.ini (made from launcher.ini the first time).
    fs::path PrefsFile()
    {
        if (!IsMp())
            return ConfigFile(L"launcher.ini");
        const fs::path mp = ConfigFile(L"VI-MP.ini");
        std::error_code ec;
        if (!fs::exists(mp, ec))
            fs::copy_file(ConfigFile(L"launcher.ini"), mp, ec);
        return mp;
    }

    std::wstring CleanName(const std::wstring& s)
    {
        std::wstring out;
        for (wchar_t c : s)
            if (out.size() < 20 && (iswalnum(c) || c == L'_' || c == L'-' || (c == L' ' && !out.empty() && out.back() != L' ')))
                out += c;
        while (!out.empty() && out.back() == L' ')
            out.pop_back();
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
                lang = line.find("fr") != std::string::npos ? 1 : line.find("ru") != std::string::npos ? 2 : line.find("it") != std::string::npos ? 3 :
                       line.find("es") != std::string::npos ? 4 : line.find("de") != std::string::npos ? 5 : 0;
            else if (line.rfind("display=", 0) == 0)
                g_display = line.find("windowed") != std::string::npos ? 1 : line.find("borderless") != std::string::npos ? 2 : 0;
            else if (line.rfind("streamer=", 0) == 0)
                g_streamer = line.find("on") != std::string::npos;
            else if (line.rfind("mp_display=", 0) == 0)
                g_mpDisplay = line.find("window") != std::string::npos ? 2 : line.find("borderless") != std::string::npos ? 1 : 0;
            else if (line.rfind("menu_music=", 0) == 0)
                g_menuMusicOn = line.find("off") == std::string::npos;
            else if (line.rfind("menu_music_volume=", 0) == 0)
                g_menuMusicVol = 2;   // 2026-12-13: always 2 % (only on / off is offered now)
            else if (line.rfind("music=", 0) == 0)
                g_music = std::clamp(atoi(line.c_str() + 6), 0, 100) / 25 * 25;
            else if (line.rfind("fps=", 0) == 0)
                g_fps = line.find("on") != std::string::npos;
            else if (line.rfind("logs=", 0) == 0)
                g_logs = line.find("on") != std::string::npos;
            else if (line.rfind("mods=", 0) == 0)
                g_mods = line.find("off") == std::string::npos;
            else if (line.rfind("bench_minutes=", 0) == 0)
            {
                const int m = atoi(line.c_str() + 14);
                for (const int l : kBenchLengths)
                    if (m == l)
                        g_benchMinutes = m;
            }
            // engine_<fix>=off of older versions is ignored: the texture streaming fixes are always on (1.3.0).
            else if (line.rfind("debug=", 0) == 0)
                g_debug = line.find("on") != std::string::npos;
            else if (line.rfind("master_list=", 0) == 0 && line.size() > 12)
            {
                g_masterUrl = line.substr(12);   // kept as written (1.3.0: no silent rewrite of a loopback list; security review, finding 5)
            }
            else if (line.rfind("controls=", 0) == 0)
                g_controls = line.find("pad") != std::string::npos ? 1 : line.find("mnk") != std::string::npos ? 2 : 0;
        }
        if (g_playerName.empty())
            g_playerName = L"Username";
        const LANGID ui = PRIMARYLANGID(GetUserDefaultUILanguage());
        g_lang = lang >= 0 ? lang : ui == LANG_FRENCH ? 1 : ui == LANG_RUSSIAN ? 2 : ui == LANG_ITALIAN ? 3 : ui == LANG_SPANISH ? 4 : ui == LANG_GERMAN ? 5 : 0;
    }

    void WritePrefs()
    {
        std::ofstream out(PrefsFile(), std::ios::trunc);
        out << "mode=" << (g_seriesS ? "performance" : "quality") << "\n";
        out << "name=" << Narrow(g_playerName.empty() ? std::wstring(L"Username") : g_playerName) << "\n";
        out << "lang=" << Narrow(LangCode()) << "\n";
        out << "controls=" << (g_controls == 1 ? "pad" : g_controls == 2 ? "mnk" : "auto") << "\n";
        out << "display=" << (g_display == 1 ? "windowed" : g_display == 2 ? "borderless" : "fullscreen") << "\n";
        out << "mp_display=" << (g_mpDisplay == 2 ? "window" : g_mpDisplay == 1 ? "borderless" : "fullscreen") << "\n";
        out << "streamer=" << (g_streamer ? "on" : "off") << "\n";
        out << "music=" << g_music << "\n";
        if (IsMp())
        {
            out << "menu_music=" << (g_menuMusicOn ? "on" : "off") << "\n";
            out << "menu_music_volume=" << g_menuMusicVol << "\n";
        }
        out << "fps=" << (g_fps ? "on" : "off") << "\n";
        out << "logs=" << (g_logs ? "on" : "off") << "\n";
        out << "mods=" << (g_mods ? "on" : "off") << "\n";
        out << "debug=" << (g_debug ? "on" : "off") << "\n";
        out << "bench_minutes=" << g_benchMinutes << "\n";
        out << "master_list=" << g_masterUrl << "\n";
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

    // The game's settings: settings.ini for the solo game, settings-mp.ini for VI-MP's (VI-SP reads the
    // same names), each with its own choices; VI-MP's starts as a copy of the solo one.
    fs::path SettingsFile()
    {
        const fs::path dir = g_content / L"data" / kTitleId;
        if (!IsMp())
            return dir / L"settings.ini";
        std::error_code ec;
        if (!fs::exists(dir / L"settings-mp.ini", ec) && fs::exists(dir / L"settings.ini", ec))
            fs::copy_file(dir / L"settings.ini", dir / L"settings-mp.ini", ec);
        return dir / L"settings-mp.ini";
    }

    struct RuOption { const wchar_t* key; const wchar_t* label; const wchar_t* about; };
    const RuOption kRuOptions[] = {
#include "settings_ru.inc"
    };
    const RuOption* RussianOption(const std::wstring& key)
    {
        for (const RuOption& o : kRuOptions)
            if (key == o.key)
                return &o;
        return nullptr;
    }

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
                            else if (!v.empty() && _wcsnicmp(v.c_str(), L"ditto", 5) != 0 &&   // DittoSR: not shipped
                                     _wcsicmp(v.c_str(), L"mvfg") != 0)                           // MVFG: taken out of the menu (1.3.0)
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
            { L"zh-CN", L"简体中文" }, { L"zh-TW", L"繁體中文" }, { L"es", L"Español" }, { L"pt-BR", L"Português (Brasil)" }, { L"ru", L"Русский" },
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
        else if (g_lang >= 3)
        {
            // Italian, Spanish, German.
            static const wchar_t* const eu[][4] = {
                { L"default", L"predefinito", L"predeterminado", L"Standard" }, { L"off", L"disattivato", L"desactivado", L"aus" },
                { L"on", L"attivato", L"activado", L"an" }, { L"low", L"basso", L"bajo", L"niedrig" }, { L"medium", L"medio", L"medio", L"mittel" },
                { L"high", L"alto", L"alto", L"hoch" }, { L"ultra", L"ultra", L"ultra", L"ultra" }, { L"full", L"completo", L"completo", L"voll" },
                { L"1 level down", L"1 livello in meno", L"1 nivel menos", L"1 Stufe niedriger" },
                { L"2 levels down", L"2 livelli in meno", L"2 niveles menos", L"2 Stufen niedriger" }, { L"centered", L"centrato", L"centrado", L"zentriert" },
                { L"screen edges", L"bordi dello schermo", L"bordes de la pantalla", L"Bildschirmränder" }, { L"native", L"nativa", L"nativa", L"nativ" },
                { L"ultra quality", L"ultra qualità", L"ultra calidad", L"Ultra-Qualität" }, { L"quality", L"qualità", L"calidad", L"Qualität" },
                { L"balanced", L"bilanciato", L"equilibrado", L"ausgewogen" }, { L"performance", L"prestazioni", L"rendimiento", L"Leistung" },
                { L"ultra performance", L"ultra prestazioni", L"ultra rendimiento", L"Ultra-Leistung" }, { L"boost", L"boost", L"boost", L"Boost" },
            };
            for (const auto& p : eu)
                if (v == p[0])
                    out = p[g_lang - 2];
        }
        else if (g_lang == 2)
        {
            static const std::pair<const wchar_t*, const wchar_t*> ru[] = {
                { L"default", L"по умолчанию" }, { L"off", L"выкл." }, { L"on", L"вкл." }, { L"low", L"низкое" }, { L"medium", L"среднее" },
                { L"high", L"высокое" }, { L"ultra", L"ультра" }, { L"full", L"полное" }, { L"1 level down", L"на 1 уровень ниже" },
                { L"2 levels down", L"на 2 уровня ниже" }, { L"centered", L"по центру" }, { L"screen edges", L"края экрана" },
                { L"native", L"нативное" }, { L"ultra quality", L"ультра качество" }, { L"quality", L"качество" }, { L"balanced", L"баланс" },
                { L"performance", L"производительность" }, { L"ultra performance", L"ультра производительность" }, { L"boost", L"boost" },
                { L"Русский", L"Русский" },
            };
            for (const auto& p : ru)
                if (v == p.first)
                    out = p.second;
        }
        if (!out.empty())
            CharUpperBuffW(out.data(), 1);   // "Par défaut", "Élevé", "High" (accents too)
        return out;
    }

    // --- Plain value names (Settings) ------------------------------------------------------
    // Players see words (Normal, Low, High, Ultra...) or percentages instead of the file's numbers
    // (-1, 0.5, 2/3...). Only the text shown changes: the same value is written to settings.ini.
    const wchar_t* LevelWord(int level)   // -4 .. +4 around the game's normal (0)
    {
        switch (std::clamp(level, -4, 4))
        {
        case -4: return T(L"Minimum", L"Minimum");
        case -3: return T(L"Very low", L"Très bas");
        case -2: return T(L"Low", L"Bas");
        case -1: return T(L"Medium", L"Moyen");
        case 0: return T(L"Normal", L"Normal");
        case 1: return T(L"High", L"Élevé");
        case 2: return T(L"Very high", L"Très élevé");
        case 3: return T(L"Ultra", L"Ultra");
        default: return T(L"Maximum", L"Maximum");
        }
    }

    bool IsNumber(const std::wstring& v, double& out)
    {
        if (v.empty())
            return false;
        wchar_t* end = nullptr;
        out = wcstod(v.c_str(), &end);
        return end && *end == 0;
    }

    std::wstring Percent(double share)
    {
        return std::to_wstring(static_cast<int>(share * 100.0 + 0.5)) + L" %";
    }

    // How an option's numbers read: a scale around a "normal" value (1, or 0 for a bias), where higher
    // is better (+1) or worse (-1, a bias or a cut-off); a plain ladder (lowest to highest); a share
    // shown as a percentage; or the number itself.
    enum class ValueStyle { Number, Scale, Ladder, Percent, Fraction };
    struct ValueRule { const wchar_t* key; ValueStyle style; double normal; int better; };
    const ValueRule kValueRules[] = {
        { L"scaling_mode", ValueStyle::Fraction, 0, 1 },
        { L"upscaler_sharpening", ValueStyle::Percent, 0, 1 },
        { L"sharpen_intensity", ValueStyle::Percent, 0, 1 },
        { L"motion_blur_scale", ValueStyle::Percent, 0, 1 },
        { L"grass_lod", ValueStyle::Scale, 1, 1 },
        { L"object_detail_distance", ValueStyle::Scale, 1, 1 },
        { L"texture_distance_", ValueStyle::Scale, 1, 1 },   // every texture_distance_* (prefix)
        { L"vehicle_lod_bias", ValueStyle::Scale, 0, -1 },
        { L"texture_level_bias", ValueStyle::Scale, 0, -1 },
        { L"small_cull_threshold", ValueStyle::Ladder, 0, -1 },
        { L"decoration_texture_shift", ValueStyle::Ladder, 0, -1 },
        { L"lens_flares_screen_res_div_exponent", ValueStyle::Ladder, 0, -1 },
        { L"taa", ValueStyle::Ladder, 0, 1 },
        { L"motion_blur_limit", ValueStyle::Ladder, 0, 1 },
        { L"ssro_sample_count", ValueStyle::Ladder, 0, 1 },
        { L"water_reflection_res_", ValueStyle::Ladder, 0, 1 },
        { L"vehicle_hd_count", ValueStyle::Ladder, 0, 1 },
        { L"texture_upgrades_a_frame", ValueStyle::Ladder, 0, 1 },
        { L"graphics_quality_preset", ValueStyle::Ladder, 0, 1 },
        { L"directional_screen_space_shadow_quality", ValueStyle::Ladder, 0, 1 },
        { L"world_height_shadow_quality", ValueStyle::Ladder, 0, 1 },
    };

    const ValueRule* RuleOf(const std::wstring& key)
    {
        for (const ValueRule& r : kValueRules)
        {
            const std::wstring k = r.key;
            if (key == k || (k.back() == L'_' && key.rfind(k, 0) == 0))
                return &r;
        }
        return nullptr;
    }

    std::wstring OptionValueText(const Option& o, const std::wstring& v)
    {
        if (v == L"default")
            return T(L"Normal (default)", L"Normal (par défaut)");
        const ValueRule* rule = RuleOf(o.key);
        if (!rule)
            return ShowValue(v);
        double x = 0;
        switch (rule->style)
        {
        case ValueStyle::Fraction:   // "2/3": 67 %
        {
            const auto slash = v.find(L'/');
            double a = 0, b = 0;
            if (slash != std::wstring::npos && IsNumber(v.substr(0, slash), a) && IsNumber(v.substr(slash + 1), b) && b > 0)
                return Percent(a / b);
            return ShowValue(v);
        }
        case ValueStyle::Percent:
            if (v == L"off")
                return ShowValue(v);
            return IsNumber(v, x) ? Percent(x) : ShowValue(v);
        case ValueStyle::Scale:
        {
            if (!IsNumber(v, x))
                return ShowValue(v);
            // The other numbers of the list, on the same side of normal, nearer to it: its step.
            int steps = 0;
            for (const std::wstring& other : o.values)
            {
                double y = 0;
                if (!IsNumber(other, y))
                    continue;
                if (x > rule->normal && y > rule->normal && y <= x)
                    ++steps;
                if (x < rule->normal && y < rule->normal && y >= x)
                    --steps;
            }
            return LevelWord(steps * rule->better);
        }
        case ValueStyle::Ladder:
        {
            if (!IsNumber(v, x))
                return ShowValue(v);
            std::vector<double> nums;
            for (const std::wstring& other : o.values)
                if (double y = 0; IsNumber(other, y))
                    nums.push_back(y);
            std::sort(nums.begin(), nums.end());
            if (rule->better < 0)
                std::reverse(nums.begin(), nums.end());
            const int n = static_cast<int>(nums.size());
            int at = 0;
            for (int i = 0; i < n; ++i)
                if (nums[i] == x)
                    at = i;
            // The lowest to the highest quality, spread over the words (2: Low High, 3: Low Normal High...).
            static const int ladders[9][8] = {
                { 0 }, { 0 }, { -2, 1 }, { -2, 0, 1 }, { -2, -1, 1, 3 }, { -3, -2, -1, 1, 3 },
                { -3, -2, -1, 1, 2, 3 }, { -4, -3, -2, -1, 1, 2, 3 }, { -4, -3, -2, -1, 1, 2, 3, 4 },
            };
            if (o.key == L"taa" && x == 0)
                return T(L"Off", L"Désactivé");
            if (n < 2 || n > 8)
                return ShowValue(v);
            return LevelWord(ladders[n][at]);
        }
        default:
            return ShowValue(v);
        }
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
    // Output goes to Content\logs\VI-SP.log (VI-MP.log for VI-MP), written anew.
    // VI-MP plays with its own game program, Content\bin\VI-MP.exe: the same program as
    // VI-SP.exe under another name (VI-MP's title and icon), so both share the shader and
    // pipeline caches (Content\cache). Solo plays with VI-SP.exe.
    constexpr const wchar_t* kMpRunner = L"VI-MP.exe";   // in Content\bin (VI-MP's menus: VI-Browser.exe, in Content\App too)
    fs::path RunnerPath()
    {
        const fs::path bin = BinDir();
        if (IsMp() && fs::exists(bin / kMpRunner))
            return bin / kMpRunner;
        if (fs::exists(bin / L"VI-SP.exe"))
            return bin / L"VI-SP.exe";
        return fs::exists(bin / L"IVGame.exe") ? bin / L"IVGame.exe" : bin / L"larp.exe";
    }

    // VI-SP itself (VI-SP.exe or Content\bin\VI-MP.exe), not an older runner.
    bool IsViSp(const fs::path& runner) { return _wcsicmp(runner.filename().c_str(), L"VI-SP.exe") == 0 || _wcsicmp(runner.filename().c_str(), kMpRunner) == 0; }

    bool IsRunnerName(const wchar_t* exe) { return _wcsicmp(exe, L"VI-SP.exe") == 0 || _wcsicmp(exe, kMpRunner) == 0 || _wcsicmp(exe, L"IVGame.exe") == 0 || _wcsicmp(exe, L"larp.exe") == 0; }

    // The game: the runner this launcher started; else (a game already running, started by
    // VI-MP or the other launcher) the owner of a visible window whose program is the runner.
    // No list of every process is taken.
    // Launch Server.exe already running (started from its folder or by Host).
    bool ServerRunning()
    {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE)
            return false;
        PROCESSENTRY32W e{ sizeof(e) };
        bool found = false;
        for (BOOL ok = Process32FirstW(snap, &e); ok && !found; ok = Process32NextW(snap, &e))
            found = _wcsicmp(e.szExeFile, L"Launch Server.exe") == 0;
        CloseHandle(snap);
        return found;
    }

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
            // A runner in Content\bin only (an older VI-MP's menus were a VI-MP.exe too, beside Content).
            const bool runner = QueryFullProcessImageNameW(proc, 0, path, &n) && IsRunnerName(fs::path(path).filename().c_str()) &&
                                _wcsicmp(fs::path(path).parent_path().c_str(), BinDir().c_str()) == 0;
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

    // Windows' name, version and build, e.g. "Windows 11 Pro 25H2 (build 26200.7462)" (registry;
    // the product name still says 10 on Windows 11, so the build decides).
    std::wstring WindowsVersion()
    {
        const auto get = [](const wchar_t* value) {
            wchar_t text[256]{};
            DWORD size = sizeof(text);
            return RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", value, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS
                       ? std::wstring(text)
                       : std::wstring();
        };
        std::wstring product = get(L"ProductName"), build = get(L"CurrentBuild"), display = get(L"DisplayVersion");
        DWORD ubr = 0, size = sizeof(ubr);
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, nullptr, &ubr, &size);
        if (product.empty())
            product = L"Windows";
        if (_wtoi(build.c_str()) >= 22000)
            if (const auto at = product.find(L"Windows 10"); at != std::wstring::npos)
                product.replace(at, 10, L"Windows 11");
        return product + (display.empty() ? L"" : L" " + display) + L" (build " + build + L"." + std::to_wstring(ubr) + L")";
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
        s += L"RAM: " + std::to_wstring((m.ullTotalPhys + (1ull << 29)) >> 30) + L" GB\r\n";
        s += L"OS: " + WindowsVersion() + L"\r\n\r\n";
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
    // The benchmark's results, read from its files once the game has closed: g_benchReport, and the
    // report saved as text beside them. Shown on the results screen (Screen::Bench).
    void BuildBenchResults()
    {
        const std::wstring name = g_benchName;
        g_benchName.clear();
        const fs::path dir = BenchDir();
        std::ifstream in(dir / (name + L".results"));
        std::vector<std::pair<std::wstring, std::wstring>> r;
        for (std::string line; std::getline(in, line);)
            if (const auto eq = line.find('='); eq != std::string::npos)
                r.emplace_back(Widen(line.substr(0, eq)), Widen(line.substr(eq + 1)));
        g_benchOk = !r.empty();
        if (!g_benchOk)
        {
            g_benchReport = T(L"The benchmark did not finish: the game was closed before the end of the measure, so there are no results.",
                              L"Le benchmark n'est pas allé au bout : le jeu a été fermé avant la fin de la mesure, il n'y a donc pas de résultats.");
            return;
        }
        g_benchReport = BenchReport(r);
        g_benchScroll = 0;
        std::ofstream out(dir / (name + L".txt"), std::ios::binary | std::ios::trunc);
        const std::string utf8 = Narrow(g_benchReport);
        out.write("\xEF\xBB\xBF", 3);
        out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    }

    void MuteUntilInWorld(DWORD pid);
    bool Launch()
    {
        if (FindGamePid())
        {
            g_status = T(L"The game is already running.", L"Le jeu est déjà lancé.");
            return false;
        }
        UpdateGameDir();
        WriteOptions();
        const fs::path content = g_content, bin = BinDir();
        const fs::path runner = RunnerPath(), title = content / L"game_scarlett_master.exe";
        if (!fs::exists(runner) || !fs::exists(title))
        {
            g_status = fs::exists(runner) ? T(L"Game not found: put VI Launcher in the folder that holds Content with your game files.",
                                              L"Jeu introuvable : place VI Launcher dans le dossier qui contient Content avec les fichiers du jeu.")
                                          : T(L"Content\\App\\VI-SP.exe not found: install VI Launcher again.",
                                              L"Content\\App\\VI-SP.exe introuvable : réinstalle VI Launcher.");
            return false;
        }
        // VI-MP never touches the story: the game reads and writes saves-mp (VI-SP, VI_MODE=mp), a fresh copy
        // of VI-MP's generic save made here at each start.
        if (IsMp())
        {
            std::error_code se;
            const fs::path dataDir = content / L"data" / kTitleId;
            const fs::path story = dataDir / L"saves", mpSaves = dataDir / L"saves-mp";
            // VI-MP always starts from its own generic save, shipped by the setup (Content\App\mp\saves-default):
            // the same world for every player, and the player's story save never read or written.
            const fs::path from = bin / L"mp" / L"saves-default";
            (void)story;
            // Deleted by hand (or never installed): made again from the copy built into VI-MP (RCDATA 24, a zip),
            // unpacked by Windows' own tar.
            if (!fs::is_directory(from, se) || fs::is_empty(from, se))
                if (HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(24), RT_RCDATA))
                    if (HGLOBAL data = LoadResource(nullptr, res))
                    {
                        // In VI-MP's own cache (not the shared temp folder), extracted by Windows' own tar.exe
                        // by its full path (security review, finding 15).
                        const fs::path zipDir = g_content / L"cache" / L"vi-mp";
                        fs::create_directories(zipDir, se);
                        const fs::path zip = zipDir / L"vi-mp-save.zip";
                        {
                            std::ofstream out(zip, std::ios::binary | std::ios::trunc);
                            out.write(static_cast<const char*>(LockResource(data)), SizeofResource(nullptr, res));
                        }
                        fs::create_directories(from, se);
                        wchar_t system[MAX_PATH] = L"";
                        GetSystemDirectoryW(system, MAX_PATH);
                        const std::wstring tar = std::wstring(system) + L"\\tar.exe";
                        std::wstring cmd = L"\"" + tar + L"\" -xf \"" + zip.wstring() + L"\" -C \"" + from.wstring() + L"\"";
                        STARTUPINFOW si{ sizeof(si) };
                        PROCESS_INFORMATION pi{};
                        if (CreateProcessW(tar.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, system, &si, &pi))
                        {
                            WaitForSingleObject(pi.hProcess, 20000);
                            CloseHandle(pi.hThread);
                            CloseHandle(pi.hProcess);
                        }
                        fs::remove(zip, se);
                    }
            if (!fs::is_directory(from, se) || fs::is_empty(from, se))
            {
                g_status = T(L"VI-MP's save is missing (Content\\App\\mp\\saves-default): install VI-AIO again.",
                             L"La sauvegarde de VI-MP est absente (Content\\App\\mp\\saves-default) : réinstallez VI-AIO.");
                MessageBoxW(nullptr, g_status.c_str(), L"VI-MP", MB_OK | MB_ICONINFORMATION);
                return false;
            }
            fs::remove_all(mpSaves, se);
            fs::create_directories(mpSaves, se);
            fs::copy(from, mpSaves, fs::copy_options::recursive | fs::copy_options::overwrite_existing, se);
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
        const std::wstring P = IsViSp(runner) ? L"VI_" : L"LARP_";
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
        // Texture streaming fixes (Settings > Advanced): on is the runner's default, only an off one is passed.
        for (std::size_t f = 0; f < kEngineFixCount; ++f)
            if (!g_engineOn[f])
                vars.push_back(P + kEngineFixes[f].env + L"=0");
        // VI-SP: started from VI-MP (window title and icon).
        if (IsMp())
        {
            vars.push_back(L"VI_MODE=mp");
            vars.push_back(L"VI_SKIP_INTRO=1");   // VI-MP: no intro movie
        }
        // VI-MP in a server's lobby: VI-MP.asi joins the same server as the game (walking sync).
        if (IsMp() && !g_mpSession.empty() && !g_mpServer.empty())
        {
            vars.push_back(L"VI_MP_SERVER=" + g_mpServer);
            StatJoin(g_mpServer);   // achievements: a server joined
            vars.push_back(L"VI_MP_SESSION=" + g_mpSession);
            vars.push_back(L"VI_MP_SERVERKEY=" + g_mpServerKeyW);
            vars.push_back(L"VI_MP_FILES=" + FilesDir().wstring());   // the resources' downloaded files (LoadResourceFile)   // the game's connection must reach the same server (finding 1)
            vars.push_back(L"VI_MP_NAME=" + g_playerName);
            // The server's loading screen, drawn by VI-SP while the game loads.
            vars.push_back(L"VI_LOADING_TITLE=" + g_lobbyName);
            if (!g_srvLoading.text.empty())
                vars.push_back(L"VI_LOADING_TEXT=" + g_srvLoading.text);
            if (!g_srvLoading.discord.empty())
                vars.push_back(L"VI_LOADING_DISCORD=" + g_srvLoading.discord);
            std::error_code noFile;
            if (!g_srvLoading.image.empty() && fs::exists(ServerFile(g_srvLoading.image, L".bmp"), noFile))
                vars.push_back(L"VI_LOADING_IMAGE=" + ServerFile(g_srvLoading.image, L".bmp").wstring());
        }
        // Show FPS (Settings): the runner's small performance line (rate, frame time, 1 % low), top right.
        if (g_benchName.size())
        {
            // Benchmark (Settings): VI-SP records the play for g_benchMinutes, writes its figures
            // into Content\data\benchmark and closes the game; the performance panel shows meanwhile.
            vars.push_back(L"VI_BENCHMARK=" + std::to_wstring(g_benchMinutes * 60));
            vars.push_back(L"VI_BENCHMARK_OUT=" + BenchDir().wstring());
            vars.push_back(L"VI_BENCHMARK_NAME=" + g_benchName);
            vars.push_back(P + L"PERF_OVERLAY=medium");
            vars.push_back(P + L"PANEL_CORNER=top-right");
        }
        else if (g_debug)
        {
            // Debug mode: the full performance panel from the start (F9 changes its size).
            vars.push_back(P + L"PERF_OVERLAY=medium");
            vars.push_back(P + L"PANEL_CORNER=top-right");
        }
        else if (g_fps)
        {
            vars.push_back(P + L"PERF_OVERLAY=mini");
            vars.push_back(P + L"PANEL_CORNER=top-right");
        }
        // Mods off (solo; VI-MP never loads them).
        if (!g_mods || IsMp())
            vars.push_back(P + L"NO_MODS=1");
        // Logs off: only errors are even formatted (a little less work per frame).
        if (!g_logs && !g_debug)
            vars.push_back(P + L"LOG=error");
        // The loading screen's language (VI-SP).
        vars.push_back(std::wstring(L"VI_LANG=") + LangCode());
        std::sort(vars.begin(), vars.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
        std::wstring block;
        for (const std::wstring& v : vars)
        {
            block += v;
            block += L'\0';
        }
        block += L'\0';

        std::wstring cmd = L"\"" + runner.wstring() + L"\" run \"" + title.wstring() + L"\" --execute";
        if (IsMp())
            MenuMusicStop();   // the game has its own music
        if (IsMp())
            LayerLog(L"launch " + runner.filename().wstring() + L", server " + (g_mpServer.empty() ? L"-" : g_mpServer) + L", session " + (g_mpSession.empty() ? L"no" : L"yes"));
        if (g_seriesS)
            cmd += L" --console series-s";
        cmd += L" --stream-budget " + Budget();
        // No -skipToIIS: the intro video plays (VI-SP shows it after its loading screen).

        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        // Logs off (Settings > Advanced): the runner's output goes nowhere; its crash reports
        // still go to Content\data\<title>\crashes.log.
        HANDLE log = (g_logs || g_debug) ? CreateFileW((content / L"logs" / RunLogName()).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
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
        if (IsMp())
            MuteUntilInWorld(pi.dwProcessId);
        return true;
    }

    // VI-MP: the game's own sounds (its loading screen's music) are muted while the server's loading
    // screen covers it; on again once the player is in the world (VI-MP's mod sets "Local\VI-MP.InWorld"),
    // or after 5 minutes at most. A thread of its own, through Windows' audio sessions of the game.
    void SetGameMute(DWORD pid, bool mute)
    {
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioSessionEnumerator> sessions;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
            FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(manager.GetAddressOf()))) ||
            FAILED(manager->GetSessionEnumerator(&sessions)))
            return;
        int count = 0;
        sessions->GetCount(&count);
        for (int i = 0; i < count; ++i)
        {
            ComPtr<IAudioSessionControl> control;
            ComPtr<IAudioSessionControl2> control2;
            ComPtr<ISimpleAudioVolume> volume;
            DWORD owner = 0;
            if (FAILED(sessions->GetSession(i, &control)) || FAILED(control.As(&control2)) || FAILED(control2->GetProcessId(&owner)) || owner != pid)
                continue;
            if (SUCCEEDED(control.As(&volume)))
                volume->SetMute(mute ? TRUE : FALSE, nullptr);
        }
    }
    void MuteUntilInWorld(DWORD pid)
    {
        if (HANDLE t = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD
        {
            const DWORD pid = static_cast<DWORD>(reinterpret_cast<UINT_PTR>(p));
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            HANDLE game = OpenProcess(SYNCHRONIZE, FALSE, pid);
            const ULONGLONG until = GetTickCount64() + 5 * 60 * 1000;
            for (;;)
            {
                HANDLE world = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\VI-MP.InWorld");
                const bool in = world && WaitForSingleObject(world, 0) == WAIT_OBJECT_0;
                if (world)
                    CloseHandle(world);
                if (in || GetTickCount64() > until || (game && WaitForSingleObject(game, 0) == WAIT_OBJECT_0))
                    break;
                SetGameMute(pid, true);   // its sessions appear as it starts its sounds
                Sleep(200);
            }
            Sleep(800);   // the cover fades first
            SetGameMute(pid, false);
            if (game)
                CloseHandle(game);
            CoUninitialize();
            return 0;
        }, reinterpret_cast<LPVOID>(static_cast<UINT_PTR>(pid)), 0, nullptr))
            CloseHandle(t);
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
        int focusTries = 0;   // tries to bring the game back in front before Enter (a click elsewhere)
    } g_splash;

    void ReadPlayLog()
    {
        const fs::path path = g_content / L"logs" / RunLogName();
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
        if (IsMp() && g_serverCover)
            DrawCover(mem, c, g_serverCover);
        else if (g_loading || g_background)
            DrawCover(mem, c, g_loading ? g_loading : g_background);
        else
            Backdrop(mem, c, 0);
        const int cy = c.bottom - 60;
        if (IsMp() && !g_lobbyName.empty())
        {
            // VI-MP: the joined server, its line and its Discord, top left.
            SelectObject(mem, g_font.play);
            ShadowText(mem, g_lobbyName, RECT{ 68, 54, c.right - 68, 110 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            SelectObject(mem, g_font.normal);
            int y = 116;
            for (const std::wstring& line : { g_srvLoading.text, g_srvLoading.discord.empty() ? std::wstring() : L"Discord : " + g_srvLoading.discord })
                if (!line.empty())
                {
                    ShadowText(mem, line, RECT{ 70, y, c.right - 68, y + 30 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    y += 32;
                }
        }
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
            ShadowText(mem, T(L"Compiling shaders, please wait. This may take a while.", L"Compilation des shaders, veuillez patienter. Cela peut prendre un moment."),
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
                    // (VI-MP: the server's music goes on until the player is in the world: VI-SP's cover says when.)
                    g_splash.autoConfirmAt = now + 1200;   // then the cover fades
                }
                else if (++g_splash.focusTries <= 60)
                {
                    // The game does not have the focus (a click elsewhere, the window moved): it is brought back
                    // in front and Enter is tried again in half a second, for up to 30 s. Before, the cover gave
                    // up at once and the game stayed on its profile screen (2026-12-13 test).
                    keybd_event(VK_MENU, 0, 0, 0);   // lets this process give the focus (Windows' foreground rule)
                    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
                    ShowWindow(game, SW_RESTORE);
                    SetForegroundWindow(game);
                    g_splash.autoConfirmAt = now + 500;
                }
                else
                {
                    // Still not in front after 30 s: the cover says "Play" with the player's key instead, and
                    // the player's own press goes on.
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
                // Over the game only: its window's inside when it is a window (else its screen), and only
                // while the game is in front: another program brought in front (or the game minimised)
                // hides the cover, so the player can do something else while the shaders compile.
                HWND front = GetForegroundWindow();
                DWORD frontPid = 0;
                GetWindowThreadProcessId(front, &frontPid);
                const bool gameInFront = !game || frontPid == g_splash.gamePid || front == hwnd;
                if (!gameInFront || (game && IsIconic(game)))
                {
                    if (IsWindowVisible(hwnd))
                        ShowWindow(hwnd, SW_HIDE);
                }
                else
                {
                    RECT target{};
                    if (game && (GetWindowLongPtrW(game, GWL_STYLE) & WS_CAPTION))
                    {
                        GetClientRect(game, &target);
                        MapWindowPoints(game, nullptr, reinterpret_cast<POINT*>(&target), 2);
                    }
                    else
                    {
                        MONITORINFO mi{ sizeof(mi) };
                        GetMonitorInfoW(MonitorFromWindow(game ? game : hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
                        target = mi.rcMonitor;
                    }
                    if (!IsWindowVisible(hwnd))
                        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                    SetWindowPos(hwnd, HWND_TOPMOST, target.left, target.top, target.right - target.left, target.bottom - target.top, SWP_NOACTIVATE);
                }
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
        {
            // Already written (VI-SP may be playing it): kept only if its bytes are ours, not only its
            // size (security review, finding 20).
            std::ifstream in(music, std::ios::binary);
            const std::string have((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (have.size() == SizeofResource(nullptr, res) && std::memcmp(have.data(), LockResource(data), have.size()) == 0)
                return music;
        }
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
        if (const fs::path music = IsMp() && !ServerMusicFile().empty() ? ServerMusicFile() : ExtractMusic(); !music.empty())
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
    enum class Act { None, Up, Down, Left, Right, Ok, Back, PrevTab, NextTab };   // tabs: VI-MP's side bar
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
        if (fire & XINPUT_GAMEPAD_LEFT_SHOULDER) return Act::PrevTab;
        if (fire & XINPUT_GAMEPAD_RIGHT_SHOULDER) return Act::NextTab;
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
        case VK_PRIOR: return Act::PrevTab;
        case VK_NEXT: return Act::NextTab;
        default: return Act::None;
        }
    }

    // --- Common drawing: title, bottom hints, status -----------------------------------
    void DrawTitle(HDC dc, const wchar_t* text, int cx, int y, HFONT font = nullptr)
    {
        SelectObject(dc, font ? font : g_font.title);
        SIZE size{};
        GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &size);
        const int x = cx - size.cx / 2;
        SetBkMode(dc, TRANSPARENT);
        // The letters filled with the pink-to-purple gradient. No offset shadow: it showed through the
        // letters' holes (two dark squares in the P of VI-MP), and the background is dark enough now.
        BeginPath(dc);
        TextOutW(dc, x, y, text, static_cast<int>(wcslen(text)));
        EndPath(dc);
        // Winding: the font draws some letters as overlapping shapes (the P's stem and loop); the
        // default alternate fill left their overlap empty (two dark squares in the P).
        const int fill = SetPolyFillMode(dc, WINDING);
        SelectClipPath(dc, RGN_COPY);
        SetPolyFillMode(dc, fill);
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
            // Like the game's own menus: the key (a white cap or the pad's button), then its action in
            // condensed capitals; no box around it. The mouse over it turns the action pink.
            std::wstring label = labels[i];
            CharUpperBuffW(label.data(), static_cast<DWORD>(label.size()));
            SelectObject(dc, g_font.glyph);
            const int gw = DrawGlyph(dc, 0, 0, i == 1, false);
            const int tw = TextWidth(dc, g_font.tab, label);
            const int w = gw + 10 + tw + 6;
            const RECT r{ x - w, y, x, y + h };
            g_hint[i] = r;
            const bool hot = PtInRect(&r, g_mouse) != 0;
            SelectObject(dc, g_font.glyph);
            DrawGlyph(dc, r.left, (r.top + r.bottom) / 2, i == 1);
            SelectObject(dc, g_font.tab);
            ShadowText(dc, label, RECT{ r.left + gw + 10, r.top, r.right, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, hot ? kSoftPink : kWhite);
            x = r.left - 26;
        }
        if (!g_status.empty() && !(IsMp() && g_downloadShare >= 0.0f))   // a download: its own card (PaintDownload)
        {
            // VI-MP: right of the footer's line (version, music), against the hints, so they never overlap.
            SelectObject(dc, g_font.normal);
            const RECT line = IsMp() ? RECT{ 520, y, x - 20, y + h } : RECT{ 40, y, x - 20, y + h };
            ShadowText(dc, g_status, line, (IsMp() ? DT_RIGHT : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, RGB(255, 225, 240));
        }
    }

    // A box blur of radius r over a 32-bit image, across then down (three times: close to a Gaussian).
    void BlurPixels(std::uint32_t* px, int w, int h, int r)
    {
        if (r <= 0 || w <= 0 || h <= 0)
            return;
        std::vector<std::uint32_t> line(std::max(w, h));
        auto pass = [&](int count, int length, auto at) {
            for (int k = 0; k < count; ++k)
            {
                for (int i = 0; i < length; ++i)
                    line[i] = *at(k, i);
                int sum[3] = {};
                auto add = [&](int i, int sign) {
                    const std::uint32_t p = line[std::clamp(i, 0, length - 1)];
                    sum[0] += sign * static_cast<int>(p & 255);
                    sum[1] += sign * static_cast<int>((p >> 8) & 255);
                    sum[2] += sign * static_cast<int>((p >> 16) & 255);
                };
                for (int i = -r; i <= r; ++i)
                    add(i, 1);
                const int n = 2 * r + 1;
                for (int i = 0; i < length; ++i)
                {
                    *at(k, i) = 0xFF000000u | (static_cast<std::uint32_t>(sum[2] / n) << 16) | (static_cast<std::uint32_t>(sum[1] / n) << 8) | static_cast<std::uint32_t>(sum[0] / n);
                    add(i + r + 1, 1);
                    add(i - r, -1);
                }
            }
        };
        for (int it = 0; it < 3; ++it)
        {
            pass(h, w, [&](int y, int x) { return px + y * w + x; });
            pass(w, h, [&](int x, int y) { return px + y * w + x; });
        }
    }

    // The background, cover-fit, kept at the screen's pixels (made again when the size changes).
    // Two cached frames: the sharp one (the menu's tiles) and the soft one (blurred and darker, behind
    // the panels of the other screens).
    HBITMAP g_bgFrame[2] = {};
    SIZE g_bgSize[2]{};

    void DrawBackground(HDC dc, const RECT& client, bool soft)
    {
        HBITMAP& frame = g_bgFrame[soft ? 1 : 0];
        SIZE& size = g_bgSize[soft ? 1 : 0];
        const DeviceBox dev = ToDevice(dc, client);
        if (!frame || size.cx != dev.w || size.cy != dev.h)
        {
            if (frame)
                DeleteObject(frame);
            frame = CreateCompatibleBitmap(dc, dev.w, dev.h);
            size = { dev.w, dev.h };
            HDC mem = CreateCompatibleDC(dc);
            HGDIOBJ old = SelectObject(mem, frame);
            const RECT all{ 0, 0, dev.w, dev.h };
            HBRUSH b = CreateSolidBrush(RGB(10, 8, 16));
            FillRect(mem, &all, b);
            DeleteObject(b);
            if (IsMp() && g_background)
            {
                // VI-MP: its own violet sky with palms (RCDATA 23), as it is: the game's menus' look.
                DrawCover(mem, all, g_background);
            }
            else if (soft)
            {
                // Blurred: drawn at a quarter of the size (smoothly), blurred there, then brought back
                // to full size with a bilinear filter: soft, no blocks.
                const int sw = std::max(1, dev.w / 4), sh = std::max(1, dev.h / 4);
                BITMAPINFO bi{};
                bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
                bi.bmiHeader.biWidth = sw;
                bi.bmiHeader.biHeight = -sh;
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                void* bits = nullptr;
                HBITMAP tiny = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
                BITMAPINFO bf = bi;
                bf.bmiHeader.biWidth = dev.w;
                bf.bmiHeader.biHeight = -dev.h;
                void* fullBits = nullptr;
                HBITMAP big = CreateDIBSection(dc, &bf, DIB_RGB_COLORS, &fullBits, nullptr, 0);
                if (tiny && big)
                {
                    HDC tdc = CreateCompatibleDC(dc);
                    HGDIOBJ told = SelectObject(tdc, tiny);
                    const RECT lowRes{ 0, 0, sw, sh };
                    if (g_background)
                        DrawCover(tdc, lowRes, g_background);
                    else
                        Backdrop(tdc, lowRes, 0);
                    GdiFlush();
                    auto* sp = static_cast<std::uint32_t*>(bits);
                    BlurPixels(sp, sw, sh, std::max(3, sw / 70));
                    auto* dp = static_cast<std::uint32_t*>(fullBits);
                    for (int y = 0; y < dev.h; ++y)
                    {
                        const float fy = std::clamp((y + 0.5f) * sh / dev.h - 0.5f, 0.0f, sh - 1.0f);
                        const int y0 = static_cast<int>(fy), y1 = std::min(y0 + 1, sh - 1);
                        const float ty = fy - y0;
                        for (int x = 0; x < dev.w; ++x)
                        {
                            const float fx = std::clamp((x + 0.5f) * sw / dev.w - 0.5f, 0.0f, sw - 1.0f);
                            const int x0 = static_cast<int>(fx), x1 = std::min(x0 + 1, sw - 1);
                            const float tx = fx - x0;
                            const std::uint32_t p00 = sp[y0 * sw + x0], p01 = sp[y0 * sw + x1], p10 = sp[y1 * sw + x0], p11 = sp[y1 * sw + x1];
                            std::uint32_t out = 0xFF000000u;
                            for (int c = 0; c < 24; c += 8)
                            {
                                const float top = ((p00 >> c) & 255) * (1 - tx) + ((p01 >> c) & 255) * tx;
                                const float bottom = ((p10 >> c) & 255) * (1 - tx) + ((p11 >> c) & 255) * tx;
                                out |= static_cast<std::uint32_t>(top * (1 - ty) + bottom * ty + 0.5f) << c;
                            }
                            dp[y * dev.w + x] = out;
                        }
                    }
                    // A light blur at full size: the bilinear steps leave no faint grid.
                    BlurPixels(dp, dev.w, dev.h, std::max(2, dev.w / 600));
                    HDC fdc = CreateCompatibleDC(dc);
                    HGDIOBJ fold = SelectObject(fdc, big);
                    BitBlt(mem, 0, 0, dev.w, dev.h, fdc, 0, 0, SRCCOPY);
                    SelectObject(fdc, fold);
                    DeleteDC(fdc);
                    SelectObject(tdc, told);
                    DeleteDC(tdc);
                }
                if (tiny)
                    DeleteObject(tiny);
                if (big)
                    DeleteObject(big);
                BlendRect(mem, all, RGB(9, 7, 15), 170);
            }
            else
            {
                if (g_background)
                    DrawCover(mem, all, g_background);
                else
                    Backdrop(mem, all, 0);
                BlendRect(mem, all, RGB(10, 8, 18), 150);   // darker: the tiles' pictures stand out
            }
            // Darker top (the title) and bottom (the hints), and darker sides (in screen pixels).
            const int k = std::max(1, static_cast<int>(dev.w * 1000 / std::max<LONG>(1, client.right)));   // per mille: layout units to pixels
            auto U = [&](int v) { return v * k / 1000; };
            if (!(IsMp() && g_background))
            {
                BlendGradient(mem, RECT{ 0, 0, dev.w, U(150) }, RGB(8, 6, 14), RGB(8, 6, 14), 150, 0, 1.0f, true);
                BlendGradient(mem, RECT{ 0, dev.h - U(240), dev.w, dev.h }, RGB(8, 6, 14), RGB(8, 6, 14), 0, 190, 1.3f, true);
                BlendGradient(mem, RECT{ 0, 0, U(220), dev.h }, RGB(8, 6, 14), RGB(8, 6, 14), 120, 0, 1.2f);
                BlendGradient(mem, RECT{ dev.w - U(220), 0, dev.w, dev.h }, RGB(8, 6, 14), RGB(8, 6, 14), 0, 120, 1.0f / 1.2f);
            }
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        HDC mem = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(mem, frame);
        XFORM saved{};
        const bool advanced = GetGraphicsMode(dc) == GM_ADVANCED;
        if (advanced)
        {
            GetWorldTransform(dc, &saved);
            ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
        }
        BitBlt(dc, dev.x, dev.y, dev.w, dev.h, mem, 0, 0, SRCCOPY);
        if (advanced)
            SetWorldTransform(dc, &saved);
        SelectObject(mem, old);
        DeleteDC(mem);
    }

    // A panel: near-opaque dark, a hairline border, a pink-to-purple line on top.
    void Panel(HDC dc, const RECT& r)
    {
        // 1.3.0, the menus' concept: a dark violet see-through card with slightly rounded corners and a
        // hairline edge (VI Launcher and VI-MP alike).
        FillBox(dc, r, 6, IsMp() ? kCard : RGB(24, 12, 32), static_cast<BYTE>(IsMp() ? 150 : 205));
        BoxOutline(dc, r, 6, kWhite, 24, 1);
    }

    // A card's title (1.3.0, the menus' concept): condensed white capitals and a thin pink line under
    // them that fades out to the right ("PLAYER PROFILE", "FRIENDS LIST"...). r: the title's 20 px band.
    void SectionTitle(HDC dc, const std::wstring& text, const RECT& r, UINT format)
    {
        std::wstring up = text;
        CharUpperBuffW(up.data(), static_cast<DWORD>(up.size()));
        SelectObject(dc, g_font.tab);
        PlainText(dc, up, RECT{ r.left, r.top - 7, r.right, r.bottom + 3 }, format, kWhite);
        if ((format & (DT_CENTER | DT_RIGHT)) == 0)
            BlendGradient(dc, RECT{ r.left, r.bottom + 5, r.right, r.bottom + 7 }, RGB(240, 110, 170), RGB(170, 80, 220), 230, 0);
    }

    // A small label: upper case, spaced letters, muted. In the accent pink it is a card's title
    // (SectionTitle: the 1.3.0 style), so every card of VI Launcher and VI-MP has the same heading.
    void Label(HDC dc, const std::wstring& text, RECT r, UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE, COLORREF colour = kMuted)
    {
        if (colour == kSoftPink)
        {
            SectionTitle(dc, text, r, format);
            return;
        }
        SelectObject(dc, g_font.tiny);
        std::wstring up = text;
        CharUpperBuffW(up.data(), static_cast<DWORD>(up.size()));
        SetTextCharacterExtra(dc, 1);
        PlainText(dc, up, r, format, colour);
        SetTextCharacterExtra(dc, 0);
    }

    // A thin line across (between rows).
    void Rule(HDC dc, int left, int right, int y, BYTE alpha = 18)
    {
        BlendRect(dc, RECT{ left, y, right, y + 1 }, kWhite, alpha);
    }

    // A flat button: dark with a hairline border; the primary one in the accent gradient.
    void Button(HDC dc, const RECT& r, const std::wstring& label, HFONT font, bool primary, float hover, float press)
    {
        if (IsMp())
        {
            // 1.3.0 (the concept): the main action white with dark condensed capitals, the others dark
            // violet with a light edge (pink under the mouse).
            std::wstring up = label;
            CharUpperBuffW(up.data(), static_cast<DWORD>(up.size()));
            if (primary)
            {
                FillBox(dc, r, 5, RGB(250, 246, 252), static_cast<BYTE>(235 + 20 * hover));
                if (hover > 0.01f)
                    BoxOutline(dc, r, 5, kPink, static_cast<BYTE>(220 * hover), 2);
            }
            else
            {
                FillBox(dc, r, 5, kTabOff, static_cast<BYTE>(190 + 50 * hover));
                BoxOutline(dc, r, 5, hover > 0.01f ? kSoftPink : kWhite, static_cast<BYTE>(80 + 140 * hover), 1);
            }
            if (press > 0.01f)
                FillBox(dc, r, 5, RGB(0, 0, 0), static_cast<BYTE>(60 * press));
            SelectObject(dc, font == g_font.play || font == g_font.head ? font : g_font.tab);
            PlainText(dc, up, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, primary ? kTabOnText : kWhite);
            return;
        }
        if (primary)
        {
            SoftShadow(dc, r, 0, 10, 5, static_cast<BYTE>(110 + 60 * hover));
            BoxShape(dc, r, 0, kPink, kPurple, static_cast<BYTE>(225 + 30 * hover), static_cast<BYTE>(205 + 50 * hover));
            BlendRect(dc, RECT{ r.left, r.top, r.right, r.top + 1 }, kWhite, static_cast<BYTE>(60 + 60 * hover));
        }
        else
        {
            FillBox(dc, r, 0, kWhite, static_cast<BYTE>(10 + 16 * hover));
            if (hover > 0.01f)
                BoxShape(dc, r, 0, kPink, kPurple, static_cast<BYTE>(190 * hover), static_cast<BYTE>(150 * hover));
            BoxOutline(dc, r, 0, kWhite, static_cast<BYTE>(38 + 60 * hover), 1);
        }
        if (press > 0.01f)
            FillBox(dc, r, 0, RGB(0, 0, 0), static_cast<BYTE>(80 * press));
        SelectObject(dc, font);
        ShadowText(dc, label, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // A pill (1.3.0, the concept): a small rounded box with condensed capitals, white with dark letters
    // when on, dark violet with a light edge when off (the server list's lists and filters, tags).
    int PillWidth(HDC dc, const std::wstring& text)
    {
        std::wstring up = text;
        CharUpperBuffW(up.data(), static_cast<DWORD>(up.size()));
        return TextWidth(dc, g_font.head, up) + 28;
    }
    void Pill(HDC dc, const RECT& r, const std::wstring& text, bool on, bool hot)
    {
        std::wstring up = text;
        CharUpperBuffW(up.data(), static_cast<DWORD>(up.size()));
        if (on)
            FillBox(dc, r, 5, RGB(250, 246, 252), 250);
        else
        {
            FillBox(dc, r, 5, kTabOff, static_cast<BYTE>(hot ? 235 : 185));
            BoxOutline(dc, r, 5, hot ? kSoftPink : kWhite, static_cast<BYTE>(hot ? 200 : 70), 1);
        }
        SelectObject(dc, g_font.head);
        PlainText(dc, up, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, on ? kTabOnText : kTabText);
    }

    // A text field: dark, with a border that lights up when it has the focus.
    void Field(HDC dc, const RECT& r, bool focus)
    {
        FillBox(dc, r, 0, RGB(0, 0, 0), 110);
        BoxOutline(dc, r, 0, focus ? kPink : kWhite, static_cast<BYTE>(focus ? 230 : 45), 1);
        if (focus)
            BlendRect(dc, RECT{ r.left, r.bottom - 2, r.right, r.bottom }, kPink, 255);
    }

    // A tile: its image in a square card over a soft shadow, darker when not selected; when it is,
    // a pink-to-purple glow and outline.
    constexpr float kTileRadius = 0, kPillRadius = 0, kPanelRadius = 0, kButtonRadius = 0;   // square corners: the VI look

    // picture: a picture of its own (VI-MP's cards, cache slots 4 and 5), else the tile's.
    void DrawTile(HDC dc, const RECT& base, int imageIndex, float fx, float fy, float zoom, const std::wstring& label, const std::wstring& sub,
                  const Anim& a, HFONT labelFont, const Image* picture = nullptr)
    {
        constexpr int kMargin = 6;
        // VI-MP (big screens): the tiles keep their size (their shadows and glows are then made once).
        const int grow = IsMp() ? 0 : std::clamp(static_cast<int>(a.hover * 5.0f - a.press * 5.0f), -kMargin, kMargin);
        const RECT r{ base.left - grow, base.top - grow, base.right + grow, base.bottom + grow };
        SoftShadow(dc, r, kTileRadius, 16, 10, static_cast<BYTE>(150 + 60 * a.hover));
        if (a.hover > 0.01f)
            BoxShape(dc, RECT{ r.left - 14, r.top - 14, r.right + 14, r.bottom + 14 }, 0, kPink, kPurple,
                       static_cast<BYTE>(70 * a.hover), static_cast<BYTE>(70 * a.hover), false, 0, 28);
        BoxLayer layer(dc, r);
        HDC out = dc;   // the tile's own pixels go to its layer, the rest to dc
        dc = layer.dc ? layer.dc : out;
        // The picture is scaled once (smoothly), at the screen's pixels and the tile's largest size,
        // and kept; each frame copies its centre at the current size (a slight zoom), unscaled.
        const int slot = picture ? 4 + (imageIndex & 1) : imageIndex;
        static HBITMAP cache[6] = {};
        static SIZE cacheSize[6] = {};
        const DeviceBox fullBox = ToDevice(out, RECT{ base.left - kMargin, base.top - kMargin, base.right + kMargin, base.bottom + kMargin });
        const SIZE full{ fullBox.w, fullBox.h };
        if (!cache[slot] || cacheSize[slot].cx != full.cx || cacheSize[slot].cy != full.cy)
        {
            if (cache[slot])
                DeleteObject(cache[slot]);
            cache[slot] = CreateCompatibleBitmap(out, full.cx, full.cy);
            cacheSize[slot] = full;
            HDC mem = CreateCompatibleDC(out);
            HGDIOBJ old = SelectObject(mem, cache[slot]);
            const RECT all{ 0, 0, full.cx, full.cy };
            if (picture && *picture)
                DrawCover(mem, all, *picture);
            else if (g_tileImage[imageIndex])
                DrawCover(mem, all, g_tileImage[imageIndex]);
            else if (g_background)
                DrawCover(mem, all, g_background, fx, fy, zoom);
            else
                Backdrop(mem, all, imageIndex + 1);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        {
            HDC mem = CreateCompatibleDC(out);
            HGDIOBJ old = SelectObject(mem, cache[slot]);
            const DeviceBox at = ToDevice(dc, r);
            const int off = static_cast<int>((kMargin - grow) * fullBox.s);
            XFORM saved{};
            const bool advanced = GetGraphicsMode(dc) == GM_ADVANCED;
            if (advanced)
            {
                GetWorldTransform(dc, &saved);
                ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
            }
            BitBlt(dc, at.x, at.y, std::min<int>(at.w, full.cx - off), std::min<int>(at.h, full.cy - off), mem, off, off, SRCCOPY);
            if (advanced)
                SetWorldTransform(dc, &saved);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        BlendRect(dc, r, RGB(14, 6, 22), static_cast<BYTE>(std::clamp(90.0f * (1.0f - a.hover) + 60.0f * a.press, 0.0f, 255.0f)));
        const int h = r.bottom - r.top;
        BlendGradient(dc, RECT{ r.left, r.top + h * 2 / 5, r.right, r.bottom }, RGB(16, 6, 26), RGB(16, 6, 26), 0, 210, 1.3f, true);
        // A thin light along the top edge, like glass.
        BlendGradient(dc, RECT{ r.left, r.top, r.right, r.top + 40 }, kWhite, kWhite, 28, 0, 1.0f, true);
        SelectObject(dc, labelFont);
        const int bottom = r.bottom - (sub.empty() ? 18 : 62);
        ShadowText(dc, label, RECT{ r.left + 26, r.top, r.right - 20, bottom }, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);
        if (!sub.empty())
        {
            const int tw = TextWidth(dc, g_font.normal, sub);
            SelectObject(dc, g_font.normal);
            ShadowText(dc, sub, RECT{ r.left + 26, r.bottom - 54, r.left + 26 + tw + 8, r.bottom - 22 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, RGB(225, 218, 236));
        }
        // An accent under the label of the selected tile.
        if (a.hover > 0.01f)
        {
            const int y = r.bottom - (sub.empty() ? 12 : 60);
            BoxShape(dc, RECT{ r.left + 26, y, r.left + 26 + static_cast<int>(70 * a.hover), y + 4 }, 0, kPink, kPurple, 255, 255);
        }
        layer.End(kTileRadius);
        dc = out;
        if (a.hover > 0.01f)
        {
            BoxShape(dc, r, kTileRadius, kPink, kPurple, static_cast<BYTE>(255 * a.hover), static_cast<BYTE>(255 * a.hover), false, 3);
            BoxOutline(dc, RECT{ r.left + 3, r.top + 3, r.right - 3, r.bottom - 3 }, 0, kWhite, static_cast<BYTE>(110 * a.hover), 1);
        }
    }

    // --- Keyboard (VI Launcher Settings > Keyboard): the keys of controls.ini ---------------------
    // VI-SP reads Content\controls.ini (then Content\data\7952987A\, then the runner's folder): the
    // launcher reads and writes the first of them that exists, else Content\controls.ini. Its F10
    // Controls tab edits the same file. "profile = classic" (the default, or no file) is the Classic PC
    // layout; a key changed here writes the whole layout once and makes it "custom", as F10 does.
    struct KeyBind { const char* key; const wchar_t* en; const wchar_t* fr; };
    const KeyBind kKeyBinds[] = {
        { "move_up", L"Move forward", L"Avancer" },
        { "move_down", L"Move back", L"Reculer" },
        { "move_left", L"Move left", L"Aller à gauche" },
        { "move_right", L"Move right", L"Aller à droite" },
        { "crouch", L"Run", L"Courir" },
        { "walk", L"Walk", L"Marcher" },
        { "sprint", L"Jump / Handbrake", L"Sauter / Frein à main" },
        { "reload", L"Crouch / Back", L"S'accroupir / Retour" },
        { "jump", L"Melee", L"Corps à corps" },
        { "enter_vehicle", L"Enter vehicle / Interact", L"Monter en véhicule / Interagir" },
        { "aim_key", L"Aim (key)", L"Viser (touche)" },
        { "shoot_key", L"Shoot (key)", L"Tirer (touche)" },
        { "weapon_wheel", L"Weapon wheel", L"Roue des armes" },
        { "cover", L"Cover", L"Se mettre à couvert" },
        { "look_behind", L"Look behind", L"Regarder derrière" },
        { "focus", L"Focus", L"Concentration" },
        { "view", L"Change view", L"Changer de vue" },
        { "dpad_up", L"Phone (D-pad up)", L"Téléphone (croix haut)" },
        { "horn", L"Horn", L"Klaxon" },
        { "headlights", L"Headlights", L"Phares" },
        { "radio_wheel", L"Radio", L"Radio" },
        { "pause", L"Pause", L"Pause" },
        { "map", L"Map", L"Carte" },
    };
    constexpr std::size_t kKeyBindCount = sizeof(kKeyBinds) / sizeof(kKeyBinds[0]);
    // VI-SP's Classic PC layout (CLASSIC_PRESET in its gameinput\mouse.rs): written whole on the first change.
    const std::pair<const char*, const char*> kClassicKeys[] = {
        { "move_up", "W" }, { "move_down", "S" }, { "move_left", "A" }, { "move_right", "D" }, { "walk", "G" },
        { "sprint", "SPACE" }, { "jump", "B" }, { "crouch", "SHIFT" }, { "reload", "CTRL" }, { "enter_vehicle", "F, E" },
        { "interact", "none" }, { "weapon_wheel", "TAB" }, { "cover", "Q, MOUSE3" }, { "look_behind", "C" }, { "focus", "CAPSLOCK" },
        { "confirm", "ENTER" }, { "cancel", "BACKSPACE" }, { "view", "V, M" }, { "menu", "ESC" }, { "pause", "P" }, { "map", "none" },
        { "dpad_up", "UP, T" }, { "dpad_down", "DOWN" }, { "dpad_left", "LEFT" }, { "dpad_right", "RIGHT" }, { "aim_key", "Z" },
        { "shoot_key", "X" }, { "handbrake", "SPACE" }, { "right_stick_mouse", "ALT" }, { "horn", "G" }, { "radio_wheel", "Q" },
        { "headlights", "H" }, { "left_stick_drag", "MOUSE4" }, { "right_stick_drag", "R, MOUSE5" },
        { "flight_throttle_up", "W, NUMADD" }, { "flight_throttle_down", "S, NUMSUBTRACT" }, { "flight_yaw_left", "A, NUM7" },
        { "flight_yaw_right", "D, NUM9" }, { "flight_pitch_down", "NUM8, I" }, { "flight_pitch_up", "NUM5, K" },
        { "flight_roll_left", "NUM4, J" }, { "flight_roll_right", "NUM6, L" }, { "flight_fire", "SPACE, NUM0" }, { "flight_gear", "G" },
    };
    std::vector<std::string> g_ctlLines;   // controls.ini, each line without its ending
    fs::path g_ctlPath;
    int g_capture = -1;                     // the Keyboard row waiting for a key (index in kKeyBinds), -1 none
    bool g_swallowUp = false;               // a mouse button just taken as a key: its button-up does nothing

    fs::path ControlsFile()
    {
        std::error_code ec;
        for (const fs::path& p : { g_content / L"controls.ini", g_content / L"data" / L"7952987A" / L"controls.ini", BinDir() / L"controls.ini" })
            if (fs::exists(p, ec))
                return p;
        return g_content / L"controls.ini";
    }

    std::string LowerAscii(std::string t)
    {
        for (char& c : t)
            c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        return t;
    }

    // The line of `key` (aliases aside: the launcher writes the canonical names), or -1.
    int ControlLine(const std::string& key)
    {
        for (std::size_t i = 0; i < g_ctlLines.size(); ++i)
        {
            std::string code = g_ctlLines[i].substr(0, g_ctlLines[i].find_first_of(";#"));
            const auto eq = code.find('=');
            if (eq == std::string::npos)
                continue;
            std::string k = code.substr(0, eq);
            k.erase(0, k.find_first_not_of(" \t\xEF\xBB\xBF"));
            k.erase(k.find_last_not_of(" \t") + 1);
            if (LowerAscii(k) == key)
                return static_cast<int>(i);
        }
        return -1;
    }

    std::string ControlValue(const std::string& key)
    {
        const int i = ControlLine(key);
        if (i < 0)
            return {};
        std::string v = g_ctlLines[i].substr(g_ctlLines[i].find('=') + 1);
        v = v.substr(0, v.find_first_of(";#"));
        v.erase(0, v.find_first_not_of(" \t"));
        v.erase(v.find_last_not_of(" \t") + 1);
        return v;
    }

    void SetControl(const std::string& key, const std::string& value)
    {
        const std::string line = key + " = " + value;
        if (const int i = ControlLine(key); i >= 0)
            g_ctlLines[i] = line;
        else
            g_ctlLines.push_back(line);
    }

    void LoadControls()
    {
        g_ctlPath = ControlsFile();
        g_ctlLines.clear();
        std::ifstream in(g_ctlPath, std::ios::binary);
        for (std::string line; std::getline(in, line);)
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            g_ctlLines.push_back(line);
        }
    }

    std::string ControlProfile() { return LowerAscii(ControlValue("profile")); }

    // The key shown for a row: the file's, else (Classic PC, the default) the layout's.
    std::wstring BindText(std::size_t b)
    {
        std::string v = ControlValue(kKeyBinds[b].key);
        if (v.empty() && ControlProfile() != "modern")
            for (const auto& [k, d] : kClassicKeys)
                if (kKeyBinds[b].key == std::string(k))
                    v = d;
        if (v.empty())
            return T(L"Game default", L"Par défaut du jeu");
        if (LowerAscii(v) == "none")
            return T(L"None", L"Aucune");
        std::wstring w = Widen(v);
        CharUpperBuffW(w.data(), static_cast<DWORD>(w.size()));
        return w;
    }

    // A key's name as VI-SP reads it (its parse_vk), or "" for one it does not take.
    std::string VkName(UINT vk)
    {
        if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
            return std::string(1, static_cast<char>(vk));
        if (vk >= VK_F1 && vk <= VK_F12)
            return "F" + std::to_string(vk - VK_F1 + 1);
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
            return "NUM" + std::to_string(vk - VK_NUMPAD0);
        switch (vk)
        {
        case VK_LBUTTON: return "MOUSE1";
        case VK_RBUTTON: return "MOUSE2";
        case VK_MBUTTON: return "MOUSE3";
        case VK_XBUTTON1: return "MOUSE4";
        case VK_XBUTTON2: return "MOUSE5";
        case VK_SPACE: return "SPACE";
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return "SHIFT";
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return "CTRL";
        case VK_MENU: case VK_LMENU: case VK_RMENU: return "ALT";
        case VK_TAB: return "TAB";
        case VK_RETURN: return "ENTER";
        case VK_BACK: return "BACKSPACE";
        case VK_UP: return "UP";
        case VK_DOWN: return "DOWN";
        case VK_LEFT: return "LEFT";
        case VK_RIGHT: return "RIGHT";
        case VK_CAPITAL: return "CAPSLOCK";
        case VK_INSERT: return "INSERT";
        case VK_DELETE: return "DELETE";
        case VK_HOME: return "HOME";
        case VK_END: return "END";
        case VK_PRIOR: return "PAGEUP";
        case VK_NEXT: return "PAGEDOWN";
        case VK_MULTIPLY: return "NUMMULTIPLY";
        case VK_ADD: return "NUMADD";
        case VK_SUBTRACT: return "NUMSUBTRACT";
        case VK_DECIMAL: return "NUMDECIMAL";
        case VK_DIVIDE: return "NUMDIVIDE";
        case VK_OEM_MINUS: return "MINUS";
        case VK_OEM_PLUS: return "EQUALS";
        case VK_OEM_COMMA: return "COMMA";
        case VK_OEM_PERIOD: return "PERIOD";
        case VK_OEM_2: return "SLASH";
        case VK_OEM_1: return "SEMICOLON";
        case VK_OEM_4: return "LBRACKET";
        case VK_OEM_6: return "RBRACKET";
        case VK_OEM_5: return "BACKSLASH";
        case VK_OEM_3: return "GRAVE";
        case VK_OEM_7: return "APOSTROPHE";
        default: return {};
        }
    }

    // Sets a row's key: the first change from a preset writes the Classic PC layout whole (a preset
    // file holds no keys, and "custom" reads only the file), then the one key, and saves.
    void BindKey(std::size_t b, const std::string& name)
    {
        LoadControls();   // as it is now (F10 may have changed it)
        if (ControlProfile() != "custom")
        {
            if (ControlProfile() != "modern")
                for (const auto& [k, d] : kClassicKeys)
                    if (ControlLine(k) < 0)
                        SetControl(k, d);
            SetControl("profile", "custom");
        }
        SetControl(kKeyBinds[b].key, name);
        std::error_code ec;
        fs::create_directories(g_ctlPath.parent_path(), ec);
        std::ofstream out(g_ctlPath, std::ios::binary | std::ios::trunc);
        for (const std::string& l : g_ctlLines)
            out << l << "\r\n";
    }

    // Back to the Classic PC layout: profile = classic, every key line of the layout taken out.
    void ResetKeys()
    {
        LoadControls();
        std::vector<std::string> keep;
        for (const std::string& l : g_ctlLines)
        {
            std::string code = l.substr(0, l.find_first_of(";#"));
            std::string k = code.substr(0, code.find('='));
            k.erase(0, k.find_first_not_of(" \t\xEF\xBB\xBF"));
            k.erase(k.find_last_not_of(" \t") + 1);
            bool bind = code.find('=') != std::string::npos && LowerAscii(k) == "profile";
            for (const auto& [ck, d] : kClassicKeys)
                bind = bind || (code.find('=') != std::string::npos && LowerAscii(k) == ck);
            if (!bind)
                keep.push_back(l);
        }
        g_ctlLines = keep;
        SetControl("profile", "classic");
        std::ofstream out(g_ctlPath, std::ios::binary | std::ios::trunc);
        for (const std::string& l : g_ctlLines)
            out << l << "\r\n";
    }

    // --- Grouped settings (Settings > Advanced) ------------------------------------------
    // One row sets several of the game's settings.ini options at once. Level 0 is the game's own
    // values (default); a mix that matches no level shows as Custom. An option the file lacks is skipped.
    struct GroupMember { const wchar_t* key; const wchar_t* v[3]; };
    struct OptionGroup
    {
        const wchar_t* labelEn; const wchar_t* labelFr;
        const wchar_t* aboutEn; const wchar_t* aboutFr;
        const wchar_t* levelEn[3]; const wchar_t* levelFr[3];
        GroupMember members[8];
        std::size_t count;
    };
    const OptionGroup kGroups[] = {
        { L"Video memory saving", L"Économie de mémoire vidéo",
          L"For graphics cards that run out of video memory (VRAM). You notice it when the game stutters or textures stay blurry for a long time.\n\nMedium and Strong load lighter textures, so the picture is a little less sharp up close, but the game stays smooth. Off keeps the game's own quality.",
          L"Pour les cartes graphiques qui manquent de mémoire vidéo (VRAM). Ça se voit quand le jeu saccade ou que les textures restent floues longtemps.\n\nMoyenne et Forte chargent des textures plus légères. L'image est un peu moins nette de près, mais le jeu reste fluide. Désactivée garde la qualité du jeu.",
          { L"Off", L"Medium", L"Strong" }, { L"Off", L"Moyenne", L"Forte" },
          { { L"texture_detail", { L"default", L"1 level down", L"2 levels down" } },
            { L"decoration_texture_shift", { L"default", L"1", L"2" } },
            { L"hair_gpu_memory_budget", { L"default", L"medium", L"low" } } },
          3 },
        { L"Extra performance", L"Performances en plus",
          L"More frames per second for slower PCs, with a slightly simpler picture: fewer small details, lighter reflections on water and fog effects.\n\nLight is barely visible. Maximum gives the most frames per second. Off keeps the game's own quality.",
          L"Plus d'images par seconde pour les PC moins puissants, avec une image un peu plus simple : moins de petits détails, des reflets dans l'eau et un brouillard plus légers.\n\nLéger se voit à peine. Maximum donne le plus d'images par seconde. Désactivé garde la qualité du jeu.",
          { L"Off", L"Light", L"Maximum" }, { L"Off", L"Léger", L"Maximum" },
          { { L"vrs_enabled", { L"default", L"on", L"on" } },
            { L"small_cull_threshold", { L"default", L"1", L"2" } },
            { L"ssro_sample_count", { L"default", L"2", L"1" } },
            { L"water_reflection_res_x", { L"default", L"512", L"256" } },
            { L"water_reflection_res_y", { L"default", L"256", L"128" } },
            { L"lens_flares_screen_res_div_exponent", { L"default", L"1", L"2" } },
            { L"volumetrics_raymarch_resolution_unclamped", { L"default", L"off", L"off" } },
            { L"map_msaa", { L"default", L"off", L"off" } } },
          8 },
    };
    constexpr std::size_t kGroupCount = sizeof(kGroups) / sizeof(kGroups[0]);

    Option* FindOption(const wchar_t* key)
    {
        for (Option& o : g_options)
            if (o.key == key)
                return &o;
        return nullptr;
    }

    // The level every present member of the group is at, or -1 (a mix: Custom).
    int GroupLevel(const OptionGroup& g)
    {
        for (int l = 0; l < 3; ++l)
        {
            bool all = true;
            for (std::size_t m = 0; m < g.count && all; ++m)
                if (const Option* o = FindOption(g.members[m].key))
                    all = o->value == g.members[m].v[l];
            if (all)
                return l;
        }
        return -1;
    }

    // Anti-stutter row: every texture streaming fix on (1), every one off (0), or a mix (-1).
    int EngineState()
    {
        std::size_t on = 0;
        for (std::size_t f = 0; f < kEngineFixCount; ++f)
            on += g_engineOn[f] ? 1 : 0;
        return on == kEngineFixCount ? 1 : on == 0 ? 0 : -1;
    }

    // --- Settings list (VI Launcher) ---------------------------------------------------
    enum class RowKind { Header, Mode, Rate, Controls, Display, Name, Lang, Option, Fps, Bench, Logs, MpDisplay, Music, Back, Mods, ModsFolder, Debug, Streamer, Engine, Group, EngineFix, Bind, KeysReset, BenchTime };
    struct Row
    {
        RowKind kind;
        std::size_t option = 0;     // index in g_options (Group: in kGroups, EngineFix: in kEngineFixes, Bind: in kKeyBinds)
        std::wstring header;
    };
    std::vector<Row> g_rows;
    std::vector<Anim> g_rowAnim;
    int g_rowFocus = 1, g_scroll = 0;
    constexpr int kRowH = 42;
    RECT g_list{}, g_track{}, g_info{};
    bool g_dragThumb = false;

    // The game's options sorted into tabs (the settings file's own sections mix them): display, frame
    // generation, gameplay, graphics, advanced (last). "" hides it: an empty one, the per-kind texture
    // distances ("all distances" sets them), the pipeline cache path.
    std::wstring TabOfOption(const Option& o)
    {
        const std::wstring& k = o.key;
        const auto has = [&](const wchar_t* part) { return k.find(part) != std::wstring::npos; };
        if (k == L"start_reason" || k == L"pipeline_cache_dir" || (k.rfind(L"texture_distance_", 0) == 0 && k != L"texture_distance_all"))
            return L"";
        // Advanced keeps the simple rows (Video memory saving / Extra performance set these at once, kGroups);
        // each option they set, and the ones few players need, stays changeable one by one in Expert.
        for (const OptionGroup& g : kGroups)
            for (std::size_t m = 0; m < g.count; ++m)
                if (k == g.members[m].key)
                    return L"expert";
        if (k == L"async_compute_enabled" || k == L"transfer_queues_enabled" || k == L"texture_upgrades_a_frame" ||
            k == L"texture_level_bias" || k == L"lens_flares")
            return L"expert";
        if (k == L"frame_generation" || k == L"frame_generator" || k == L"reflex")
            return L"framegen";
        if (k == L"language")
            return L"";   // the launcher's Language sets the game's too
        if (IsMp() && (k == L"hud_placement" || k == L"hud_scale"))
            return L"";   // VI-MP turns the game's interface off: nothing to place or size
        if (k == L"first_person" || k == L"damage_models_enabled")
            return L"gameplay";
        if (k == L"resolution" || k == L"frame_rate" || k == L"desired_fps" || k == L"sync_interval" || has(L"upscaler") ||
            k == L"scaling_mode" || k == L"taa" || k == L"sharpen_intensity" || has(L"motion_blur") || k == L"exposure" ||
            k == L"gamma" || k == L"hud_placement" || k == L"hud_scale")
            return L"display";
        if (k == L"async_compute_enabled" || k == L"transfer_queues_enabled" || k == L"nvapi_cvv" || k == L"keep_graphics_pipelines" ||
            k == L"texture_level_bias" || k == L"small_cull_threshold" || k == L"vrs_enabled" || k == L"hair_gpu_memory_budget" ||
            k == L"texture_upgrades_a_frame" || has(L"lens_flares") || k == L"ssro_sample_count" || has(L"water_reflection_res") ||
            has(L"raymarch") || k == L"map_msaa" || k == L"decoration_texture_shift" || k == L"texture_detail")
            return L"advanced";
        if (o.section == L"layer")
            return L"advanced";
        return L"graphics";
    }

    std::vector<Row> g_allRows;   // every tab's rows (each tab starts with its header); g_rows: the tab shown
    int g_tab = 0;

    void ShowTab(int tab)
    {
        std::vector<int> heads;
        for (int i = 0; i < static_cast<int>(g_allRows.size()); ++i)
            if (g_allRows[i].kind == RowKind::Header)
                heads.push_back(i);
        if (heads.empty())
            return;
        g_tab = (tab % static_cast<int>(heads.size()) + static_cast<int>(heads.size())) % static_cast<int>(heads.size());
        const int from = heads[g_tab], to = g_tab + 1 < static_cast<int>(heads.size()) ? heads[g_tab + 1] : static_cast<int>(g_allRows.size());
        g_rows.assign(g_allRows.begin() + from, g_allRows.begin() + to);
        g_rowAnim.assign(g_rows.size(), Anim{});
        g_rowFocus = g_rows.size() > 1 ? 1 : 0;
        g_scroll = 0;
    }

    int TabCount()
    {
        int n = 0;
        for (const Row& r : g_allRows)
            n += r.kind == RowKind::Header ? 1 : 0;
        return n;
    }

    std::wstring TabName(int tab)
    {
        int n = 0;
        for (const Row& r : g_allRows)
            if (r.kind == RowKind::Header && n++ == tab)
                return r.header;
        return L"";
    }

    void BuildRows()
    {
        std::vector<Row>& rows = g_allRows;
        rows.clear();
        if (IsMp())
        {
            // VI-MP's own tab first: its window (the game's display follows it), the player, sound, language.
            rows.push_back({ RowKind::Header, 0, L"vimp" });
            rows.push_back({ RowKind::Name });
            rows.push_back({ RowKind::Controls });
            rows.push_back({ RowKind::Music });
            rows.push_back({ RowKind::Lang });
            rows.push_back({ RowKind::Streamer });
        }
        else
        {
            rows.push_back({ RowKind::Header, 0, L"launcher" });
            rows.push_back({ RowKind::Mode });
            rows.push_back({ RowKind::Controls });
            rows.push_back({ RowKind::Bench });
            rows.push_back({ RowKind::BenchTime });
            rows.push_back({ RowKind::Music });
            rows.push_back({ RowKind::Lang });
            // Keyboard: VI-SP's keys (controls.ini), one row each, and back to the default layout.
            LoadControls();
            rows.push_back({ RowKind::Header, 0, L"keyboard" });
            for (std::size_t b = 0; b < kKeyBindCount; ++b)
                rows.push_back({ RowKind::Bind, b });
            rows.push_back({ RowKind::KeysReset });
        }
        for (const wchar_t* tab : { L"display", L"framegen", L"gameplay", L"graphics", L"advanced", L"expert" })
        {
            rows.push_back({ RowKind::Header, 0, tab });
            if (std::wstring(tab) == L"display")
            {
                if (IsMp())
                {
                    rows.push_back({ RowKind::MpDisplay });   // VI-MP's window and the game's
                    rows.push_back({ RowKind::Mode });
                }
                rows.push_back({ RowKind::Rate });
                if (!IsMp())
                    rows.push_back({ RowKind::Display });
                rows.push_back({ RowKind::Fps });
            }
            if (std::wstring(tab) == L"advanced")
            {
                if (!IsMp())
                {
                    rows.push_back({ RowKind::Mods });
                    rows.push_back({ RowKind::ModsFolder });
                }
                rows.push_back({ RowKind::Debug });
                rows.push_back({ RowKind::Logs });
                for (std::size_t g = 0; g < kGroupCount; ++g)
                    rows.push_back({ RowKind::Group, g });
            }
            for (std::size_t i = 0; i < g_options.size(); ++i)
                if (TabOfOption(g_options[i]) == tab)
                    rows.push_back({ RowKind::Option, i });
        }
        ShowTab(g_tab);
    }

    void ApplyMpDisplay(HWND hwnd);

    std::wstring HeaderText(const std::wstring& h)
    {
        if (h == L"vimp")
            return L"VI-MP";
        if (h == L"game")
            return T(L"GAME", L"JEU");
        if (h == L"launcher")
            return T(L"LAUNCHER", L"LAUNCHER");
        if (h == L"picture")
            return T(L"PICTURE", L"IMAGE");
        if (h == L"advanced")
            return T(L"ADVANCED", L"AVANCÉ");
        if (h == L"keyboard")
            return T(L"KEYBOARD", L"CLAVIER");
        if (h == L"expert")
            return T(L"EXPERT", L"EXPERT");
        if (h == L"untested")
            return T(L"ADVANCED SETTINGS", L"PARAMÈTRES AVANCÉS");
        if (h == L"display")
            return T(L"DISPLAY", L"AFFICHAGE");
        if (h == L"framegen")
            return T(L"FRAME GENERATION", L"GÉNÉRATION D'IMAGES");
        if (h == L"gameplay")
            return T(L"GAMEPLAY", L"JEU");
        if (h == L"graphics")
            return T(L"GRAPHICS", L"GRAPHISMES");
        std::wstring u = h;
        CharUpperBuffW(u.data(), static_cast<DWORD>(u.size()));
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
        case RowKind::MpDisplay: return T(L"Display (VI-MP and game)", L"Affichage (VI-MP et jeu)");
        case RowKind::Streamer: return T(L"Streamer mode", L"Mode streamer");
        case RowKind::Music: return T(L"Music volume", L"Volume de la musique");
        case RowKind::Bench: return T(L"Benchmark  \x25B8", L"Benchmark  \x25B8");
        case RowKind::BenchTime: return T(L"Benchmark length", L"Durée du benchmark");
        case RowKind::Logs: return T(L"Logs", L"Journaux (logs)");
        case RowKind::Mods: return T(L"Mods (solo)", L"Mods (solo)");
        case RowKind::ModsFolder: return T(L"Open the mods folder  \x25B8", L"Ouvrir le dossier des mods  \x25B8");
        case RowKind::Debug: return T(L"Debug mode (profiler)", L"Mode debug (profileur)");
        case RowKind::Back: return T(L"Back", L"Retour");
        case RowKind::Engine: return T(L"Anti-stutter", L"Anti-saccades");
        case RowKind::Group: return T(kGroups[r.option].labelEn, kGroups[r.option].labelFr);
        case RowKind::EngineFix: return T(kEngineFixes[r.option].labelEn, kEngineFixes[r.option].labelFr);
        case RowKind::Bind: return T(kKeyBinds[r.option].en, kKeyBinds[r.option].fr);
        case RowKind::KeysReset: return T(L"Reset all keys  \x25B8", L"Remettre toutes les touches  \x25B8");
        case RowKind::Option:
        {
            const Option& o = g_options[r.option];
            if (g_lang == 2)
                if (const RuOption* ru = RussianOption(o.key))
                    return ru->label;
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
            return T(L"Quality: the sharpest picture, with more detail in the distance and richer effects. It asks a lot from your PC: expect clearly fewer frames per second. For powerful graphics cards.\n\nPerformance: a lighter picture that keeps the game smooth and stable. Recommended for most PCs.",
                     L"Qualité : l'image la plus nette, avec plus de détails au loin et des effets plus riches. Elle demande beaucoup à votre PC : attendez-vous à nettement moins d'images par seconde. Pour les cartes graphiques puissantes.\n\nPerformance : une image plus légère qui garde le jeu fluide et stable. Recommandé pour la plupart des PC.");
        case RowKind::Rate: return T(L"Frame rate cap: 30, 40 or 60 frames per second.", L"Limite d'images par seconde : 30, 40 ou 60.");
        case RowKind::Name:
            return T(L"Name shown to other players in VI-MP.\n\nUp to 20 letters, digits, spaces, _ or -. Type it when this row is selected.",
                     L"Nom affiché aux autres joueurs dans VI-MP.\n\n20 lettres, chiffres, espaces, _ ou - au maximum. Saisissez-le quand cette ligne est sélectionnée.");
        case RowKind::Controls:
            return T(L"Controller: you play with a controller only. The mouse is never captured, so it cannot take over.\n\nKeyboard and mouse: you play with keyboard and mouse, and the keys are shown on screen.\n\nAutomatic: keyboard and mouse until you use a controller.",
                     L"Manette : vous jouez uniquement à la manette. La souris n'est jamais capturée, elle ne peut donc pas prendre la main.\n\nClavier et souris : vous jouez au clavier et à la souris, avec les touches affichées à l'écran.\n\nAutomatique : clavier et souris jusqu'à ce que vous utilisiez une manette.");
        case RowKind::Display:
            return T(L"How the game is shown: full screen (a borderless window over the whole screen), in a window, or borderless in its window size.",
                     L"Comment le jeu s'affiche : plein écran (une fenêtre sans bordure sur tout l'écran), en fenêtre, ou sans bordure à la taille de sa fenêtre.");
        case RowKind::Lang: return T(L"Language of the launcher and of the game (menus, subtitles, interface).",
                                     L"Langue du launcher et du jeu (menus, sous-titres, interface).");
        case RowKind::MpDisplay:
            return T(L"VI-MP in full screen (above everything), borderless (full screen, other windows can come on top), or in a window. The menus keep the size of the launcher's at your screen's scale.",
                     L"VI-MP en plein écran (au-dessus de tout), sans bordure (plein écran, les autres fenêtres peuvent passer devant) ou dans une fenêtre. Les menus gardent la taille de ceux du launcher, à l'échelle de votre écran.");
        case RowKind::Music:
            return T(L"Volume of the music played while the game loads (0: no music).", L"Volume de la musique jouée pendant le chargement du jeu (0 : pas de musique).");
        case RowKind::Bench:
            return T(L"Measures your PC in the game: it launches the game, you play normally for the time chosen in Benchmark length, the game closes by itself and the results are shown (average, minimum and maximum FPS, 1% low, frame time, GPU, VRAM, CPU and RAM use). Saved in Content\\data\\benchmark.",
                     L"Mesure les performances de votre PC : le jeu se lance, vous jouez normalement pendant la durée choisie dans Durée du benchmark, le jeu se ferme tout seul et les résultats s'affichent (FPS moyens, minimum et maximum, 1 % low, temps par image, utilisation GPU, VRAM, CPU et RAM). Enregistré dans Content\\data\\benchmark.");
        case RowKind::BenchTime:
            return T(L"How long the benchmark measures once you are in the game world: 1, 2, 4 or 8 minutes. Longer gives steadier figures (more places and situations in the measure).",
                     L"Combien de temps le benchmark mesure une fois dans le monde du jeu : 1, 2, 4 ou 8 minutes. Plus long donne des chiffres plus fiables (plus d'endroits et de situations mesurés).");
        case RowKind::Fps:
            return T(L"Shows the frame rate in the top right corner of the game: FPS, frame time (ms) and 1 % low.",
                     L"Affiche les images par seconde en haut à droite du jeu : FPS, temps par image (ms) et 1 % low.");
        case RowKind::Mods:
            return T(L"Loads the mods of Content\\mods in solo (VI-SP): script mods in Content\\mods\\<ModName>\\ and native .dll / .asi files. VI-MP never loads them. Off: the game starts without any mod.",
                     L"Charge les mods de Content\\mods en solo (VI-SP) : mods script dans Content\\mods\\<NomDuMod>\\ et fichiers .dll / .asi natifs. VI-MP ne les charge jamais. Désactivé : le jeu démarre sans aucun mod.");
        case RowKind::ModsFolder:
            return T(L"Opens Content\\mods. README.txt explains how to install a mod, and _ExampleMod is an example mod with its source code.",
                     L"Ouvre Content\\mods. README.txt explique comment installer un mod, et _ExampleMod est un mod d'exemple avec son code source.");
        case RowKind::Debug:
            return T(L"For testing and troubleshooting. In the game, a log window at the bottom left shows every event as it happens (connection, players, sync, mods, errors). The full performance panel at the top right shows frame times and the use of the graphics card and memory (F9 changes its size). The log files are written too.",
                     L"Pour les tests et le dépannage. En jeu, une fenêtre de journal en bas à gauche montre chaque événement en direct (connexion, joueurs, synchronisation, mods, erreurs). Le panneau de performances complet en haut à droite montre les temps d'image et l'utilisation de la carte graphique et de la mémoire (F9 change sa taille). Les fichiers journaux sont aussi écrits.");
        case RowKind::Streamer:
            return T(L"Hides your Discord name in VI-MP (Home, Profile and the top right), for streams and videos.",
                     L"Cache votre nom Discord dans VI-MP (Accueil, Profil et en haut à droite), pour les streams et les vidéos.");
        case RowKind::Logs:
            return T(L"Turn it on only if someone asks you to, for troubleshooting. Off: no log file, which is a little faster. Crashes are still recorded.",
                     L"À activer seulement si on vous le demande, pour le dépannage. Désactivé : aucun fichier log, c'est un peu plus rapide. Les plantages sont quand même enregistrés.");
        case RowKind::Back: return T(L"Back to the main menu.", L"Retour au menu principal.");
        case RowKind::Engine:
            return T(L"Fewer stutters when you aim, in gunfights and when many textures load at once (phone, fast driving, new area). The game prepares and loads textures in the background instead of in the middle of a frame.\n\nOn by default. Turn it off only if the game has problems since this update. Applied at the next start.",
                     L"Moins de saccades quand vous visez, en fusillade et quand beaucoup de textures arrivent d'un coup (téléphone, conduite rapide, nouvelle zone). Le jeu prépare et charge les textures en arrière-plan au lieu de le faire au milieu d'une image.\n\nActivé par défaut. À désactiver seulement si le jeu pose problème depuis cette mise à jour. Appliqué au prochain lancement.");
        case RowKind::Group:
            return T(kGroups[r.option].aboutEn, kGroups[r.option].aboutFr);
        case RowKind::Bind:
            return T(L"Click the row, or press Enter, then press the new key (a mouse button works too: right, middle and side buttons). Esc cancels.\n\nThe game reads these keys at its next start. F10 in the game changes the same keys.",
                     L"Cliquez sur la ligne, ou appuyez sur Entrée, puis appuyez sur la nouvelle touche (un bouton de la souris marche aussi : droit, molette et boutons latéraux). Échap annule.\n\nLe jeu lit ces touches à son prochain lancement. F10 en jeu change les mêmes touches.");
        case RowKind::KeysReset:
            return T(L"Puts every key back to the game's default layout (Classic PC).", L"Remet toutes les touches sur la disposition par défaut du jeu (PC classique).");
        case RowKind::EngineFix:
            return std::wstring(T(kEngineFixes[r.option].aboutEn, kEngineFixes[r.option].aboutFr)) +
                   T(L"\n\nPart of Anti-stutter (Advanced). On by default.", L"\n\nFait partie d'Anti-saccades (Avancé). Activé par défaut.");
        case RowKind::Option:
        {
            const Option& o = g_options[r.option];
            if (g_lang == 2)
                if (const RuOption* ru = RussianOption(o.key))
                    return ru->about;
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

    bool RowHasValue(const Row& r) { return r.kind == RowKind::Mode || r.kind == RowKind::Rate || r.kind == RowKind::Lang || r.kind == RowKind::Controls || r.kind == RowKind::Display || r.kind == RowKind::Fps || r.kind == RowKind::MpDisplay || r.kind == RowKind::Music || r.kind == RowKind::Logs || r.kind == RowKind::Option || r.kind == RowKind::Mods || r.kind == RowKind::Debug || r.kind == RowKind::Streamer || r.kind == RowKind::Engine || r.kind == RowKind::Group || r.kind == RowKind::EngineFix || r.kind == RowKind::BenchTime; }

    std::wstring RowValue(const Row& r)
    {
        switch (r.kind)
        {
        case RowKind::Mode: return g_seriesS ? L"Performance" : T(L"Quality", L"Qualité");
        case RowKind::Rate: return g_rate;
        case RowKind::Display: return g_display == 1 ? T(L"Windowed", L"Fenêtre") : g_display == 2 ? T(L"Borderless", L"Sans bordure") : T(L"Full screen", L"Plein écran");
        case RowKind::Controls: return g_controls == 1 ? T(L"Controller", L"Manette") : g_controls == 2 ? T(L"Keyboard and mouse", L"Clavier et souris") : T(L"Automatic", L"Automatique");
        case RowKind::Lang:
        {
            static const wchar_t* names[kLangs] = { L"English", L"Français", L"Русский", L"Italiano", L"Español", L"Deutsch" };
            return names[std::clamp(g_lang, 0, kLangs - 1)];
        }
        case RowKind::Fps: return g_fps ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::MpDisplay: return g_mpDisplay == 2 ? T(L"Window", L"Fenêtre") : g_mpDisplay == 1 ? T(L"Borderless", L"Sans bordure") : T(L"Full screen", L"Plein écran");
        case RowKind::Music: return g_music == 0 ? T(L"Off", L"Coupée") : std::to_wstring(g_music) + L" %";
        case RowKind::Logs: return g_logs ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Mods: return g_mods ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Debug: return g_debug ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Streamer: return g_streamer ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Engine:
        {
            const int e = EngineState();
            return e == 1 ? T(L"On", L"Activé") : e == 0 ? T(L"Off", L"Désactivé") : T(L"Custom", L"Personnalisé");
        }
        case RowKind::EngineFix: return g_engineOn[r.option] ? T(L"On", L"Activé") : T(L"Off", L"Désactivé");
        case RowKind::Group:
        {
            const OptionGroup& g = kGroups[r.option];
            const int l = GroupLevel(g);
            if (l < 0)
                return T(L"Custom", L"Personnalisé");
            if (l == 0 && r.option == 0)
                return T(L"Off", L"Désactivée");   // French: feminine (une économie)
            return T(g.levelEn[l], g.levelFr[l]);
        }
        case RowKind::Name: return g_playerName;
        case RowKind::BenchTime: return std::to_wstring(g_benchMinutes) + L" min";
        case RowKind::Option: return OptionValueText(g_options[r.option], g_options[r.option].value);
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
        case RowKind::BenchTime:
        {
            constexpr int n = static_cast<int>(sizeof(kBenchLengths) / sizeof(kBenchLengths[0]));
            int k = 2;
            for (int i = 0; i < n; ++i)
                if (kBenchLengths[i] == g_benchMinutes)
                    k = i;
            g_benchMinutes = kBenchLengths[(k + dir + n) % n];
            WritePrefs();
            break;
        }
        case RowKind::Streamer:
            g_streamer = !g_streamer;
            WritePrefs();
            break;
        case RowKind::MpDisplay:
            g_mpDisplay = (g_mpDisplay + dir + 3) % 3;
            // One display setting for both: the game opens the same way (full screen, borderless, window).
            g_display = g_mpDisplay == 2 ? 1 : g_mpDisplay == 1 ? 2 : 0;
            WritePrefs();
            ApplyMpDisplay(hwnd);
            break;
        case RowKind::Music:
            g_music = std::clamp(g_music + 25 * dir, 0, 100);
            WritePrefs();
            break;
        case RowKind::Logs:
            g_logs = !g_logs;
            WritePrefs();
            break;
        case RowKind::Mods:
            g_mods = !g_mods;
            WritePrefs();
            break;
        case RowKind::Debug:
            g_debug = !g_debug;
            WritePrefs();
            break;
        case RowKind::Engine:
        {
            const bool on = EngineState() != 1;   // a mix or all off: all on
            for (bool& f : g_engineOn)
                f = on;
            WritePrefs();
            break;
        }
        case RowKind::EngineFix:
            g_engineOn[r.option] = !g_engineOn[r.option];
            WritePrefs();
            break;
        case RowKind::Group:
        {
            const OptionGroup& g = kGroups[r.option];
            const int l = GroupLevel(g);
            const int next = ((l < 0 ? 0 : l) + dir + 3) % 3;
            for (std::size_t m = 0; m < g.count; ++m)
                if (Option* o = FindOption(g.members[m].key))
                    o->value = g.members[m].v[next];
            g_iniDirty = true;
            SetTimer(hwnd, kSaveTimer, 400, nullptr);
            break;
        }
        case RowKind::Controls:
            g_controls = (g_controls + dir + 3) % 3;
            WritePrefs();
            break;
        case RowKind::Lang:
            g_lang = (g_lang + dir + kLangs) % kLangs;   // English, French, Russian, Italian, Spanish, German
            WritePrefs();
            g_status.clear();
            // The game in the same language (its settings file: solo's or VI-MP's).
            for (Option& o : g_options)
                if (o.key == L"language")
                {
                    static const wchar_t* codes[kLangs] = { L"en", L"fr", L"ru", L"it", L"es", L"de" };
                    o.value = codes[std::clamp(g_lang, 0, kLangs - 1)];
                    SaveSettingsIni();
                }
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
    RECT g_settingsTabs{};
    std::vector<std::pair<int, RECT>> g_tabRects;   // a section's header row, its tab

    // The section (its header row) a row is in.
    int SectionOf(int row)
    {
        for (int i = std::min(row, static_cast<int>(g_rows.size()) - 1); i >= 0; --i)
            if (g_rows[i].kind == RowKind::Header)
                return i;
        return -1;
    }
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

    void GoToSection(int header);
    // Settings: the section before / after the chosen row's, its first row chosen, its title at the top.
    void JumpSection(int dir)
    {
        ShowTab(g_tab + dir);   // one tab shown at a time: its rows only, its own scroll bar
    }
    void GoToSection(int tab)
    {
        ShowTab(tab);
    }

    RECT RowRect(int i) { return RECT{ g_list.left, g_list.top + (i - g_scroll) * kRowH, g_list.right, g_list.top + (i - g_scroll + 1) * kRowH }; }
    RECT ValueRect(const RECT& row) { return RECT{ row.right - 300, row.top, row.right - 14, row.bottom }; }
    // The left of a value's two arrows (the < is 30 wide, the > beside it).
    int ValueArrows(const RECT& v) { return v.right - 64; }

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

    // The value of an on / off row: a pill, pink with the knob on the right when on.
    bool IsToggle(const Row& r)
    {
        if (!RowHasValue(r))
            return false;
        const std::wstring v = RowValue(r);
        if (v != T(L"On", L"Activé") && v != T(L"Off", L"Désactivé"))
            return false;
        // A game option is a switch only when its two values are off and on (frame generation: off, 2x,
        // 3x, 4x stays a list, "Off" included).
        if (r.kind == RowKind::Option)
            return g_options[r.option].values.size() == 2;
        return true;
    }
    void DrawToggle(HDC dc, int right, int cy, bool on, bool dark)
    {
        const RECT pill{ right - 60, cy - 15, right, cy + 15 };
        if (on)
            FillBox(dc, pill, 15, RGB(240, 110, 170), 255);
        else
            FillBox(dc, pill, 15, dark ? RGB(150, 140, 160) : RGB(110, 90, 130), 255);
        BoxOutline(dc, pill, 15, kWhite, static_cast<BYTE>(dark ? 60 : 90), 1);
        const int kx = on ? pill.right - 15 : pill.left + 15;
        FillBox(dc, RECT{ kx - 11, cy - 11, kx + 11, cy + 11 }, 11, RGB(255, 255, 255), 255);
    }
    void PaintSettings(HDC dc, const RECT& client)
    {
        if (!IsMp())   // VI-MP: the page header says it
        {
            SelectObject(dc, g_font.play);
            ShadowText(dc, T(L"SETTINGS", L"PARAMÈTRES"), RECT{ g_list.left, 70, g_list.right, 120 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kWhite);
        }
        // The sections as tabs (LB / RB, PgUp / PgDn go from one to the next): the current one white.
        g_tabRects.clear();
        if (IsMp())
        {
            // VI-MP: the tabs in a column on the left (its pages are the tabs at the top).
            SelectObject(dc, g_font.tab);
            int y = g_settingsTabs.top;
            for (int t = 0; t < TabCount(); ++t)
            {
                const RECT r{ g_settingsTabs.left, y, g_settingsTabs.right, y + 40 };
                const bool on = t == g_tab, hot = PtInRect(&r, g_mouse) != 0;
                FillBox(dc, r, 4, on ? RGB(255, 255, 255) : kTabOff, static_cast<BYTE>(on ? 255 : hot ? 220 : 170));
                PlainText(dc, HeaderText(TabName(t)), RECT{ r.left + 14, r.top, r.right - 8, r.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                          on ? kTabOnText : kTabText);
                g_tabRects.push_back({ t, r });
                y += 44;
            }
            const int line = (g_settingsTabs.right + g_list.left) / 2;
            BlendRect(dc, RECT{ line, g_settingsTabs.top, line + 1, g_list.bottom }, kWhite, 60);
        }
        else
        {
            const int cur = g_tab;
            SelectObject(dc, g_font.tab);
            int x = g_settingsTabs.left;
            const auto pad = [&](const wchar_t* glyph)
            {
                const int h = g_settingsTabs.bottom - g_settingsTabs.top - 10;
                x += KeyCap(dc, g_font.glyph, x, (g_settingsTabs.top + g_settingsTabs.bottom) / 2, h, glyph) + 8;
                SelectObject(dc, g_font.tab);
            };
            pad(ShoulderLabel(false));
            for (int i = 0; i < TabCount(); ++i)
            {
                const std::wstring name = HeaderText(TabName(i));
                const int w = TextWidth(dc, g_font.tab, name) + 32;
                if (x + w > g_settingsTabs.right - 50)
                    break;
                const RECT r{ x, g_settingsTabs.top, x + w, g_settingsTabs.bottom };
                const bool on = i == cur, hot = PtInRect(&r, g_mouse) != 0;
                FillBox(dc, r, 4, on ? RGB(255, 255, 255) : kTabOff, static_cast<BYTE>(on ? 255 : hot ? 220 : 170));
                PlainText(dc, name, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE, on ? kTabOnText : kTabText);
                g_tabRects.push_back({ i, r });
                x += w + 8;
            }
            x += 4;
            pad(ShoulderLabel(true));
        }
        const int saved = SaveDC(dc);
        IntersectClipRect(dc, g_list.left, g_list.top, g_list.right, g_list.bottom);
        const int last = std::min(static_cast<int>(g_rows.size()), g_scroll + VisibleRows() + 1);
        for (int i = g_scroll; i < last; ++i)
        {
            const Row& row = g_rows[i];
            const RECT r = RowRect(i);
            if (row.kind == RowKind::Header)
            {
                SelectObject(dc, g_font.tab);
                ShadowText(dc, RowLabel(row), RECT{ r.left + 2, r.top + 6, r.right, r.bottom }, DT_LEFT | DT_BOTTOM | DT_SINGLELINE, kWhite);
                continue;
            }
            const bool sel = i == g_rowFocus;
            const float a = g_rowAnim[i].hover;
            const RECT hr{ r.left, r.top + 1, r.right, r.bottom - 1 };
            if (sel)
            {
                // The chosen row: white, fading a little to the right. One white box, the fade laid over
                // it from nothing, so no line shows where the fade starts.
                const int mid = hr.left + (hr.right - hr.left) * 3 / 5;
                FillBox(dc, hr, 0, RGB(255, 255, 255), 250);
                BlendGradient(dc, RECT{ mid, hr.top, hr.right, hr.bottom }, RGB(225, 210, 235), RGB(225, 210, 235), 0, 235);
            }
            else if (a > 0.01f)
                FillBox(dc, hr, 0, kWhite, static_cast<BYTE>(22 * a));
            if (!sel)
                BlendRect(dc, RECT{ r.left, r.bottom - 1, r.right, r.bottom }, kWhite, 40);
            const COLORREF text = sel ? RGB(30, 18, 40) : RGB(240, 232, 245);
            SelectObject(dc, g_font.row);
            const RECT v = ValueRect(r);
            const RECT lr{ r.left + 16, r.top, v.left - 10, r.bottom };
            if (sel)
                PlainText(dc, RowLabel(row), lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, text);
            else
                ShadowText(dc, RowLabel(row), lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, text);
            const int cy = (r.top + r.bottom) / 2;
            if (row.kind == RowKind::Name)
            {
                // The name as a value, right-aligned like the others; a pencil, and a caret and a thin
                // line under it while it is typed in (the row chosen).
                std::wstring name = g_playerName;
                if (sel && (GetTickCount64() / 500) % 2 == 0)
                    name += L"|";
                else if (sel)
                    name += L" ";
                SelectObject(dc, g_font.row);
                const RECT val{ v.left, r.top, v.right - 40, r.bottom };
                PlainText(dc, name, val, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, text);
                SelectObject(dc, g_font.icon);
                PlainText(dc, L"\xE70F", RECT{ v.right - 34, r.top, v.right - 4, r.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, sel ? RGB(30, 18, 40) : kMuted);
                if (sel)
                {
                    const int nw = std::min(TextWidth(dc, g_font.row, name), static_cast<int>(val.right - val.left));
                    FillBox(dc, RECT{ val.right - nw, cy + 13, val.right, cy + 15 }, 0, RGB(240, 110, 170), 255);
                }
            }
            else if (row.kind == RowKind::Music)
            {
                // A slider: the pink bar, then the number.
                const RECT bar{ v.right - 230, cy - 6, v.right - 60, cy + 6 };
                BoxOutline(dc, bar, 0, sel ? RGB(60, 40, 70) : kWhite, 160, 1);
                const int fill = (bar.right - bar.left - 2) * g_music / 100;
                if (fill > 0)
                    FillBox(dc, RECT{ bar.left + 1, bar.top + 1, bar.left + 1 + fill, bar.bottom - 1 }, 0, RGB(240, 110, 170), 255);
                FillBox(dc, RECT{ bar.left + fill - 1, cy - 10, bar.left + fill + 3, cy + 10 }, 0, sel ? RGB(60, 40, 70) : kWhite, 255);
                SelectObject(dc, g_font.row);
                PlainText(dc, std::to_wstring(g_music), RECT{ v.right - 50, r.top, v.right, r.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, text);
            }
            else if (row.kind == RowKind::Bind)
            {
                SelectObject(dc, g_font.row);
                const bool waiting = g_capture == static_cast<int>(row.option);
                const std::wstring key = waiting ? std::wstring(T(L"Press a key...", L"Appuyez sur une touche...")) : BindText(row.option);
                // The key in a small outlined box, like a keycap; pink while it waits.
                const int kw = std::min(TextWidth(dc, g_font.row, key) + 28, static_cast<int>(v.right - v.left));
                const RECT cap{ v.right - kw, cy - 15, v.right, cy + 15 };
                BoxOutline(dc, cap, 6, waiting ? RGB(240, 110, 170) : sel ? RGB(60, 40, 70) : kWhite, waiting ? 255 : 150, waiting ? 2.0f : 1.0f);
                PlainText(dc, key, cap, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, waiting ? RGB(240, 110, 170) : text);
            }
            else if (IsToggle(row))
            {
                const bool on = RowValue(row) == T(L"On", L"Activé");
                SelectObject(dc, g_font.row);
                PlainText(dc, RowValue(row), RECT{ v.left, r.top, v.right - 76, r.bottom }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, text);
                DrawToggle(dc, v.right - 4, cy, on, sel);
            }
            else if (RowHasValue(row))
            {
                // The value, "k / n" (where it is in the list), and the two arrows: < back, > forward.
                SelectObject(dc, g_font.row);
                std::wstring count;
                if (row.kind == RowKind::Option)
                {
                    const Option& o = g_options[row.option];
                    const auto at = std::find(o.values.begin(), o.values.end(), o.value);
                    if (at != o.values.end() && o.values.size() > 1)
                        count = std::to_wstring(at - o.values.begin() + 1) + L" / " + std::to_wstring(o.values.size());
                }
                const int arrows = ValueArrows(v);
                PlainText(dc, L"\x2039", RECT{ arrows, r.top, arrows + 30, r.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, text);
                PlainText(dc, L"\x203A", RECT{ arrows + 32, r.top, arrows + 62, r.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, text);
                int right = arrows - 10;
                if (!count.empty())
                {
                    const int cw = TextWidth(dc, g_font.row, count) + 6;
                    PlainText(dc, count, RECT{ right - cw, r.top, right, r.bottom }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, text);
                    right -= cw + 18;
                }
                PlainText(dc, RowValue(row), RECT{ r.left + 200, r.top, right, r.bottom }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, text);
            }
            else if (sel || a > 0.01f)
            {
                SelectObject(dc, g_font.row);
                PlainText(dc, L"\x203A", RECT{ v.right - 34, r.top, v.right, r.bottom }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, text);
            }
        }
        RestoreDC(dc, saved);
        // Vertical scroll bar: only when the tab's rows do not all fit, as tall as the rows shown.
        if (static_cast<int>(g_rows.size()) > VisibleRows())
        {
            FillBox(dc, g_track, 0, kWhite, 22);
            FillBox(dc, ThumbRect(), 0, kWhite, 120);
        }
        // Description on the right: its name, a pink line, the text.
        const Row& focus = g_rows[g_rowFocus];
        SelectObject(dc, g_font.tab);
        std::wstring head = RowLabel(focus);
        CharUpperBuffW(head.data(), static_cast<DWORD>(head.size()));
        ShadowText(dc, head, RECT{ g_info.left, g_info.top, g_info.right, g_info.top + 40 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kWhite);
        BoxShape(dc, RECT{ g_info.left, g_info.top + 46, g_info.right, g_info.top + 48 }, 0, RGB(240, 110, 170), RGB(240, 110, 170), 255, 0, true);
        // The values line goes right under the text (never over it): both are measured first, and a long
        // text uses the smaller font so the two still fit.
        std::wstring valuesLine;
        if (focus.kind == RowKind::Option)
        {
            const Option& o = g_options[focus.option];
            std::wstring values;
            for (const std::wstring& v : o.values)
                values += (values.empty() ? L"" : L", ") + OptionValueText(o, v);
            valuesLine = std::wstring(T(L"Values: ", L"Valeurs : ")) + values;
        }
        const std::wstring about = RowDescription(focus);
        const int bodyTop = g_info.top + 64, bodyBottom = g_info.bottom - 20;
        const auto measure = [&](HFONT font, const std::wstring& text)
        {
            RECT m{ g_info.left, 0, g_info.right, 0 };
            SelectObject(dc, font);
            DrawTextW(dc, text.c_str(), -1, &m, DT_LEFT | DT_WORDBREAK | DT_CALCRECT);
            return static_cast<int>(m.bottom - m.top);
        };
        const int valuesH = valuesLine.empty() ? 0 : measure(g_font.tiny, valuesLine) + 16;
        HFONT aboutFont = g_font.row;
        int aboutH = measure(aboutFont, about);
        if (bodyTop + aboutH + valuesH > bodyBottom)
        {
            aboutFont = g_font.normal;
            aboutH = measure(aboutFont, about);
        }
        SelectObject(dc, aboutFont);
        RECT body{ g_info.left, bodyTop, g_info.right, std::max(bodyTop, bodyBottom - valuesH) };
        SetTextColor(dc, RGB(240, 232, 245));
        DrawTextW(dc, about.c_str(), -1, &body, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        if (!valuesLine.empty())
        {
            const int vy = std::min(bodyTop + aboutH, static_cast<int>(body.bottom)) + 16;
            RECT vr{ g_info.left, vy, g_info.right, bodyBottom };
            SelectObject(dc, g_font.tiny);
            SetTextColor(dc, kMuted);
            DrawTextW(dc, valuesLine.c_str(), -1, &vr, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        }
        (void)client;
    }

    // --- Main menu (VI Launcher) ----------------------------------------------------------
    enum class Screen { Menu, Settings, Updates, Browser, Lobby, Bench, Profile, Friends, Init, Account };

    // The benchmark's results screen: the report, and Copy for Discord / Open the folder / Close.
    RECT g_benchPanel{}, g_benchSide{}, g_benchButtons[3]{}, g_benchView{};
    Anim g_benchAnim[3];
    int g_benchFocus = 0;
    bool g_benchCopied = false;
    Screen g_screen = IsMp() ? Screen::Init : Screen::Menu;   // VI-MP: Discord sign-in first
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
        return i == 1 ? T(L"Join the community", L"Rejoignez la communauté") : L"";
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
        SoftShadow(dc, g_updateBanner, 0, 8, 4, 130);
        BoxShape(dc, g_updateBanner, 0, kPink, kPurple, 245, 245);
        SelectObject(dc, font);
        ShadowText(dc, text, RECT{ g_updateBanner.left + 12, g_updateBanner.top, g_updateBanner.left + 12 + tw + 4, g_updateBanner.bottom },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        int x = g_updateBanner.left + 16 + tw + 12;
        for (int i = 0; i < 2; ++i)
        {
            const int bw = i == 0 ? bw0 : bw1;
            g_updateButton[i] = RECT{ x, g_updateBanner.top + 6, x + bw, g_updateBanner.bottom - 6 };
            const bool hot = PtInRect(&g_updateButton[i], g_mouse) != 0;
            FillBox(dc, g_updateButton[i], 0, hot ? kWhite : RGB(20, 10, 28), static_cast<BYTE>(hot ? 230 : 150));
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
        SoftShadow(dc, r, 0, 6, 3, 120);
        BoxShape(dc, r, 0, kPink, kPurple, 245, 245);
        SelectObject(dc, g_font.tiny);
        ShadowText(dc, text, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void PaintMenu(HDC dc)
    {
        // Tile pictures: parts of the background unless tile images were built in.
        static const float fx[4] = { 0.02f, 0.95f, 0.75f, 0.45f }, fy[4] = { 0.35f, 0.1f, 0.6f, 0.55f }, zoom[4] = { 1.15f, 1.9f, 2.2f, 2.0f };
        for (int i = 0; i < 4; ++i)
        {
            const std::wstring sub = i == 0 ? (g_hasSave ? T(L"Continue from where you left.", L"Reprenez là où vous vous êtes arrêté.")
                                                         : T(L"Start a new story.", L"Commence une nouvelle histoire."))
                                            : TileSub(i);
            if (i != g_tileFocus)
                DrawTile(dc, g_tiles[i], i, fx[i], fy[i], zoom[i], TileLabel(i), sub, g_tileAnim[i], i == 0 ? g_font.tile : g_font.play);
        }
        // The selected one last, over its neighbours.
        const int i = g_tileFocus;
        const std::wstring sub = i == 0 ? (g_hasSave ? T(L"Continue from where you left.", L"Reprenez là où vous vous êtes arrêté.")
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
                 L"\x2022 Écran de chargement : « Jouer » avec la touche de votre clavier ou de votre manette quand le jeu est prêt.\n"
                 L"\x2022 VI-MP : liste des serveurs (multijoueur en développement).\n\n"
                 L"Nos notes de mise à jour s'afficheront ici.");
    }

    void PaintUpdates(HDC dc)
    {
        Panel(dc, g_updatesPanel);
        SelectObject(dc, g_font.big);
        PlainText(dc, T(L"UPDATES", L"MISES À JOUR"), RECT{ g_updatesPanel.left + 32, g_updatesPanel.top + 24, g_updatesPanel.right, g_updatesPanel.top + 60 },
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, kWhite);
        BoxShape(dc, RECT{ g_updatesPanel.left + 32, g_updatesPanel.top + 66, g_updatesPanel.left + 102, g_updatesPanel.top + 70 }, 0, kPink, kPurple, 255, 255);
        SelectObject(dc, g_font.normal);
        RECT body{ g_updatesPanel.left + 32, g_updatesPanel.top + 88, g_updatesPanel.right - 32, g_updatesPanel.bottom - 24 };
        SetTextColor(dc, RGB(238, 230, 245));
        DrawTextW(dc, UpdatesText().c_str(), -1, &body, DT_LEFT | DT_WORDBREAK);
    }

#include "../../vi-mp/client/vimp_client.inc"
#if defined(VI_MP) && defined(VIMP_SOCIAL_SDK)
#include "../../vi-mp/client/vimp_social.inc"
#endif

    // --- Layout ---------------------------------------------------------------------------
    void Layout(const RECT& c)
    {
        // Laid out for 1200 x 675; a bigger area (VI-MP on a big screen) widens the panels (up to
        // 1700 wide, centred) and lengthens them down to 90 above the bottom.
        // VI-MP: the same, right of its side bar.
        const bool mp = IsMp();
        const int navW = mp ? kNavW : 0;
        const int cw = std::min<int>(c.right - navW, std::max(kWidth, 1700)), ox = navW + (c.right - navW - cw) / 2;
        const int t0 = mp ? 138 : 130;
        const auto X = [&](int x) { return ox + MulDiv(x, cw, kWidth); };
        const int bottom = c.bottom - 90;
        // Menu: one big tile on the left, three on the right.
        g_tiles[0] = { X(40), t0, X(650), bottom };
        const int top = t0, gap = 18, h = (bottom - top - 2 * gap) / 3;
        for (int i = 1; i < 4; ++i)
            g_tiles[i] = { X(690), top + (i - 1) * (h + gap), X(kWidth - 40), top + (i - 1) * (h + gap) + h };
        // Settings.
        // Settings: the sections as tabs on one line, the rows under them, the description on the right.
        // VI-MP: the tabs in a column on the left (its pages are the tabs at the top).
        g_settingsTabs = mp ? RECT{ X(40), t0 + 6, X(250), bottom } : RECT{ X(40), t0, X(kWidth - 40), t0 + 34 };
        const int l0 = mp ? t0 + 6 : t0 + 56;
        g_list = { mp ? X(270) : X(40), l0, mp ? X(860) : X(700), l0 + ((bottom - 30 - l0) / kRowH) * kRowH };
        g_track = { g_list.right + 8, g_list.top, g_list.right + 12, g_list.bottom };
        g_info = { g_track.right + 40, l0, X(kWidth - 40), g_list.bottom };
        g_updatesPanel = { X(40), t0, X(kWidth - 40), bottom };
        g_benchPanel = { X(40), t0, X(800), bottom };
        g_benchSide = { X(824), t0, X(kWidth - 40), bottom };
        g_benchButtons[0] = { g_benchSide.left + 20, g_benchSide.top + 96, g_benchSide.right - 20, g_benchSide.top + 160 };
        g_benchButtons[1] = { g_benchSide.left + 20, g_benchSide.top + 172, g_benchSide.right - 20, g_benchSide.top + 216 };
        g_benchButtons[2] = { g_benchSide.left + 20, g_benchSide.top + 228, g_benchSide.right - 20, g_benchSide.top + 272 };
        // VI-MP.
        g_serverList = { X(40), t0, X(800), bottom };
        g_side = { X(824), t0, X(kWidth - 40), bottom };
        // Servers (1.3.0): the direct connect card at the bottom of the side: the address, Join (white,
        // full width), Host and Refresh side by side under it.
        {
            // Compact (the concept has no such card): its title with Host / Refresh at the right of it, then
            // the address and Join on one line.
            const int dTop = g_side.bottom - 112;
            g_buttons[2] = { g_side.right - 20 - 120, dTop + 10, g_side.right - 20, dTop + 40 };
            g_buttons[1] = { g_buttons[2].left - 8 - 110, dTop + 10, g_buttons[2].left - 8, dTop + 40 };
            g_addressBox = { g_side.left + 20, dTop + 50, g_side.right - 20 - 150, dTop + 94 };
            g_buttons[0] = { g_side.right - 20 - 140, dTop + 50, g_side.right - 20, dTop + 94 };
        }
        // VI-MP side bar: the logo, Home / Profile / Servers / Friends / Settings, Quit at the bottom.
        // (VI-MP's page tabs are placed as they are painted: PaintNav.)
        g_navPanel = {};
        // Server list: its two lists (public, recent) in the panel's header.
        g_listTabs[0] = { g_serverList.left + 20, g_serverList.top + 10, g_serverList.left + 130, g_serverList.top + 42 };
        g_listTabs[1] = { g_serverList.left + 134, g_serverList.top + 10, g_serverList.left + 244, g_serverList.top + 42 };
        g_listTabs[2] = { g_serverList.left + 248, g_serverList.top + 10, g_serverList.left + 358, g_serverList.top + 42 };
        // The filters' chips, right of the tabs.
        {
            static const int widths[kFilterChips] = { 84, 84, 120, 92, 108 };
            int x = g_serverList.right - 16;
            for (int k = kFilterChips - 1; k >= 0; --k)
            {
                g_filterChips[k] = { x - widths[k], g_serverList.top + 14, x, g_serverList.top + 40 };
                x -= widths[k] + 6;
            }
        }
        // Profile and Friends (1.3.0, the concept "Player profile"): profile then friends on the left half,
        // stats then Discord on the right. Friends: "+ Add friend" is the list's last row (the Discord id's
        // field, Add at its right end, placed as painted), Refresh and Copy my id in the Discord card.
        // Profile: the name in the profile card, the picture's two buttons in the Discord card.
        {
            const int l = X(40), r = X(kWidth - 40), w = r - l, dashGap = 26;
            const int leftR = l + (w - dashGap) / 2, rightL = leftR + dashGap;
            const int profileB = t0 + 186, low = bottom - 30;
            g_dashCards[0] = { l, t0, leftR, profileB };
            g_dashCards[1] = { l, profileB + 20, leftR, low };
            g_dashCards[2] = { rightL, t0, r, profileB };
            // Social page: Discord integration, then the achievements under it (2026-12-13, the user's call).
            const int discordB = std::min(low, profileB + 20 + std::max(250, (low - profileB - 20) * 48 / 100));
            g_dashCards[3] = { rightL, profileB + 20, r, discordB };
            g_dashAch = low - discordB - 20 >= 90 ? RECT{ rightL, discordB + 20, r, low } : RECT{};
            const RECT& fc = g_dashCards[1];
            g_friendField = { fc.left + 1, fc.bottom - 54, fc.right - 1, fc.bottom - 1 };
            g_friendList = { fc.left + 1, fc.top + 58, fc.right - 1, g_friendField.top };
            const RECT& dc = g_dashCards[3];
            const int bTop = dc.bottom - 18 - 42, half = (dc.left + dc.right) / 2;
            g_friendButtons[1] = { dc.left + 18, bTop, half - 6, bTop + 42 };
            g_friendButtons[2] = { half + 6, bTop, dc.right - 18, bTop + 42 };
            g_accButtons[0] = g_friendButtons[1];
            g_accButtons[1] = g_friendButtons[2];
            g_accPicture = {};
        }
        // VI-MP home (1.3.0, the concept "Vice City Launcher"): the main menu on the left (seven rows),
        // quick connect in the middle (the map, the modes, Play online = g_cards[0]), the last session
        // (Rejoin = g_cards[1]) and the friends online on the right.
        {
            // 2026-12-13, the user's concept: left = main menu, master server status, the player; middle = the
            // map card, then recommended & favorite servers; right = last session, friends online, news.
            const int l = X(40), r = X(kWidth - 40), homeGap = 20, w = r - l;
            const int homeTop = t0 + 44, rowH = 40;
            const int menuW = w * 24 / 100, sideW = w * 25 / 100;
            const int low = std::max(homeTop + 420, static_cast<int>(bottom) - 40);
            g_homeCards[0] = { l, homeTop, l + menuW, homeTop + kHomeItems * rowH + 2 };
            for (int i = 0; i < kHomeItems; ++i)
                g_homeMenu[i] = { l + 1, homeTop + 1 + i * rowH, l + menuW - 1, homeTop + 1 + (i + 1) * rowH };
            g_homeMaster = { l, g_homeCards[0].bottom + 20, l + menuW, g_homeCards[0].bottom + 20 + 96 };
            g_homeMe = { l, g_homeMaster.bottom + 16, l + menuW, g_homeMaster.bottom + 16 + 72 };
            const int midL = l + menuW + homeGap, midR = r - sideW - homeGap;
            const int mapB = homeTop + std::max(250, (low - homeTop) * 56 / 100);
            g_homeCards[1] = { midL, homeTop, midR, mapB };
            g_homeRec = { midL, mapB + 16, midR, low };
            g_homeCards[2] = { r - sideW, homeTop, r, homeTop + 150 };
            g_homeCards[3] = { r - sideW, homeTop + 150 + 16, r, mapB };
            g_homeNews = { r - sideW, mapB + 16, r, low };
            const RECT& mc = g_homeCards[1];
            g_cards[0] = { mc.right - 18 - 200, mc.bottom - 16 - 40, mc.right - 18, mc.bottom - 16 };
            g_homeMap = { mc.left + 18, mc.top + 70, mc.right - 18, g_cards[0].top - 14 };
            const RECT& lc = g_homeCards[2];
            g_cards[1] = { lc.left + 16, lc.bottom - 12 - 32, lc.right - 16, lc.bottom - 12 };
        }
        // VI-MP lobby: the chat on the left (its input at the bottom), players and buttons on the right.
        g_chatBox = { g_serverList.left + 18, g_serverList.bottom - 56, g_serverList.right - 18, g_serverList.bottom - 18 };
        g_lobbyButtons[0] = { g_side.left + 22, g_side.bottom - 196, g_side.right - 22, g_side.bottom - 126 };
        g_lobbyButtons[1] = { g_side.left + 22, g_side.bottom - 114, g_side.right - 22, g_side.bottom - 70 };
        g_lobbyButtons[2] = { g_side.left + 22, g_side.bottom - 62, g_side.right - 22, g_side.bottom - 18 };
    }

    // VI-MP lobby: the server's name and message, the chat, the players, Play, Settings and Leave.
    void PaintLobby(HDC dc)
    {
        Panel(dc, g_serverList);
        Label(dc, T(L"Server", L"Serveur"), RECT{ g_serverList.left + 24, g_serverList.top + 16, g_serverList.right - 24, g_serverList.top + 36 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kSoftPink);
        SelectObject(dc, g_font.big);
        PlainText(dc, g_lobbyName, RECT{ g_serverList.left + 24, g_serverList.top + 36, g_serverList.right - 24, g_serverList.top + 66 },
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kWhite);
        SelectObject(dc, g_font.normal);
        PlainText(dc, g_lobbyMotd, RECT{ g_serverList.left + 24, g_serverList.top + 66, g_serverList.right - 24, g_serverList.top + 92 },
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kMuted);
        Rule(dc, g_serverList.left + 24, g_serverList.right - 24, g_serverList.top + 104, 22);
        // Chat lines, newest at the bottom: notices muted, authors in the accent colour.
        SelectObject(dc, g_font.normal);
        int y = g_chatBox.top - 14;
        for (auto it = g_chat.rbegin(); it != g_chat.rend() && y - 24 > g_serverList.top + 112; ++it, y -= 26)
        {
            const RECT line{ g_serverList.left + 24, y - 24, g_serverList.right - 24, y };
            const std::wstring& text = *it;
            const auto sep = text.find(L" : ");
            if (!text.empty() && text[0] == L'\x2022')
                PlainText(dc, text.substr(1), line, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kMuted);
            else if (sep != std::wstring::npos && sep < 40)
            {
                const std::wstring author = text.substr(0, sep);
                SelectObject(dc, g_font.bold);
                PlainText(dc, author, line, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kSoftPink);
                const int aw = TextWidth(dc, g_font.bold, author);
                SelectObject(dc, g_font.normal);
                PlainText(dc, text.substr(sep + 3), RECT{ line.left + aw + 10, line.top, line.right, line.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kText);
            }
            else
                PlainText(dc, text, line, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kText);
        }
        Field(dc, g_chatBox, true);
        std::wstring input = g_chatInput.empty() ? std::wstring(T(L"Type a message or a /command, Enter to send", L"Saisissez un message ou une /commande, Entrée pour envoyer")) : g_chatInput;
        if (!g_chatInput.empty() && (GetTickCount64() / 500) % 2 == 0)
            input += L"|";
        PlainText(dc, input, RECT{ g_chatBox.left + 14, g_chatBox.top, g_chatBox.right - 8, g_chatBox.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                  g_chatInput.empty() ? kMuted : kWhite);
        // Players and buttons.
        Panel(dc, g_side);
        SelectObject(dc, g_font.tiny);
        const std::wstring label = T(L"Players", L"Joueurs");
        Label(dc, label, RECT{ g_side.left + 22, g_side.top + 16, g_side.right, g_side.top + 36 });
        std::wstring upper = label;
        CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));
        SetTextCharacterExtra(dc, 1);
        const int lw = TextWidth(dc, g_font.tiny, upper) + static_cast<int>(upper.size());
        SetTextCharacterExtra(dc, 0);
        Label(dc, std::to_wstring(g_lobbyPlayers.size()), RECT{ g_side.left + 22 + lw + 10, g_side.top + 16, g_side.right, g_side.top + 36 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kSoftPink);
        int py = g_side.top + 46;
        g_lobbyAdd.clear();
        for (const std::wstring& p : g_lobbyPlayers)
        {
            if (py + 36 > g_lobbyButtons[0].top - 40)
                break;
            Avatar(dc, RECT{ g_side.left + 22, py, g_side.left + 54, py + 32 }, p);
            SelectObject(dc, g_font.bold);
            PlainText(dc, p, RECT{ g_side.left + 66, py, g_side.right - 90, py + 32 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kWhite);
            const auto prof = g_profiles.find(p);
            const bool me = p == g_playerName || (prof != g_profiles.end() && prof->second.first == g_discordId && !g_discordId.empty());
            if (me)
                Label(dc, T(L"you", L"vous"), RECT{ g_side.right - 90, py, g_side.right - 22, py + 32 }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            else if (prof != g_profiles.end() && !prof->second.first.empty())
            {
                // + : add as a friend (a tick when they are one; clicking again removes them).
                const RECT add{ g_side.right - 54, py + 2, g_side.right - 24, py + 30 };
                g_lobbyAdd.push_back({ add, p });
                const bool friendAlready = IsFriend(prof->second.first), hot = PtInRect(&add, g_mouse) != 0;
                if (friendAlready)
                    BoxShape(dc, add, 0, kPink, kPurple, 230, 230);
                else
                    FillBox(dc, add, 0, kWhite, static_cast<BYTE>(hot ? 50 : 16));
                SelectObject(dc, g_font.icon);
                PlainText(dc, friendAlready ? L"\xE73E" : L"\xE8FA", add, DT_CENTER | DT_VCENTER | DT_SINGLELINE, kWhite);
            }
            py += 42;
        }
        if (!g_discordName.empty())
            Label(dc, L"Discord : " + g_discordName, RECT{ g_side.left + 22, g_lobbyButtons[0].top - 32, g_side.right - 20, g_lobbyButtons[0].top - 10 });
        const wchar_t* labels[3] = { T(L"PLAY", L"JOUER"), T(L"SETTINGS", L"PARAMÈTRES"), T(L"LEAVE", L"QUITTER") };
        for (int b = 0; b < 3; ++b)
        {
            const Anim& a = g_lobbyAnim[b];
            const int grow = static_cast<int>(a.hover * 2.0f - a.press * 2.0f);
            const RECT r{ g_lobbyButtons[b].left - grow, g_lobbyButtons[b].top - grow, g_lobbyButtons[b].right + grow, g_lobbyButtons[b].bottom + grow };
            Button(dc, r, labels[b], b == 0 ? g_font.play : g_font.bold, b == 0, a.hover, a.press);
        }
    }

    void PaintBench(HDC dc)
    {
        Panel(dc, g_benchPanel);
        Label(dc, L"VI-SP Benchmark", RECT{ g_benchPanel.left + 24, g_benchPanel.top + 16, g_benchPanel.right, g_benchPanel.top + 36 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kSoftPink);
        SelectObject(dc, g_font.big);
        PlainText(dc, g_benchOk ? T(L"RESULTS", L"RÉSULTATS") : T(L"NO RESULTS", L"PAS DE RÉSULTATS"),
                  RECT{ g_benchPanel.left + 24, g_benchPanel.top + 36, g_benchPanel.right - 24, g_benchPanel.top + 66 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kWhite);
        Rule(dc, g_benchPanel.left + 24, g_benchPanel.right - 24, g_benchPanel.top + 76, 22);
        SelectObject(dc, g_font.tiny);
        // The report scrolls (mouse wheel, pad up/down, or the bar on the right).
        const RECT view{ g_benchPanel.left + 24, g_benchPanel.top + 88, g_benchPanel.right - 40, g_benchPanel.bottom - 16 };
        RECT measure{ view.left, 0, view.right, 0 };
        DrawTextW(dc, g_benchReport.c_str(), -1, &measure, DT_LEFT | DT_WORDBREAK | DT_EXPANDTABS | DT_CALCRECT);
        g_benchView = view;
        g_benchMax = std::max(0, static_cast<int>(measure.bottom - measure.top) - static_cast<int>(view.bottom - view.top));
        g_benchScroll = std::clamp(g_benchScroll, 0, g_benchMax);
        const int saved = SaveDC(dc);
        IntersectClipRect(dc, view.left, view.top, view.right, view.bottom);
        RECT body{ view.left, view.top - g_benchScroll, view.right, view.top - g_benchScroll + (measure.bottom - measure.top) + 4 };
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(214, 206, 228));
        DrawTextW(dc, g_benchReport.c_str(), -1, &body, DT_LEFT | DT_WORDBREAK | DT_EXPANDTABS);
        RestoreDC(dc, saved);
        if (g_benchMax > 0)
        {
            const RECT track{ view.right + 10, view.top, view.right + 16, view.bottom };
            const int th = track.bottom - track.top;
            const int h = std::max(30, th * th / (th + g_benchMax));
            const int y = track.top + (th - h) * g_benchScroll / g_benchMax;
            FillBox(dc, track, 0, kWhite, 22);
            BoxShape(dc, RECT{ track.left, y, track.right, y + h }, 0, kPink, kPurple, 240, 240, true);
        }
        Panel(dc, g_benchSide);
        Label(dc, T(L"Saved in", L"Enregistré dans"), RECT{ g_benchSide.left + 20, g_benchSide.top + 16, g_benchSide.right - 20, g_benchSide.top + 36 });
        SelectObject(dc, g_font.normal);
        PlainText(dc, L"Content\\data\\benchmark", RECT{ g_benchSide.left + 20, g_benchSide.top + 38, g_benchSide.right - 20, g_benchSide.top + 64 },
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, kText);
        const wchar_t* labels[3] = { T(L"COPY FOR DISCORD", L"COPIER POUR DISCORD"), T(L"OPEN THE FOLDER", L"OUVRIR LE DOSSIER"), T(L"CLOSE", L"FERMER") };
        for (int b = 0; b < 3; ++b)
        {
            if (b == 0 && !g_benchOk)
                continue;
            const Anim& a = g_benchAnim[b];
            const int grow = static_cast<int>(a.hover * 2.0f - a.press * 2.0f);
            const RECT r{ g_benchButtons[b].left - grow, g_benchButtons[b].top - grow, g_benchButtons[b].right + grow, g_benchButtons[b].bottom + grow };
            Button(dc, r, labels[b], b == 0 ? g_font.big : g_font.bold, b == 0, a.hover, a.press);
        }
        if (g_benchCopied)
            Label(dc, T(L"Copied! Paste it in Discord", L"Copié ! Collez-le dans Discord"),
                  RECT{ g_benchSide.left + 20, g_benchButtons[2].bottom + 16, g_benchSide.right - 20, g_benchButtons[2].bottom + 40 },
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, RGB(80, 220, 130));
    }

    void ShowScreen(HWND hwnd, Screen s);

    void BenchButton(HWND hwnd, int b)
    {
        if (b == 0 && g_benchOk)
        {
            CopyText(hwnd, L"```\r\n" + g_benchReport + L"```");
            g_benchCopied = true;
        }
        else if (b == 1)
            ShellExecuteW(hwnd, L"open", BenchDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (b == 2)
        {
            g_benchActive = false;
            ShowScreen(hwnd, Screen::Settings);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void AfterLaunch(HWND hwnd);

    void LobbyButton(HWND hwnd, int b)
    {
        if (b == 0)
        {
            AllowSetForegroundWindow(ASFW_ANY);
            if (Launch())
            {
#if defined(VI_MP) && defined(VIMP_SOCIAL_SDK)
                social::Presence(g_lobbyName, static_cast<int>(g_lobbyPlayers.size()), JoinedSlots());   // "VI-MP | server | (players of slots)" on Discord
#endif
                AfterLaunch(hwnd);   // VI-MP stays (hidden) with the connection while the game runs
            }
        }
        else if (b == 1)
            ShowScreen(hwnd, Screen::Settings);   // still connected; Back comes back to the lobby
        else
        {
            NetLeave();
            g_screen = Screen::Browser;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // The whole window drawn into target (the window's DC, or a bitmap for --snapshot).
    void Render(HWND hwnd, HDC target, const RECT& window)
    {
        HDC dc = CreateCompatibleDC(target);
        HBITMAP frame = CreateCompatibleBitmap(target, window.right, window.bottom);
        HGDIOBJ oldFrame = SelectObject(dc, frame);
        RECT client = window;
        if (Scaled())
        {
            // VI-MP: the menus drawn at the screen's scale over their layout area.
            FillRect(dc, &window, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            const View v = ViewOf(hwnd);
            SetGraphicsMode(dc, GM_ADVANCED);
            const XFORM x{ v.scale, 0, 0, v.scale, static_cast<float>(v.x), static_cast<float>(v.y) };
            SetWorldTransform(dc, &x);
            SetStretchBltMode(dc, HALFTONE);
            client = LogicalRect(hwnd);
        }
        DrawBackground(dc, client, g_screen != Screen::Menu);
        SetBkMode(dc, TRANSPARENT);
        if (IsMp() && g_screen != Screen::Init)
        {
            // VI-MP: the side bar on the left (its logo), the page's name over the content.
            PaintNav(dc, client);
            PaintPageHeader(dc, client);
        }
        else if (IsMp())
            ;   // Initialisation: its own big title
        else
            DrawTitle(dc, L"VI", client.right / 2, 6);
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
        case Screen::Profile:
            PaintProfile(dc);
            DrawHints(dc, client, T(L"Select", L"Choisir"), T(L"Quit", L"Quitter"));
            break;
        case Screen::Friends:
            PaintFriends(dc);
            DrawHints(dc, client, T(L"Select", L"Choisir"), T(L"Back", L"Retour"));
            break;
        case Screen::Account:
            PaintAccount(dc);
            DrawHints(dc, client, T(L"Select", L"Choisir"), T(L"Back", L"Retour"));
            break;
        case Screen::Init:
            PaintInit(dc, client);
            DrawHints(dc, client, nullptr, T(L"Quit", L"Quitter"));
            break;
        case Screen::Bench:
            PaintBench(dc);
            DrawHints(dc, client, T(L"Select", L"Choisir"), T(L"Close", L"Fermer"));
            break;
        }
        ModifyWorldTransform(dc, nullptr, MWT_IDENTITY);
        BitBlt(target, 0, 0, window.right, window.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldFrame);
        DeleteObject(frame);
        DeleteDC(dc);
    }

    void Paint(HWND hwnd)
    {
        PAINTSTRUCT ps;
        HDC target = BeginPaint(hwnd, &ps);
        RECT window;
        GetClientRect(hwnd, &window);
        Render(hwnd, target, window);
        EndPaint(hwnd, &ps);
    }

    // --snapshot <folder>: each screen drawn to <folder>\<name>.png, then the program ends (no window
    // shown). For checking the look without clicking through the menus (DEV-INSTALL.bat runs it).
    bool SavePng(HBITMAP bmp, int w, int h, const fs::path& file)
    {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmap> bitmap;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &bitmap)) || FAILED(wic->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) ||
            FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) || FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
            FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize(w, h)))
            return false;
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        frame->SetPixelFormat(&format);
        return SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }

    void Snap(HWND hwnd, const fs::path& dir, const wchar_t* name)
    {
        RECT window{};
        GetClientRect(hwnd, &window);
        Layout(LogicalRect(hwnd));
        HDC screen = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateCompatibleBitmap(screen, window.right, window.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        Render(hwnd, mem, window);
        SelectObject(mem, old);
        SavePng(bmp, window.right, window.bottom, dir / (std::wstring(name) + L".png"));
        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
    }

    void ShowScreen(HWND hwnd, Screen s);

    void Snapshots(HWND hwnd, const fs::path& dir)
    {
        std::error_code ec;
        fs::create_directories(dir, ec);
        auto settle = [](Anim* a, int n, int hot) {
            for (int i = 0; i < n; ++i)
            {
                a[i] = Anim{};
                a[i].hover = i == hot ? 1.0f : 0.0f;
            }
        };
        if (!IsMp())
        {
            g_screen = Screen::Menu;
            for (int focus : { 0, 2 })
            {
                g_tileFocus = focus;
                settle(g_tileAnim, 4, focus);
                Snap(hwnd, dir, focus == 0 ? L"menu" : L"menu-vimp");
            }
            g_newVersion = L"v1.2.0";
            Snap(hwnd, dir, L"menu-update");
            g_newVersion.clear();
        }
        else
        {
            // A made-up server list and lobby.
            g_servers.clear();
            const wchar_t* names[3][3] = { { L"BozakVI Freeroam", L"Free roam", L"127.0.0.1:30120" },
                                           { L"Vice City Life RP", L"Roleplay", L"vicelife.example:30120" },
                                           { L"Leonida Drift", L"Drift", L"drift.example:30121" } };
            for (int i = 0; i < 3; ++i)
            {
                ServerRow r;
                r.name = names[i][0];
                r.mode = names[i][1];
                r.address = names[i][2];
                r.players = i == 0 ? 2 : 14 + 9 * i;
                r.maxPlayers = 32;
                r.ping = i == 0 ? 3 : 45 + 70 * i;
                g_servers.push_back(r);
            }
            for (ServerRow& r : g_servers)
                r.live = true;
            g_servers[1].locked = true;
            g_discordName = L"VI Team";
            g_screen = Screen::Profile;
            g_cardFocus = 0;
            settle(g_cardAnim, 2, 0);
            settle(g_navAnim, kNavItems, -1);
            Snap(hwnd, dir, L"profile");
            g_screen = Screen::Browser;
            g_mpFocus = 0;
            g_selected = 0;
            settle(g_serverAnim, 10, 0);
            settle(g_buttonAnim, 5, -1);
            Snap(hwnd, dir, L"browser");
            g_screen = Screen::Lobby;
            g_lobbyName = L"BozakVI Freeroam";
            g_lobbyMotd = L"Welcome! Type /help for the commands.";
            g_lobbyPlayers = { g_playerName, L"VI", L"Nina" };
            g_chat = { L"\x2022 VI joined.", L"Server : Welcome VI! Type /help for the commands.", L"VI : salut !",
                       L"\x2022 " + g_playerName + L" joined.", L"Players : 3: " + g_playerName + L" [1], VI [2] (in game), Nina [3]" };
            settle(g_lobbyAnim, 3, 0);
            g_profiles[L"VI"] = { "123456789012345678", "" };
            Snap(hwnd, dir, L"lobby");
            // Friends: one online (on the first server), one not.
            g_friends = { { "123456789012345678", L"VI", "" }, { "223456789012345678", L"Nina", "" } };
            g_seen["123456789012345678"] = { L"BozakVI Freeroam", L"127.0.0.1:30120", GetTickCount64() };
            g_screen = Screen::Friends;
            g_friendFocus = 0;
            Snap(hwnd, dir, L"friends");
            // Initialisation (waiting for Discord, then failed).
            g_screen = Screen::Init;
            g_initState = InitState::Browser;
            Snap(hwnd, dir, L"init");
            g_initState = InitState::Failed;
            g_initError = L"Discord est injoignable : vérifiez votre connexion Internet.";
            g_initFocus = 0;
            settle(g_initAnim, 2, 0);
            Snap(hwnd, dir, L"init-failed");
            g_initState = InitState::Done;
        }
        ShowScreen(hwnd, Screen::Settings);
        if (g_rows.size() > 3)
        {
            g_rowFocus = 2;
            for (std::size_t i = 0; i < g_rowAnim.size(); ++i)
                g_rowAnim[i].hover = static_cast<int>(i) == g_rowFocus ? 1.0f : 0.0f;
        }
        Snap(hwnd, dir, L"settings");
        if (!IsMp())
        {
            ShowScreen(hwnd, Screen::Updates);
            Snap(hwnd, dir, L"updates");
            // The benchmark's results screen, with made-up figures.
            g_benchOk = true;
            g_benchReport = L"VI-SP Benchmark  2026-12-10 10:58  (4 min, Quality, 60 FPS cap)\n\n"
                            L"FPS          average 58.7   min 41.2   max 60.0\n"
                            L"Lows         1 % 44.9   0.1 % 38.3\n"
                            L"Frame time   average 17.0 ms   99th 22.3 ms\n"
                            L"Stutters     3 (> 50 ms)\n\n"
                            L"GPU          NVIDIA GeForce RTX 4070  (driver 581.15)   use 92 %   VRAM 9.8 / 12.0 GB\n"
                            L"CPU          AMD Ryzen 7 7800X3D   use 38 %\n"
                            L"RAM          21.4 / 32.0 GB\n"
                            L"Windows      11 Pro 24H2 (26100)";
            g_benchFocus = 0;
            g_benchCopied = true;
            for (int b = 0; b < 3; ++b)
                g_benchAnim[b].hover = b == 0 ? 1.0f : 0.0f;
            ShowScreen(hwnd, Screen::Bench);
            Snap(hwnd, dir, L"benchmark");
        }
    }

    // --- Actions ---------------------------------------------------------------------------
    // Settings > Advanced: Content\mods in the Explorer (made when missing).
    void OpenModsFolder(HWND hwnd)
    {
        const fs::path dir = g_content / L"mods";
        std::error_code ec;
        fs::create_directories(dir, ec);
        ShellExecuteW(hwnd, L"explore", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    bool StartSibling(const wchar_t* exe)
    {
        const fs::path path = ExeDirectory() / exe;   // exe: relative to the game folder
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
        if (!IsViSp(RunnerPath()))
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
                const fs::path music = mpFlag && !ServerMusicFile().empty() ? ServerMusicFile() : ExtractMusic();
                const bool playing = g_music > 0 && !music.empty() &&
                    mciSendStringW((L"open \"" + music.wstring() + L"\" type mpegvideo alias vimusic").c_str(), nullptr, 0, nullptr) == 0;
                if (playing)
                {
                    mciSendStringW((L"setaudio vimusic volume to " + std::to_wstring(g_music)).c_str(), nullptr, 0, nullptr);
                    mciSendStringW(L"play vimusic repeat", nullptr, 0, nullptr);
                    HANDLE waits[2]{};
                    DWORD n = 0;
                    for (HANDLE h : { stop, g_runner })
                        if (h)
                            waits[n++] = h;
                    if (n)
                        WaitForMultipleObjects(n, waits, FALSE, 60 * 60 * 1000);
                    for (int v = g_music; v > 0; v -= 5)
                    {
                        mciSendStringW((L"setaudio vimusic volume to " + std::to_wstring(v)).c_str(), nullptr, 0, nullptr);
                        Sleep(mpFlag ? 25 : 100);   // VI-MP: a quick fade, the game starts at once
                    }
                    mciSendStringW(L"close vimusic", nullptr, 0, nullptr);
                }
                // Debug mode (solo): the launcher stays, hidden, until the game ends: its log window
                // (debug_overlay.inc) belongs to this process and went away with it once the game loaded.
                if (!mpFlag && !g_benchActive && g_debug && g_runner)
                    WaitForSingleObject(g_runner, INFINITE);
                if (!mpFlag && !g_benchActive)
                    PostMessageW(g_main, kGameEnded, 0, 0);   // solo: the launcher's work is done (a benchmark shows its results)
                return 0;
            }, mp ? reinterpret_cast<LPVOID>(1) : nullptr, 0, nullptr))
            CloseHandle(t);
        else if (!mp && !g_debug)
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

    // VI-MP: full screen (a borderless window over its monitor) or the usual window.
    void ApplyMpDisplay(HWND hwnd)
    {
        if (!IsMp())
            return;
        g_full = g_mpDisplay != 2;
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoW(mon, &mi);
        if (g_full)
        {
            SetWindowLongPtrW(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            const RECT m = mi.rcMonitor;
            SetWindowPos(hwnd, g_mpDisplay == 0 ? HWND_TOPMOST : HWND_NOTOPMOST, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        }
        else
        {
            // A window the launcher's size at this screen's scale (DPI).
            const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
            SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_VISIBLE);
            const UINT dpi = GetDpiForWindow(hwnd);
            RECT r{ 0, 0, MulDiv(kWidth, dpi, 96), MulDiv(kHeight, dpi, 96) };
            AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
            const RECT w = mi.rcWork;
            const int ww = r.right - r.left, wh = r.bottom - r.top;
            SetWindowPos(hwnd, HWND_NOTOPMOST, std::max<int>(w.left, w.left + (w.right - w.left - ww) / 2), std::max<int>(w.top, w.top + (w.bottom - w.top - wh) / 2), ww, wh,
                         SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        }
        Layout(LogicalRect(hwnd));
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Settings > Benchmark: explained first, then the game with VI-SP's measure on.
    // The frame generation a benchmark turned off, put back (its value; empty: nothing to put back).
    std::wstring g_benchFrameGen;
    void RestoreBenchFrameGen()
    {
        if (g_benchFrameGen.empty())
            return;
        for (Option& o : g_options)
            if (o.key == L"frame_generation")
                o.value = g_benchFrameGen;
        g_benchFrameGen.clear();
        SaveSettingsIni();
        LayerLog(L"benchmark: frame generation turned back on");
    }

    void StartBenchmark(HWND hwnd)
    {
        const wchar_t* about = T(
            L"The benchmark launches the game.\n\n"
            L"1. Wait for the loading screen and the intro: nothing is measured there.\n"
            L"2. Play normally (drive, walk around the city) for the time chosen in Benchmark length: the measure starts by itself once you are in the game world.\n"
            L"3. The game closes by itself at the end, and the results are shown: average, minimum and maximum FPS, 1% and 0.1% low, frame time (ms), stutters, GPU, VRAM, CPU and RAM use, your settings and your PC.\n\n"
            L"The results are saved in Content\\data\\benchmark (text and frame times in CSV). Closing the game earlier cancels the benchmark.\n\nStart?",
            L"Le benchmark lance le jeu.\n\n"
            L"1. Attendez l'écran de chargement et l'intro : rien n'est mesuré pendant ce temps.\n"
            L"2. Jouez normalement (roulez, baladez-vous en ville) pendant la durée choisie dans Durée du benchmark : la mesure démarre toute seule une fois dans le monde du jeu.\n"
            L"3. Le jeu se ferme tout seul à la fin et les résultats s'affichent : FPS moyens, minimum et maximum, 1 % et 0,1 % low, temps par image (ms), saccades, utilisation GPU, VRAM, CPU et RAM, vos réglages et votre PC.\n\n"
            L"Les résultats sont enregistrés dans Content\\data\\benchmark (texte et temps par image en CSV). Fermer le jeu avant annule le benchmark.\n\nLancer ?");
        // Frame generation is off while it measures (generated frames are not the game's real ones), and put
        // back as it was when the results show (2026-12-13, the user's call).
        const std::wstring text = std::wstring(T(L"Frame generation is turned off during the benchmark (only the game's real frames are measured), then turned back on.",
                                                 L"La génération d'images est désactivée pendant le benchmark (seules les vraies images du jeu sont mesurées), puis réactivée.")) +
                                  L"\n\n" + about;
        if (MessageBoxW(hwnd, text.c_str(), L"VI-SP Benchmark", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
            return;
        g_benchFrameGen.clear();
        for (Option& o : g_options)
        {
            if (o.key != L"frame_generation")
                continue;
            // its "off" value as the settings file lists it (0, off, false, disabled), else its first one
            std::wstring off = o.values.empty() ? std::wstring(L"0") : o.values.front();
            for (const std::wstring& v : o.values)
                if (_wcsicmp(v.c_str(), L"0") == 0 || _wcsicmp(v.c_str(), L"off") == 0 || _wcsicmp(v.c_str(), L"false") == 0 || _wcsicmp(v.c_str(), L"disabled") == 0)
                    off = v;
            if (_wcsicmp(o.value.c_str(), off.c_str()) != 0)
            {
                g_benchFrameGen = o.value;
                o.value = off;
                g_iniDirty = true;
                LayerLog(L"benchmark: frame generation turned off (was " + g_benchFrameGen + L")");
            }
        }
        g_benchName = L"benchmark-" + BenchNow(true);
        g_benchActive = true;
        if (g_iniDirty)
            SaveSettingsIni();
        AllowSetForegroundWindow(ASFW_ANY);
        if (Launch())
            AfterLaunch(hwnd);
        else
        {
            g_benchName.clear();
            g_benchActive = false;
            RestoreBenchFrameGen();
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void ShowScreen(HWND hwnd, Screen s)
    {
        g_screen = s;
#ifdef VI_MP
        g_picBubble = false;
#endif
        g_status.clear();
        if (s == Screen::Settings)
        {
            ReadPrefs();   // shared with VI Launcher / VI-MP: what the other one changed shows here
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
        {
            // VI-MP only starts from here: it looks for this event (which lives while we do), then
            // says it has started; we wait for that before closing.
            HANDLE go = CreateEventW(nullptr, TRUE, TRUE, L"Local\\VI-Launcher-Opens-VI-MP");
            HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, L"Local\\VI-MP-Opened");
            const bool started = StartSibling((fs::path(L"Content") / BinDir().filename() / L"VI-Browser.exe").c_str());
            if (started && ready)
                WaitForSingleObject(ready, 15000);
            if (ready)
                CloseHandle(ready);
            if (go)
                CloseHandle(go);
            if (started)
                DestroyWindow(hwnd);
            else
                g_status = T(L"Content\\App\\VI-Browser.exe not found.", L"Content\\App\\VI-Browser.exe introuvable.");
            break;
        }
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
                g_status = T(L"Choose a server or type an address.", L"Choisissez un serveur ou saisissez une adresse.");
            else if (g_net == INVALID_SOCKET)
            {
                g_netStatus = T(L"Connecting...", L"Connexion...");
                g_status = g_netStatus;
                NetConnect(g_address);
            }
            break;
        case 1:   // Host: Launch Server in its own window (its console: commands, players, bans), then join it
        {
            const fs::path server = ExeDirectory() / L"Server" / L"Launch Server.exe";
            if (fs::exists(server))
                StatHost();   // achievements: a server hosted
            if (!fs::exists(server))
            {
                g_status = T(L"Server\\Launch Server.exe not found in the game folder.", L"Server\\Launch Server.exe introuvable dans le dossier du jeu.");
                break;
            }
            if (!ServerRunning())
            {
                // Its own console window, as when started from the folder; it keeps running after VI-MP closes.
                std::wstring cmd = L"\"" + server.wstring() + L"\" --no-setup";
                STARTUPINFOW si{ sizeof(si) };
                PROCESS_INFORMATION pi{};
                if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, server.parent_path().c_str(), &si, &pi))
                {
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                }
            }
            // Joined as soon as it listens (a first start can take a few seconds: resources, server list).
            for (int tries = 0; tries < 25; ++tries)
            {
                SOCKET probe = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
                sockaddr_in a{};
                a.sin_family = AF_INET;
                a.sin_port = htons(static_cast<u_short>(kDefaultPort));
                a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                const bool up = probe != INVALID_SOCKET && connect(probe, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0;
                if (probe != INVALID_SOCKET)
                    closesocket(probe);
                if (up)
                    break;
                Sleep(200);
            }
            g_address = L"127.0.0.1:" + std::to_wstring(kDefaultPort);
            g_netStatus = T(L"Starting your server...", L"Démarrage de votre serveur...");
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

    // VI-MP's side bar: an item chosen (0 Profile, 1 Servers, 2 Friends, 3 Settings, 4 Quit).
    void NavGo(HWND hwnd, int i)
    {
        if (i < 0 || i >= kNavItems || !NavEnabled(i) || (i == NavIndex() && g_screen != Screen::Account))
            return;
        if (g_screen == Screen::Settings && g_iniDirty)
            SaveSettingsIni();
        switch (i)
        {
        case 0: ShowScreen(hwnd, Screen::Profile); break;
        case 1:
            ShowScreen(hwnd, Screen::Account);
            g_accFocus = 0;
            break;
        case 2: ShowScreen(hwnd, Screen::Browser); break;
        case 3:
            ShowScreen(hwnd, Screen::Friends);
            RefreshFriends();   // where they are now
            break;
        case kNavSettings: ShowScreen(hwnd, Screen::Settings); break;
        default: MpButton(hwnd, 4); return;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // The previous / next item of the side bar (keys Page up / Page down, the pad's LB / RB).
    void NavStep(HWND hwnd, int dir)
    {
        const int at = std::max(0, NavIndex());
        for (int k = 1; k < kNavItems - 1; ++k)
        {
            const int i = (at + dir * k + 4 * (kNavItems - 1)) % (kNavItems - 1);   // Quit is left out
            if (NavEnabled(i))
            {
                NavGo(hwnd, i);
                return;
            }
        }
    }

    // Home's Play online: opens the server list (the player picks the server; nothing joins on its own).
    void QuickJoin(HWND hwnd)
    {
        ShowScreen(hwnd, Screen::Browser);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Home's two buttons: 0 Play online, 1 Rejoin the last session (no session yet: the server list).
    void ProfileCard(HWND hwnd, int i)
    {
        if (i == 0)
            QuickJoin(hwnd);
        else if (const ServerRow* last = LastSession())
        {
            g_address = last->address;
            ShowScreen(hwnd, Screen::Browser);
            MpButton(hwnd, 0);
        }
        else
            ShowScreen(hwnd, Screen::Browser);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Home's main menu (row i -> kHomeIds[i]): 0 Play online, 2 Solo (VI Launcher), 3 Server browser,
    // 4 Profile and friends, 5 Settings, 6 Quit. No Host row: a server is hosted with the dedicated server.
    void HomeMenu(HWND hwnd, int i)
    {
        switch (kHomeIds[std::clamp(i, 0, kHomeItems - 1)])
        {
        case 0: ProfileCard(hwnd, 0); return;
        case 2: MpButton(hwnd, 4); return;   // back to VI Launcher (solo)
        case 3: ShowScreen(hwnd, Screen::Browser); break;
        case 4:
            ShowScreen(hwnd, Screen::Friends);
            RefreshFriends();
            break;
        case 5: ShowScreen(hwnd, Screen::Settings); break;
        default:
            NetLeave();
            DestroyWindow(hwnd);
            return;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Profile: 0 choose a picture (copied next to VI-MP.ini), 1 back to Discord's picture.
    void AccountButton(HWND hwnd, int b)
    {
        std::error_code ec;
        if (b == 1)
            fs::remove(MyPictureFile(), ec);
        else
        {
            wchar_t file[MAX_PATH] = L"";
            OPENFILENAMEW of{};
            of.lStructSize = sizeof(of);
            of.hwndOwner = hwnd;
            of.lpstrFilter = L"Images (PNG, JPEG, BMP, GIF)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0";
            of.lpstrFile = file;
            of.nMaxFile = MAX_PATH;
            of.lpstrTitle = T(L"Your profile picture", L"Votre image de profil");
            of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if (!GetOpenFileNameW(&of))
                return;
            fs::copy_file(file, MyPictureFile(), fs::copy_options::overwrite_existing, ec);
        }
        LoadMyPicture();
        if (b == 0 && !g_myPicture)
        {
            fs::remove(MyPictureFile(), ec);
            MessageBoxW(hwnd, T(L"This picture could not be read.", L"Cette image n'a pas pu être lue."), L"VI-MP", MB_OK | MB_ICONWARNING);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // The server list's two lists: 0 public (master list), 1 recent.
    void ShowList(HWND hwnd, int tab)
    {
        if (tab == g_listTab)
            return;
        g_listTab = tab;
        g_selected = -1;
        g_mpFocus = 0;
        RefreshPings();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Friends: the row shown at k (online first) -> its index in g_friends.
    int FriendAt(int k)
    {
        std::vector<int> order(g_friends.size());
        for (std::size_t i = 0; i < order.size(); ++i)
            order[i] = static_cast<int>(i);
        // The same order as the list (on a server, online, offline), from the first one shown.
        const auto rank = [](const Friend& f) { return FriendSeen(f.id) ? 2 : f.online ? 1 : 0; };
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return rank(g_friends[a]) > rank(g_friends[b]); });
        k += g_friendScroll;
        return k >= 0 && k < static_cast<int>(order.size()) ? order[k] : -1;
    }

    void JoinFriend(HWND hwnd, int i)
    {
        if (i < 0 || i >= static_cast<int>(g_friends.size()))
            return;
        const Seen* seen = FriendSeen(g_friends[i].id);
        const std::wstring address = seen && !seen->address.empty() ? seen->address : g_friends[i].server;
        if (!address.empty() && address != L"local")
        {
            g_address = address;
            ShowScreen(hwnd, Screen::Browser);
            MpButton(hwnd, 0);
        }
    }

    // Friends' side: 0 add the typed Discord id, 1 refresh where they are.
    void FriendButton(HWND hwnd, int b)
    {
        if (b == 0)
        {
            if (g_friendInput.size() >= 15 && g_friendInput.find_first_not_of(L"0123456789") == std::wstring::npos)
            {
                AddFriend(Narrow(g_friendInput), L"", "");
                g_friendInput.clear();
                g_status.clear();
                RefreshFriends();
            }
            else
                g_status = T(L"A Discord id is a number of 17 to 20 digits (Discord: Settings > Advanced > Developer mode, then right click > Copy User ID).",
                             L"Un ID Discord est un nombre de 17 à 20 chiffres (Discord : Paramètres > Avancés > Mode développeur, puis clic droit > Copier l'identifiant).");
        }
        else if (b == 2)
        {
            // Copy my Discord id: what a friend types to add this player.
            const std::wstring id = Widen(g_discordId);
            bool copied = false;
            if (!id.empty() && OpenClipboard(hwnd))
            {
                EmptyClipboard();
                if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (id.size() + 1) * sizeof(wchar_t)))
                {
                    if (void* p = GlobalLock(mem))
                    {
                        memcpy(p, id.c_str(), (id.size() + 1) * sizeof(wchar_t));
                        GlobalUnlock(mem);
                        copied = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
                    }
                    if (!copied)
                        GlobalFree(mem);
                }
                CloseClipboard();
            }
            g_status = copied ? T(L"Your Discord id is copied: send it to a friend so they can add you.", L"Votre ID Discord est copié : envoyez-le à un ami pour qu'il vous ajoute.")
                              : T(L"No Discord id yet: link Discord first.", L"Pas encore d'ID Discord : liez d'abord Discord.");
        }
        else
            RefreshFriends();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Initialisation's buttons: browser state 0 = open Discord's page again; failed 0 = try again, 1 = quit.
    void InitButton(HWND hwnd, int b)
    {
        if (g_initState == InitState::Browser && b == 0)
            ShellExecuteW(nullptr, L"open", DiscordAuthUrl().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (g_initState == InitState::Failed && b == 0)
            StartInit(hwnd);
        else if (g_initState == InitState::Failed && b == 1)
            MpButton(hwnd, 4);
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // A line from the server.
    void OnNetLine(HWND hwnd, const std::wstring& line, bool fromServer)
    {
        const std::vector<std::wstring> f = Fields(line);
        const std::wstring& cmd = f[0];
        // The launcher's own events: only the launcher posts them, a server's line with one of these
        // names is dropped (security review, finding 7).
        if (fromServer)
        {
            static const wchar_t* const kOwn[] = { L"DISCORDTOKEN", L"DISCORDOK", L"DISCORDBAD", L"DISCORDFAIL", L"SERVERADDR", L"FAILED", L"CLOSED" };
            for (const wchar_t* own : kOwn)
                if (cmd == own)
                    return;
        }
        if ((cmd == L"DISCORDTOKEN" || cmd == L"DISCORDFAIL") && IsIconic(hwnd))
        {
            ShowWindow(hwnd, SW_RESTORE);   // back from the browser
            SetForegroundWindow(hwnd);
        }
        // VI-MP's Discord sign-in (Initialisation).
        if (cmd == L"DISCORDTOKEN" && f.size() >= 2)
        {
            g_discordToken = Narrow(f[1]);
            SaveDiscordToken(g_discordToken);
            g_initState = InitState::Checking;
            CheckDiscord(g_discordToken);
        }
        else if (cmd == L"DISCORDOK" && f.size() >= 3)
        {
            // Back from the browser's Discord page: VI-MP in front again.
            if (IsIconic(hwnd))
            {
                ShowWindow(hwnd, SW_RESTORE);
                ApplyMpDisplay(hwnd);
                SetForegroundWindow(hwnd);
            }
#if defined(VI_MP) && defined(VIMP_SOCIAL_SDK)
            social::Start();   // friends, Rich Presence and the global chat (linked once on this PC)
#endif
            g_discordId = Narrow(f[1]);
            g_discordName = f[2];
            g_discordAvatar = f.size() >= 4 ? Narrow(f[3]) : std::string();
            g_initState = InitState::Done;
            FetchAvatar(g_discordId, g_discordAvatar);
            // The first time, the in-game name is the Discord name.
            if (g_playerName == L"Username" || g_playerName.empty())
            {
                std::wstring name;
                for (const wchar_t ch : g_discordName)
                    if ((iswalnum(ch) || ch == L'_' || ch == L'-' || (ch == L' ' && !name.empty() && name.back() != L' ')) && name.size() < 20)
                        name += ch;
                if (!name.empty())
                {
                    g_playerName = name;
                    WritePrefs();
                }
            }
            if (g_screen == Screen::Init)
                ShowScreen(hwnd, Screen::Profile);
            RefreshPings();
            RefreshFriends();
            for (const Friend& fr : g_friends)
                FetchAvatar(fr.id, fr.avatar);
        }
        else if (cmd == L"DISCORDBAD")
        {
            // The kept token is no longer good: Discord's page again.
            ForgetDiscordToken();
            g_discordToken.clear();
            g_initState = InitState::Browser;
            DiscordBrowserLogin();
        }
        else if (cmd == L"DISCORDFAIL")
        {
            const std::wstring why = f.size() >= 2 ? f[1] : L"";
            g_initState = InitState::Failed;
            g_initError = why == L"net" ? T(L"Discord cannot be reached: check your Internet connection.", L"Discord est injoignable : vérifiez votre connexion Internet.")
                        : why == L"port" ? T(L"Discord sign-in: port 53134 is busy (another VI-MP?).", L"Connexion Discord : le port 53134 est occupé (un autre VI-MP ?).")
                        : why == L"timeout" ? T(L"Discord sign-in took too long.", L"La connexion Discord a pris trop de temps.")
                                            : T(L"Discord sign-in cancelled: VI-MP needs it.", L"Connexion Discord annulée : VI-MP en a besoin.");
        }
        // Joining a server: it asks who we are.
        else if (cmd == L"NEEDDISCORD")
        {
            if (g_discordToken.empty())
            {
                g_status = T(L"Not signed in with Discord: restart VI-MP.", L"Non connecté à Discord : relancez VI-MP.");
                NetLeave();
            }
            else
            {
                NetSend(HwidLine(f.size() >= 2 ? Narrow(f[1]) : std::string()));   // this PC, for the server's bans
                NetSend(L"DISCORD\t" + Widen(g_discordToken));
            }
        }
        else if (cmd == L"NEEDAUTH")
        {
            g_status = T(L"This server is too old for this VI-MP.", L"Ce serveur est trop ancien pour ce VI-MP.");
            NetLeave();
        }
        else if (cmd == L"PROFILES")
        {
            // name|discord id|avatar per player: their pictures, and the + to add them as friends.
            // At most 128 players and 32-letter names (security review, finding 12).
            for (std::size_t i = 1; i < f.size() && i <= 128; ++i)
            {
                const auto a1 = f[i].find(L'|'), a2 = a1 == std::wstring::npos ? a1 : f[i].find(L'|', a1 + 1);
                if (a2 == std::wstring::npos || a1 == 0 || a1 > 32 || a2 - a1 - 1 > 20 || f[i].size() - a2 - 1 > 64)
                    continue;
                const std::wstring name = f[i].substr(0, a1);
                const std::string id = Narrow(f[i].substr(a1 + 1, a2 - a1 - 1)), avatar = Narrow(f[i].substr(a2 + 1));
                g_profiles[name] = { id, avatar };
                FetchAvatar(id, avatar);
                // A friend's name and picture follow their Discord profile.
                for (Friend& fr : g_friends)
                    if (fr.id == id && (fr.name != name || fr.avatar != avatar))
                    {
                        fr.name = name;
                        fr.avatar = avatar;
                        SaveFriends();
                    }
            }
        }
        else if (cmd == L"AUTHOK" && f.size() >= 2)
            g_discordName = f[1];
        else if (cmd == L"KICK" && f.size() >= 2 && f[1].find(L"password") != std::wstring::npos && g_address.find(L'@') == std::wstring::npos)
        {
            // A server with a password, joined without it: asked, then joined again with it.
            const std::wstring server = g_address;
            const std::wstring password = AskPassword(hwnd, server);
            if (password.empty())
                g_status = T(L"This server has a password.", L"Ce serveur a un mot de passe.");
            else
            {
                NetLeave();
                g_address = password + L"@" + server;
                g_netStatus = T(L"Connecting...", L"Connexion...");
                g_status = g_netStatus;
                NetConnect(g_address);
                g_address = server;   // the box keeps the address, not the password
            }
        }
        else if (cmd == L"KICK" && f.size() >= 2 && f[1].find(L"Version mismatch") != std::wstring::npos)
        {
            // Not the server's VI-AIO version: said in a box, in the player's language (English / French).
            const std::wstring& text = f[1];
            const auto cut = text.find(L"  /  ");
            const std::wstring said = cut == std::wstring::npos ? text : g_lang == 1 ? text.substr(cut + 5) : text.substr(0, cut);
            g_status = said;
            MessageBoxW(hwnd, said.c_str(), L"VI-MP", MB_OK | MB_ICONWARNING);
        }
        else if (cmd == L"AUTHFAIL" || cmd == L"KICK")
            g_status = f.size() >= 2 ? f[1] : cmd;
        else if (cmd == L"WELCOME")
        {
            g_lobbyName = f.size() >= 2 ? f[1] : L"";
            g_lobbyMotd = f.size() >= 3 ? f[2] : L"";
            g_serverId.clear();
            if (f.size() >= 4)
                for (const wchar_t ch : f[3])
                    if (g_serverId.size() < 32 && iswxdigit(ch))
                        g_serverId += ch;
            g_chat.clear();
            // No lobby: the page stays (Servers), saying the server is joined; the game starts once ready.
            g_status = T(L"Joining ", L"Connexion à ") + g_lobbyName + L"...";
            RememberServer(g_mpServer, g_lobbyName);   // the list keeps the servers joined
            g_srvLoading = {};
            g_autoPlay = true;                         // no lobby: the game starts once ready
        }
        else if (cmd == L"SERVERADDR" && f.size() >= 2)
            g_mpServer = f[1];
        else if (cmd == L"SESSION" && f.size() >= 2)
            g_mpSession = f[1];
        else if (cmd == L"LOADING")
        {
            OnServerLoading(f);
            MaybeAutoPlay(hwnd);
        }
        else if (cmd == L"FILES" || cmd == L"FILE" || cmd == L"FILESEND" || cmd == L"FDATA" || cmd == L"FEND")
        {
            OnServerFiles(cmd, f);
            if (cmd == L"FILESEND" || cmd == L"FEND")
                MaybeAutoPlay(hwnd);
        }
        else if (cmd == L"ASSETDATA" || cmd == L"ASSETEND")
        {
            OnServerAsset(f, cmd == L"ASSETEND");
            if (cmd == L"ASSETEND")
                MaybeAutoPlay(hwnd);
        }
        else if (cmd == L"PLAYERS")
        {
            g_lobbyPlayers.assign(f.begin() + 1, f.end());
#if defined(VI_MP) && defined(VIMP_SOCIAL_SDK)
            if (!g_lobbyName.empty())
                social::Presence(g_lobbyName, static_cast<int>(g_lobbyPlayers.size()), JoinedSlots());   // Discord: the players now
#endif
        }
        else if (cmd == L"CHAT" && f.size() >= 3)
            AddChat(f[1] == L"*" ? L"\x2022 " + f[2] : f[1] + L" : " + f[2]);
        else if (cmd == L"FAILED")
            g_status = f.size() >= 2 && !f[1].empty() ? f[1] : std::wstring(T(L"Could not reach the server.", L"Impossible de joindre le serveur."));
        else if (cmd == L"CLOSED")
        {
            if (g_screen == Screen::Lobby)
                g_screen = Screen::Browser;
            if (g_status.empty())
                g_status = T(L"Disconnected from the server.", L"Déconnecté du serveur.");
            g_lobbyPlayers.clear();
            g_mpSession.clear();
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }


    void OnAct(HWND hwnd, Act act)
    {
        if (act == Act::None)
            return;
        // VI-MP: Page up / down (LB / RB) go through the side bar; Left / Right too where they do nothing else.
        if (g_screen == Screen::Init)
        {
            // Initialisation: Try again / Quit (Back quits).
            const int count = g_initState == InitState::Failed ? 2 : g_initState == InitState::Browser ? 1 : 0;
            if ((act == Act::Left || act == Act::Right) && count == 2)
                g_initFocus = 1 - g_initFocus;
            else if (act == Act::Ok && count)
                InitButton(hwnd, std::min(g_initFocus, count - 1));
            else if (act == Act::Back)
                MpButton(hwnd, 4);
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        // The server list: Left / Right go from one list to the other (public, recent).
        if (IsMp() && g_screen == Screen::Browser && (act == Act::Left || act == Act::Right))
        {
            ShowList(hwnd, std::clamp(g_listTab + (act == Act::Left ? -1 : 1), 0, 2));
            return;
        }
        // Settings: LB / RB (PgUp / PgDn) go from one section's tab to the next.
        if (!IsMp() && g_screen == Screen::Settings && (act == Act::PrevTab || act == Act::NextTab))   // VI-MP: LB/RB are its pages
        {
            JumpSection(act == Act::PrevTab ? -1 : 1);
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        if (act == Act::PrevTab || act == Act::NextTab ||
            (IsMp() && (act == Act::Left || act == Act::Right) && (g_screen == Screen::Lobby || g_screen == Screen::Friends)))
        {
            if (IsMp())
                NavStep(hwnd, act == Act::PrevTab || act == Act::Left ? -1 : 1);
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        switch (g_screen)
        {
        case Screen::Init:
            break;
        case Screen::Account:
            if (act == Act::Up || act == Act::Left)
                g_accFocus = (g_accFocus + 2) % 3;
            else if (act == Act::Down || act == Act::Right)
                g_accFocus = (g_accFocus + 1) % 3;
            else if (act == Act::Ok && g_accFocus > 0)
                AccountButton(hwnd, g_accFocus - 1);
            else if (act == Act::Back)
                ShowScreen(hwnd, Screen::Profile);
            break;
        case Screen::Friends:
        {
            const int n = std::min(static_cast<int>(g_friends.size()), VisibleFriends()), total = n + 4;   // friends, the id field, Add, Refresh, Copy my id
            const int more = static_cast<int>(g_friends.size()) - VisibleFriends();
            if (act == Act::Up && g_friendFocus == 0 && g_friendScroll > 0)
                --g_friendScroll;   // past the top: the list moves
            else if (act == Act::Down && g_friendFocus == n - 1 && g_friendScroll < more)
                ++g_friendScroll;
            else if (act == Act::Up || act == Act::Down)
                g_friendFocus = (g_friendFocus + (act == Act::Up ? total - 1 : 1)) % total;
            else if (act == Act::Ok)
            {
                if (g_friendFocus < n)
                    JoinFriend(hwnd, FriendAt(g_friendFocus));
                else if (g_friendFocus == n)
                    FriendButton(hwnd, 0);
                else
                    FriendButton(hwnd, g_friendFocus - n - 1);
            }
            else if (act == Act::Back)
                ShowScreen(hwnd, Screen::Profile);
            break;
        }
        case Screen::Profile:
            // Home: Up / Down the main menu, Left / Right the mode Play online looks for.
            if (act == Act::Up || act == Act::Down)
                g_cardFocus = (g_cardFocus + (act == Act::Up ? kHomeItems - 1 : 1)) % kHomeItems;
            else if (act == Act::Left || act == Act::Right)
            {
                const int n = static_cast<int>(g_homeModeNames.size());
                if (n)
                    g_homeMode = (g_homeMode + 1 + (act == Act::Left ? n : 1)) % (n + 1) - 1;
            }
            else if (act == Act::Ok)
            {
                HomeMenu(hwnd, g_cardFocus);
                return;
            }
            else if (act == Act::Back)
                MpButton(hwnd, 4);
            break;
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
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::ModsFolder)
                OpenModsFolder(hwnd);
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::Bind)
                g_capture = static_cast<int>(g_rows[g_rowFocus].option);
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::KeysReset)
                ResetKeys();
            else if (act == Act::Ok && RowHasValue(g_rows[g_rowFocus]))
                ChangeRow(hwnd, g_rows[g_rowFocus], 1);
            else if (act == Act::Ok && g_rows[g_rowFocus].kind == RowKind::Name)
                MoveRowFocus(1);
            if (act == Act::Back)
            {
                if (g_iniDirty)
                    SaveSettingsIni();
                // VI-MP: back to the server list (no lobby).
                g_screen = !IsMp() ? Screen::Menu : Screen::Browser;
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
            const int n = ServerCount(), total = n + 1 + kMpButtons;   // servers, address, the buttons
            if (act == Act::Up || act == Act::Down)
                g_mpFocus = (g_mpFocus + (act == Act::Up ? total - 1 : 1)) % total;
            else if (act == Act::Ok)
            {
                if (g_mpFocus < n)
                {
                    g_selected = g_mpFocus;
                    g_address = Shown(g_mpFocus).address;
                    g_mpFocus = n + 1;   // to Join
                }
                else if (g_mpFocus == n)
                    g_mpFocus = n + 1;
                else
                    MpButton(hwnd, g_mpFocus - n - 1);
            }
            else if (act == Act::Back)
                ShowScreen(hwnd, Screen::Profile);
            break;
        }
        case Screen::Bench:
        {
            const int first = g_benchOk ? 0 : 1;
            if (act == Act::Up || act == Act::Down)
                g_benchFocus = std::clamp(g_benchFocus + (act == Act::Up ? -1 : 1), first, 2);
            else if (act == Act::PrevTab || act == Act::NextTab)   // PgUp/PgDn, LB/RB: the report scrolls
                g_benchScroll = std::clamp(g_benchScroll + (act == Act::PrevTab ? -240 : 240), 0, g_benchMax);
            else if (act == Act::Ok)
                BenchButton(hwnd, std::max(g_benchFocus, first));
            else if (act == Act::Back)
                BenchButton(hwnd, 2);
            break;
        }
        case Screen::Lobby:
            if (act == Act::Up || act == Act::Down)
                g_lobbyFocus = (g_lobbyFocus + (act == Act::Up ? 2 : 1)) % 3;
            else if (act == Act::Ok && !g_chatInput.empty())
            {
                NetSend(L"CHAT	" + g_chatInput);
                g_chatInput.clear();
            }
            else if (act == Act::Ok)
                LobbyButton(hwnd, g_lobbyFocus);
            else if (act == Act::Back)
                LobbyButton(hwnd, 2);
            break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    // Mouse: what is under the point, as a focus.
    void HoverAt(POINT pt)
    {
        switch (g_screen)
        {
        case Screen::Init:
            for (int b = 0; b < 2; ++b)
                if (PtInRect(&g_initButtons[b], pt))
                    g_initFocus = b;
            break;
        case Screen::Friends:
        {
            const int n = std::min(static_cast<int>(g_friends.size()), VisibleFriends());
            for (int k = 0; k < n; ++k)
            {
                const RECT r = FriendRect(k);
                if (PtInRect(&r, pt))
                    g_friendFocus = k;
            }
            if (PtInRect(&g_friendField, pt))
                g_friendFocus = n;
            for (int b = 0; b < 3; ++b)
                if (PtInRect(&g_friendButtons[b], pt))
                    g_friendFocus = n + 1 + b;
            break;
        }
        case Screen::Profile:
            for (int i = 0; i < kHomeItems; ++i)
                if (PtInRect(&g_homeMenu[i], pt))
                    g_cardFocus = i;
            break;
        case Screen::Account:
            if (PtInRect(&g_accField, pt))
                g_accFocus = 0;
            for (int b = 0; b < 2; ++b)
                if (PtInRect(&g_accButtons[b], pt))
                    g_accFocus = b + 1;
            break;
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
            for (int b = 0; b < kMpButtons; ++b)
                if (PtInRect(&g_buttons[b], pt))
                    g_mpFocus = n + 1 + b;
            break;
        }
        case Screen::Lobby:
            for (int b = 0; b < 3; ++b)
                if (PtInRect(&g_lobbyButtons[b], pt))
                    g_lobbyFocus = b;
            break;
        case Screen::Bench:
            for (int b = g_benchOk ? 0 : 1; b < 3; ++b)
                if (PtInRect(&g_benchButtons[b], pt))
                    g_benchFocus = b;
            break;
        default:
            break;
        }
    }

    bool OverSomething(POINT pt)
    {
        if (PtInRect(&g_hint[0], pt) || PtInRect(&g_hint[1], pt) || (g_screen == Screen::Menu && (PtInRect(&g_updateButton[0], pt) || PtInRect(&g_updateButton[1], pt))))
            return true;
        if (IsMp() && g_screen != Screen::Init)
            for (int i = 0; i < kNavItems; ++i)
                if (PtInRect(&g_nav[i], pt) && NavEnabled(i))
                    return true;
        switch (g_screen)
        {
        case Screen::Init:
            return PtInRect(&g_initButtons[0], pt) || PtInRect(&g_initButtons[1], pt);
        case Screen::Friends:
        {
            for (const RECT& r : g_friendJoin)
                if (PtInRect(&r, pt))
                    return true;
            for (const RECT& r : g_friendRemove)
                if (PtInRect(&r, pt))
                    return true;
            return PtInRect(&g_friendField, pt) || PtInRect(&g_friendButtons[0], pt) || PtInRect(&g_friendButtons[1], pt) || PtInRect(&g_friendButtons[2], pt) ||
                   PtInRect(&g_homeLinks[1], pt) || PtInRect(&g_profilePic, pt) || PtInRect(&g_picBubbleRows[0], pt) || PtInRect(&g_picBubbleRows[1], pt);
        }
        case Screen::Profile:
        {
            if (PtInRect(&g_cards[0], pt) || PtInRect(&g_cards[1], pt) || PtInRect(&g_homeLinks[0], pt) || PtInRect(&g_homeMe, pt) ||
                PtInRect(&g_recPage, pt) || PtInRect(&g_newsMore, pt))
                return true;
            for (int k = 0; k < 3; ++k)
                if (PtInRect(&g_recJoin[k], pt) || PtInRect(&g_recStar[k], pt) || PtInRect(&g_recPills[k], pt))
                    return true;
            for (const RECT& r : g_homeMenu)
                if (PtInRect(&r, pt))
                    return true;
            for (const RECT& r : g_homeModes)
                if (PtInRect(&r, pt))
                    return true;
            for (const RECT& r : g_friendJoin)
                if (PtInRect(&r, pt))
                    return true;
            return false;
        }
        case Screen::Account:
            return PtInRect(&g_accField, pt) || PtInRect(&g_accButtons[0], pt) || PtInRect(&g_accButtons[1], pt) || PtInRect(&g_homeLinks[0], pt);
        case Screen::Menu:
            for (const RECT& r : g_tiles)
                if (PtInRect(&r, pt))
                    return true;
            return false;
        case Screen::Settings:
            for (const auto& [header, r] : g_tabRects)
                if (PtInRect(&r, pt))
                    return true;
            return RowAt(pt) >= 0 || PtInRect(&g_track, pt);
        case Screen::Browser:
        {
            for (int i = 0; i < ServerCount(); ++i)
            {
                const RECT r = ServerRect(i);
                if (PtInRect(&r, pt))
                    return true;
            }
            for (int b = 0; b < kMpButtons; ++b)
                if (PtInRect(&g_buttons[b], pt))
                    return true;
            for (const RECT& c : g_filterChips)
                if (PtInRect(&c, pt))
                    return true;
            for (const RECT& st : g_starRects)
                if (PtInRect(&st, pt))
                    return true;
            return PtInRect(&g_addressBox, pt) || PtInRect(&g_listTabs[0], pt) || PtInRect(&g_listTabs[1], pt) || PtInRect(&g_listTabs[2], pt);
        }
        case Screen::Lobby:
            return PtInRect(&g_lobbyButtons[0], pt) || PtInRect(&g_lobbyButtons[1], pt) || PtInRect(&g_lobbyButtons[2], pt);
        case Screen::Bench:
            return (g_benchOk && PtInRect(&g_benchButtons[0], pt)) || PtInRect(&g_benchButtons[1], pt) || PtInRect(&g_benchButtons[2], pt);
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

#include "debug_overlay.inc"

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_DPICHANGED:
            if (IsMp())
            {
                ApplyMpDisplay(hwnd);   // another screen scale: the window and the menus follow
                return 0;
            }
            break;
        case WM_CREATE:
        {
            g_main = hwnd;
            Layout(LogicalRect(hwnd));
            SetTimer(hwnd, kAnimTimer, 16, nullptr);
            SetTimer(hwnd, debugview::kTimer, 250, nullptr);   // debug mode: the log window over the game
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
            pt = ToLayout(hwnd, pt);
            if (LOWORD(lp) == HTCLIENT && OverSomething(pt))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        }
        case WM_MOUSEMOVE:
        {
            const POINT pt = ToLayout(hwnd, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) });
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
            else if (g_screen == Screen::Account)
            {
                g_achScroll = std::clamp(g_achScroll - GET_WHEEL_DELTA_WPARAM(wp) * 60 / WHEEL_DELTA, 0, g_achMax);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (g_screen == Screen::Friends)
            {
                g_friendScroll = std::clamp(g_friendScroll - GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA,
                                            0, std::max(0, static_cast<int>(g_friends.size()) - VisibleFriends()));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (g_screen == Screen::Bench)
            {
                g_benchScroll = std::clamp(g_benchScroll - GET_WHEEL_DELTA_WPARAM(wp) * 60 / WHEEL_DELTA, 0, g_benchMax);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN:
        {
            const POINT pt = ToLayout(hwnd, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) });
            SetCapture(hwnd);
            g_capture = -1;   // a Keyboard row waiting for a key: a left click cancels (on a Keyboard row, it waits again)
            if (g_screen == Screen::Settings && PtInRect(&g_track, pt))
            {
                g_dragThumb = true;
                ScrollTo(pt.y);
                return 0;
            }
            if (IsMp() && PtInRect(&g_downloadCancel, pt))
            {
                CancelDownload();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (IsMp() && g_screen != Screen::Init && MusicClick(pt))
            {
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            HoverAt(pt);
            if (IsMp() && g_screen != Screen::Init)
                for (int i = 0; i < kNavItems; ++i)
                    g_navAnim[i].down = PtInRect(&g_nav[i], pt) && NavEnabled(i);
            if (g_screen == Screen::Init)
                for (int b = 0; b < 2; ++b)
                    g_initAnim[b].down = PtInRect(&g_initButtons[b], pt) != 0;
            if (g_screen == Screen::Friends)
                for (int b = 0; b < 3; ++b)
                    g_friendAnim[b].down = PtInRect(&g_friendButtons[b], pt) != 0;
            if (g_screen == Screen::Profile)
                for (int i = 0; i < 2; ++i)
                    g_cardAnim[i].down = PtInRect(&g_cards[i], pt) != 0;
            if (g_screen == Screen::Account)
                for (int b = 0; b < 2; ++b)
                    g_accAnim[b].down = PtInRect(&g_accButtons[b], pt) != 0;
            if (g_screen == Screen::Menu)
                for (int i = 0; i < 4; ++i)
                    g_tileAnim[i].down = PtInRect(&g_tiles[i], pt) != 0;
            if (g_screen == Screen::Browser)
                for (int b = 0; b < kMpButtons; ++b)
                    g_buttonAnim[b].down = PtInRect(&g_buttons[b], pt) != 0;
            if (g_screen == Screen::Lobby)
                for (int b = 0; b < 3; ++b)
                    g_lobbyAnim[b].down = PtInRect(&g_lobbyButtons[b], pt) != 0;
            if (g_screen == Screen::Bench)
                for (int b = 0; b < 3; ++b)
                    g_benchAnim[b].down = PtInRect(&g_benchButtons[b], pt) != 0;
            return 0;
        }
        case WM_LBUTTONUP:
        {
            const POINT pt = ToLayout(hwnd, { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) });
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
            // VI-MP's side bar.
            if (IsMp())
                for (int i = 0; i < kNavItems; ++i)
                    if (g_navAnim[i].down)
                    {
                        g_navAnim[i].down = false;
                        if (PtInRect(&g_nav[i], pt))
                        {
                            NavGo(hwnd, i);
                            return 0;
                        }
                    }
            switch (g_screen)
            {
            case Screen::Init:
                for (int b = 0; b < 2; ++b)
                    if (g_initAnim[b].down)
                    {
                        g_initAnim[b].down = false;
                        if (PtInRect(&g_initButtons[b], pt))
                            InitButton(hwnd, b);
                    }
                break;
            case Screen::Friends:
            {
                // The picture's bubble: a row does its action; any other click closes it.
                if (g_picBubble)
                {
                    g_picBubble = false;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    for (int b = 0; b < 2; ++b)
                        if (PtInRect(&g_picBubbleRows[b], pt))
                            AccountButton(hwnd, b);
                    break;
                }
                if (PtInRect(&g_profilePic, pt))
                {
                    g_picBubble = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
                if (PtInRect(&g_homeLinks[1], pt))
                {
                    ShowScreen(hwnd, Screen::Account);   // Edit profile
                    g_accFocus = 0;
                    break;
                }
                for (int b = 0; b < 3; ++b)
                    if (g_friendAnim[b].down)
                    {
                        g_friendAnim[b].down = false;
                        if (PtInRect(&g_friendButtons[b], pt))
                            FriendButton(hwnd, b);
                    }
                for (std::size_t i = 0; i < g_friendJoin.size(); ++i)
                    if (PtInRect(&g_friendJoin[i], pt))
                    {
                        JoinFriend(hwnd, static_cast<int>(i));
                        break;
                    }
                for (std::size_t i = 0; i < g_friendRemove.size() && i < g_friends.size(); ++i)
                    if (PtInRect(&g_friendRemove[i], pt))
                    {
                        RemoveFriend(g_friends[i].id);
                        break;
                    }
                break;
            }
            case Screen::Account:
                for (int b = 0; b < 2; ++b)
                    if (g_accAnim[b].down)
                    {
                        g_accAnim[b].down = false;
                        if (PtInRect(&g_accButtons[b], pt))
                            AccountButton(hwnd, b);
                    }
                if (PtInRect(&g_homeLinks[0], pt))
                    ShowScreen(hwnd, Screen::Friends);
                break;
            case Screen::Profile:
                for (int i = 0; i < 2; ++i)
                    if (g_cardAnim[i].down)
                    {
                        g_cardAnim[i].down = false;
                        if (PtInRect(&g_cards[i], pt))
                            ProfileCard(hwnd, i);
                    }
                // Home: the main menu, the modes, Join on a friend, "See all" (Friends page).
                for (int i = 0; i < kHomeItems; ++i)
                    if (PtInRect(&g_homeMenu[i], pt))
                    {
                        HomeMenu(hwnd, i);
                        return 0;
                    }
                for (int k = 0; k < 3; ++k)
                    if (PtInRect(&g_homeModes[k], pt))
                        g_homeMode = g_homeMode == k ? -1 : k;
                for (std::size_t i = 0; i < g_friendJoin.size(); ++i)
                    if (PtInRect(&g_friendJoin[i], pt))
                    {
                        JoinFriend(hwnd, static_cast<int>(i));
                        break;
                    }
                if (PtInRect(&g_homeLinks[0], pt) || PtInRect(&g_homeMe, pt))
                {
                    ShowScreen(hwnd, Screen::Friends);
                    RefreshFriends();
                }
                // Recommended & favorite servers: Join, the star, the filters, the page.
                for (int k = 0; k < 3; ++k)
                {
                    if (PtInRect(&g_recJoin[k], pt) && !g_recAddress[k].empty())
                    {
                        g_address = g_recAddress[k];
                        ShowScreen(hwnd, Screen::Browser);
                        MpButton(hwnd, 0);
                        return 0;
                    }
                    if (PtInRect(&g_recStar[k], pt) && !g_recAddress[k].empty())
                    {
                        ServerRow row;
                        row.address = g_recAddress[k];
                        for (const ServerRow& sv : g_servers)
                            if (sv.address == row.address)
                                row = sv;
                        for (const auto& [address, name] : ReadFavorites())
                            if (address == row.address && row.name.empty())
                                row.name = name;
                        ToggleFavorite(row);
                    }
                    if (PtInRect(&g_recPills[k], pt))
                    {
                        g_recFilter = k;
                        g_recPageNo = 0;
                    }
                }
                if (PtInRect(&g_recPage, pt))
                    g_recPageNo = (g_recPageNo + 1) % std::max(1, g_recPages);
                if (PtInRect(&g_newsMore, pt))
                    ShellExecuteW(hwnd, L"open", L"https://github.com/elaaabozak/VI-MP/releases", nullptr, nullptr, SW_SHOWNORMAL);
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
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
                for (const auto& [header, r] : g_tabRects)
                    if (PtInRect(&r, pt))
                    {
                        GoToSection(header);
                        break;
                    }
                if (const int i = RowAt(pt); i >= 0)
                {
                    g_rowFocus = i;
                    const Row& row = g_rows[i];
                    const RECT v = ValueRect(RowRect(i));
                    if (row.kind == RowKind::Back)
                        OnAct(hwnd, Act::Back);
                    else if (row.kind == RowKind::Bench)
                        StartBenchmark(hwnd);
                    else if (row.kind == RowKind::ModsFolder)
                        OpenModsFolder(hwnd);
                    else if (row.kind == RowKind::Bind)
                        g_capture = static_cast<int>(row.option);
                    else if (row.kind == RowKind::KeysReset)
                        ResetKeys();
                    else if (RowHasValue(row))
                        // The < arrow goes back; the > arrow, and anywhere else on the row, forward.
                        ChangeRow(hwnd, row, !IsToggle(row) && row.kind != RowKind::Music && PtInRect(&v, pt) && pt.x >= ValueArrows(v) && pt.x < ValueArrows(v) + 31 ? -1 : 1);
                }
                break;
            case Screen::Updates:
                OnAct(hwnd, Act::Back);
                break;
            case Screen::Browser:
            {
                for (int t = 0; t < 3; ++t)
                    if (PtInRect(&g_listTabs[t], pt))
                        ShowList(hwnd, t);
                bool starred = false;
                for (std::size_t k = 0; k < g_starRects.size() && static_cast<int>(k) < ServerCount(); ++k)
                    if (PtInRect(&g_starRects[k], pt))
                    {
                        ToggleFavorite(Shown(static_cast<int>(k)));
                        if (g_listTab == 2)
                            RefreshPings();
                        starred = true;
                        break;
                    }
                if (starred)
                {
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
                for (int c = 0; c < kFilterChips; ++c)
                    if (PtInRect(&g_filterChips[c], pt))
                        ChipClick(c);
                const int n = std::min(ServerCount(), kMaxServers);
                for (int i = 0; i < n; ++i)
                {
                    const RECT r = ServerRect(i);
                    if (PtInRect(&r, pt))
                    {
                        g_selected = i;
                        g_address = Shown(i).address;
                    }
                }
                for (int b = 0; b < kMpButtons; ++b)
                    if (g_buttonAnim[b].down)
                    {
                        g_buttonAnim[b].down = false;
                        if (PtInRect(&g_buttons[b], pt))
                            MpButton(hwnd, b);
                    }
                break;
            }
            case Screen::Bench:
                for (int b = 0; b < 3; ++b)
                    if (g_benchAnim[b].down)
                    {
                        g_benchAnim[b].down = false;
                        if (PtInRect(&g_benchButtons[b], pt) && (b > 0 || g_benchOk))
                            BenchButton(hwnd, b);
                    }
                break;
            case Screen::Lobby:
                for (const auto& [r, name] : g_lobbyAdd)
                    if (PtInRect(&r, pt))
                    {
                        const auto& prof = g_profiles[name];
                        if (IsFriend(prof.first))
                            RemoveFriend(prof.first);
                        else
                            AddFriend(prof.first, name, prof.second);
                    }
                for (int b = 0; b < 3; ++b)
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
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN:
            if (g_capture >= 0)
            {
                // A Keyboard row waits: this mouse button is its new key.
                const UINT vk = msg == WM_RBUTTONDOWN ? VK_RBUTTON : msg == WM_MBUTTONDOWN ? VK_MBUTTON
                                : GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
                BindKey(static_cast<std::size_t>(g_capture), VkName(vk));
                g_capture = -1;
                g_swallowUp = true;   // its button-up is not Back
                InvalidateRect(hwnd, nullptr, FALSE);
                return msg == WM_XBUTTONDOWN ? TRUE : 0;
            }
            break;
        case WM_RBUTTONUP:   // right click: back (not on the main menu, where back quits)
            if (g_swallowUp)
            {
                g_swallowUp = false;
                return 0;
            }
            if (g_screen != Screen::Menu)
                OnAct(hwnd, Act::Back);
            return 0;
        case WM_XBUTTONUP:   // the mouse's back button
            if (g_swallowUp)
            {
                g_swallowUp = false;
                return TRUE;
            }
            if (GET_XBUTTON_WPARAM(wp) == XBUTTON1 && g_screen != Screen::Menu)
                OnAct(hwnd, Act::Back);
            return TRUE;
        case WM_MOUSELEAVE:
            g_mouse = { -1, -1 };
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SYSKEYDOWN:   // Alt, and F10: only while a Keyboard row waits for a key
            if (g_capture < 0)
                break;
            [[fallthrough]];
        case WM_KEYDOWN:
            if (g_capture >= 0)
            {
                // A Keyboard row waits: this key is its new one (Esc: none taken).
                const std::size_t b = static_cast<std::size_t>(g_capture);
                g_capture = -1;
                if (wp != VK_ESCAPE)
                    if (const std::string name = VkName(static_cast<UINT>(wp)); !name.empty())
                        BindKey(b, name);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == VK_TAB)
                wp = (GetKeyState(VK_SHIFT) & 0x8000) ? VK_UP : VK_DOWN;
            OnAct(hwnd, KeyAct(wp));
            return 0;
        case WM_CHAR:
        {
            const wchar_t ch = static_cast<wchar_t>(wp);
            std::wstring* field = nullptr;
            if ((g_screen == Screen::Settings && g_rows[g_rowFocus].kind == RowKind::Name) || (g_screen == Screen::Account && g_accFocus == 0))
                field = &g_playerName;
            else if (g_screen == Screen::Browser && g_mpFocus == ServerCount())
                field = &g_address;
            else if (g_screen == Screen::Friends && g_friendFocus == std::min(static_cast<int>(g_friends.size()), VisibleFriends()))
            {
                // A Discord id: digits only.
                if (ch == 8 && !g_friendInput.empty())
                    g_friendInput.pop_back();
                else if (ch >= L'0' && ch <= L'9' && g_friendInput.size() < 20)
                    g_friendInput += ch;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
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
            else if (field == &g_playerName && field->size() < 20 &&
                     (iswalnum(ch) || ch == L'_' || ch == L'-' || (ch == L' ' && !field->empty() && field->back() != L' ')))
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
            const bool piece = wp == 0 && (line->rfind(L"ASSETDATA", 0) == 0 || line->rfind(L"FDATA", 0) == 0);
            OnNetLine(hwnd, *line, wp == 0);   // wParam 1: the launcher's own event (PostLine), 0: a server's line
            delete line;
            if (piece && g_assetQueued > 0)
                --g_assetQueued;
            // A download repaints a few times a second, not for every piece.
            static std::uint64_t lastPiecePaint = 0;
            if (!piece || GetTickCount64() - lastPiecePaint > 120)
            {
                lastPiecePaint = GetTickCount64();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case kAvatarDone:
        {
            auto* done = reinterpret_cast<std::pair<std::string, Image>*>(lp);
            if (done->second)
            {
                if (auto old = g_avatars.find(done->first); old != g_avatars.end() && old->second.bmp)
                    DeleteObject(old->second.bmp);
                g_avatars[done->first] = done->second;
            }
            else
                g_avatarAsked.erase(done->first);   // asked again later
            delete done;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kMasterList:
        {
            auto* rows = reinterpret_cast<std::vector<ServerRow>*>(lp);
            ApplyMasterList(LOWORD(wp), HIWORD(wp) != 0, rows);
            delete rows;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kServerInfo:
        {
            auto* info = reinterpret_cast<ServerInfo*>(lp);
            ApplyServerInfo(*info);
            delete info;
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
            // The results on their own screen; the launcher stays open (Close goes back to the settings).
            LayerLog(L"benchmark: game ended");
            BuildBenchResults();
            RestoreBenchFrameGen();
            g_benchFocus = 0;
            g_benchCopied = false;
            ShowScreen(hwnd, Screen::Bench);
            ShowWindow(hwnd, SW_SHOW);
            if (IsIconic(hwnd))
                ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
            return 0;
        case kBackToBrowser:
            if (IsMp())
            {
                g_backToBrowser = true;
                LayerLog(L"the game disconnects: back to the server browser once it has closed");
            }
            return 0;
        case kGameEnded:
            if (g_benchActive)
                return 0;   // a benchmark: its results screen stays
            if (IsMp() && g_backToBrowser)
            {
                // "Disconnect" in the game: leave the server, VI-MP comes back on its server browser.
                g_backToBrowser = false;
                LayerLog(L"game ended (disconnect): server browser");
                NetLeave();
                ShowScreen(hwnd, Screen::Browser);
                ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
                SetForegroundWindow(hwnd);
                MenuMusicApply();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            LayerLog(L"game ended");
            if (g_listen != INVALID_SOCKET)
                closesocket(g_listen);
            DestroyWindow(hwnd);
            return 0;
        case WM_TIMER:
            if (wp == kAnimTimer)
            {
#if defined(VI_MP) && defined(VIMP_SOCIAL_SDK)
                social::Tick();   // the Social SDK's callbacks, also while the game runs (VI-MP hidden)
#endif
#ifdef VI_MP
                if (!g_pendingJoin.empty() && !FindGamePid())
                {
                    g_address = g_pendingJoin;
                    g_pendingJoin.clear();
                    if (IsIconic(hwnd))
                        ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                    ShowScreen(hwnd, Screen::Browser);
                    MpButton(hwnd, 0);
                }
#endif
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
                for (int i = 0; i < kNavItems; ++i)
                {
                    g_navAnim[i].hot = IsMp() && NavEnabled(i) && PtInRect(&g_nav[i], g_mouse);
                    moved = StepAnim(g_navAnim[i], 0.016f) || moved;
                }
                for (int i = 0; i < 2; ++i)
                {
                    g_cardAnim[i].hot = g_screen == Screen::Profile && PtInRect(&g_cards[i], g_mouse);
                    moved = StepAnim(g_cardAnim[i], 0.016f) || moved;
                    g_accAnim[i].hot = g_screen == Screen::Account && g_accFocus == i + 1;
                    moved = StepAnim(g_accAnim[i], 0.016f) || moved;
                    g_initAnim[i].hot = g_screen == Screen::Init && g_initFocus == i;
                    moved = StepAnim(g_initAnim[i], 0.016f) || moved;
                    const int n = std::min(static_cast<int>(g_friends.size()), VisibleFriends());
                    g_friendAnim[i].hot = g_screen == Screen::Friends && g_friendFocus == n + 1 + i;
                    moved = StepAnim(g_friendAnim[i], 0.016f) || moved;
                }
                {
                    const int n = std::min(static_cast<int>(g_friends.size()), VisibleFriends());
                    g_friendAnim[2].hot = g_screen == Screen::Friends && g_friendFocus == n + 3;
                    moved = StepAnim(g_friendAnim[2], 0.016f) || moved;
                }
                // Initialisation: the waiting squares move.
                static std::uint64_t lastSpin = 0;
                if (g_screen == Screen::Init && g_initState != InitState::Failed && GetTickCount64() / 140 != lastSpin)
                {
                    lastSpin = GetTickCount64() / 140;
                    moved = true;
                }
                for (int b = 0; b < 5; ++b)
                {
                    g_buttonAnim[b].hot = g_screen == Screen::Browser && g_mpFocus == ServerCount() + 1 + b;
                    moved = StepAnim(g_buttonAnim[b], 0.016f) || moved;
                }
                for (int b = 0; b < 3; ++b)
                {
                    g_lobbyAnim[b].hot = g_screen == Screen::Lobby && g_lobbyFocus == b;
                    moved = StepAnim(g_lobbyAnim[b], 0.016f) || moved;
                    g_benchAnim[b].hot = g_screen == Screen::Bench && g_benchFocus == b;
                    moved = StepAnim(g_benchAnim[b], 0.016f) || moved;
                }
                const bool typing = (g_screen == Screen::Settings && !g_rows.empty() && g_rows[g_rowFocus].kind == RowKind::Name) ||
                                    (g_screen == Screen::Browser && g_mpFocus == ServerCount()) || g_screen == Screen::Lobby ||
                                    (g_screen == Screen::Account && g_accFocus == 0) ||
                                    (g_screen == Screen::Friends && g_friendFocus == std::min(static_cast<int>(g_friends.size()), VisibleFriends()));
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
            if (wp == debugview::kTimer)
            {
                // Achievements: a minute counted for each minute VI-MP's game runs.
                static ULONGLONG playedSince = 0;
                if (IsMp() && FindGamePid())
                {
                    const ULONGLONG now = GetTickCount64();
                    if (!playedSince)
                        playedSince = now;
                    else if (now - playedSince >= 60000)
                    {
                        playedSince += 60000;
                        StatMinute();
                    }
                }
                else
                    playedSince = 0;
                debugview::Tick();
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
            MenuMusicStop();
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
    // --snapshot <folder>: the screens drawn to PNG files, no window shown (any number of copies).
    // Only for DEV-INSTALL (it sets VI_DEV_SNAPSHOT=1) and never in public builds (security review,
    // finding 20): a shortcut with this switch cannot make folders or run a second copy.
    std::wstring snapshotDir;
#ifndef VI_PUBLIC_BUILD
    wchar_t devSnap[4] = L"";
    if (const wchar_t* t = wcsstr(GetCommandLineW(), L"--snapshot ");
        t && GetEnvironmentVariableW(L"VI_DEV_SNAPSHOT", devSnap, 4) && wcscmp(devSnap, L"1") == 0)
#else
    if (const wchar_t* t = nullptr)
#endif
    {
        snapshotDir = Trim(t + 11);
        if (!snapshotDir.empty() && snapshotDir.front() == L'"')
            snapshotDir = snapshotDir.substr(1, snapshotDir.find(L'"', 1) - 1);
    }
    // One instance: a second start brings the first one's window forward.
    HANDLE mutex = snapshotDir.empty() ? CreateMutexW(nullptr, TRUE, kMutexName) : nullptr;
    if (snapshotDir.empty() && GetLastError() == ERROR_ALREADY_EXISTS)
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
#ifdef VI_MP
    LoadMyPicture();   // the profile's picture, when one was chosen
#endif
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    g_content = ExeDirectory() / L"Content";
    ReadPrefs();
    ReadOptions();
    WriteOptions();   // options.ini: the two lines, nothing else
    g_hasSave = HasSave();
    g_pad = DetectPad();
    g_background = LoadImageResource(4, 1920);
    if (IsMp())
        if (Image mp = LoadImageResource(23, 1920))
            g_background = mp;   // VI-MP: its violet sky with palms (src/launcher/art/vimp_bg.jpg)
    g_loading = LoadImageResource(3, 2560);
    for (int i = 0; i < 4; ++i)
        g_tileImage[i] = LoadImageResource(10 + i, 1280);
    for (int i = 0; i < 2; ++i)
        g_mpCard[i] = LoadImageResource(20 + i, 1300);
    if (IsMp())
    {
        g_mpBanner = LoadImageResource(25, 960);
        g_worldMap = LoadImageResource(26, 1600);
    }
    g_font.tiny = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.normal = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.bold = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.glyph = CreateFontW(-14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.big = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.tile = CreateFontW(-60, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift SemiBold Condensed");
    g_font.play = CreateFontW(-40, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift SemiBold Condensed");
    g_font.row = CreateFontW(-19, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_font.head = CreateFontW(-19, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift SemiBold Condensed");
    g_font.tab = CreateFontW(-25, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bahnschrift SemiBold Condensed");
    g_font.title = CreateFontW(-96, 0, 0, 0, FW_BLACK, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Bahnschrift Bold Condensed");
    g_font.logo = CreateFontW(-66, 0, 0, 0, FW_BLACK, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Bahnschrift Bold Condensed");
    g_font.icon = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe MDL2 Assets");
    g_font.iconBig = CreateFontW(-26, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe MDL2 Assets");
    // VI-MP starts only from VI Launcher (its event lives while VI Launcher opens us).
    if (IsMp() && snapshotDir.empty())
    {
        HANDLE go = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\VI-Launcher-Opens-VI-MP");
        if (!go)
        {
            MessageBoxW(nullptr, T(L"Start VI-MP from VI Launcher.", L"Lancez VI-MP depuis VI Launcher."), L"VI-MP", MB_OK | MB_ICONINFORMATION);
            StartSibling(L"VI Launcher.exe");
            if (mutex)
                CloseHandle(mutex);
            return 0;
        }
        CloseHandle(go);
        if (HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\VI-MP-Opened"))
        {
            SetEvent(ready);
            CloseHandle(ready);
        }
    }
    if (IsMp())
        LoadFriends();   // the lists are asked for once signed in (DISCORDOK)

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
    if (!snapshotDir.empty())
    {
        // The launcher at its own size; VI-MP as in a 1600 x 900 window.
        if (IsMp())
        {
            RECT want{ 0, 0, 1600, 900 };
            AdjustWindowRect(&want, style, FALSE);
            SetWindowPos(hwnd, nullptr, 0, 0, want.right - want.left, want.bottom - want.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
        }
        Snapshots(hwnd, snapshotDir);
        DestroyWindow(hwnd);
        WSACleanup();
        CoUninitialize();
        return 0;
    }
    if (IsMp() && !wcsstr(cmd, L"--test-full="))
        ApplyMpDisplay(hwnd);
    if (IsMp())
        StartInit(hwnd);   // "VI-MP - Initialisation": Discord sign-in, then the menus
        MenuMusicApply();
    if (const wchar_t* t = wcsstr(cmd, L"--test-full="))
    {
        // test: full-screen drawing at a given size, behind the other windows (for a capture).
        g_full = true;
        SetWindowLongPtrW(hwnd, GWL_STYLE, WS_POPUP);
        int tw = 1920, th = 1080;
        swscanf_s(t + 12, L"%dx%d", &tw, &th);
        SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, tw, th, SWP_FRAMECHANGED | SWP_NOACTIVATE);
        Layout(LogicalRect(hwnd));
    }
    if (wcsstr(cmd, L"--screen settings"))
        ShowScreen(hwnd, Screen::Settings);
    else if (wcsstr(cmd, L"--screen updates"))
        ShowScreen(hwnd, Screen::Updates);
    ShowWindow(hwnd, wcsstr(cmd, L"--test-full=") ? SW_SHOWNOACTIVATE : show);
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
