// VI-Setup.exe: installs VI Launcher next to the player's own Content folder.
// VI-Uninstall.exe: the same source built with VI_UNINSTALL; removes only what was installed.
//
// Setup's payload is built in (see installer/CMakeLists.txt): RCDATA 100 is the manifest
// ("<id>|<relative path>" per line), RCDATA <id> each file, RCDATA 99 the uninstaller.
// Nothing of the game is ever written: only the payload's files, the list of them
// (vi-installed.txt), shortcuts and the "Apps & features" entry (current user).

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <ShlObj.h>
#include <ShObjIdl.h>
#include <shellapi.h>
#include <TlHelp32.h>
#include "../src/common/version.h"
#define VI_SP_EXE L"Content\\App\\VI-SP.exe"
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    namespace fs = std::filesystem;
    using Microsoft::WRL::ComPtr;

    constexpr int kW = 760, kH = 460;
    constexpr COLORREF kPink = RGB(233, 30, 140), kPurple = RGB(120, 50, 200), kWhite = RGB(255, 255, 255);
    constexpr UINT kProgress = WM_APP + 1, kDone = WM_APP + 2;
    constexpr const wchar_t* kUninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\VILauncher";
    // The uninstaller's list of what was installed: hidden next to VI-SP.exe (1.1.1), not in
    // the game folder's root any more (vi-installed.txt there before, moved by MigrateList).
    constexpr const wchar_t* kList = L"Content\\App\\vi-installed.dat";
    constexpr const wchar_t* kOldList = L"vi-installed.txt";
#ifdef VI_UNINSTALL
    constexpr bool kUninstaller = true;
#else
    constexpr bool kUninstaller = false;
#endif
    bool IsUninstaller() { static volatile bool u = kUninstaller; return u; }
#ifdef VI_PATCH
    constexpr bool kPatcher = true;    // VI-Update-<version>.exe: updates an existing install
#else
    constexpr bool kPatcher = false;
#endif
    // The setup updates an existing install by itself (no separate update installer any more).
    bool g_updateMode = kPatcher;
    bool IsPatcher() { return g_updateMode; }
    std::wstring g_oldVersion;            // the installed version (update installer)
    bool g_locked = false;                // a file to replace is in use: retry after closing

    bool g_fr = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
    const wchar_t* T(const wchar_t* en, const wchar_t* fr) { return g_fr ? fr : en; }

    HFONT g_title, g_big, g_text, g_small;
    HWND g_hwnd;

    // --- State ---------------------------------------------------------------------
    enum Page { kWelcome, kFolder, kMove, kOptions, kWorking, kFinish, kError };
    Page g_page = kWelcome;
    fs::path g_dir;                       // the game folder (holds Content once installed)
    std::wstring g_folderNote;
    bool g_folderOk = false;
    std::vector<std::wstring> g_toMove;   // game files at the folder's root, to go into Content
    bool g_desktop = true, g_startMenu = true, g_launch = true, g_moveBack = true;
    std::atomic<int> g_done{ 0 }, g_total{ 1 };
    std::wstring g_current, g_error;
    RECT g_next{}, g_back{}, g_cancel{}, g_browse{}, g_check[3]{};
    POINT g_mouse{ -1, -1 };

    fs::path ExePath()
    {
        wchar_t p[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, p, MAX_PATH);
        return p;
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

    // --- Drawing -------------------------------------------------------------------
    void Gradient(HDC dc, const RECT& r, COLORREF a, COLORREF b, bool vertical)
    {
        TRIVERTEX v[2] = { { r.left, r.top, static_cast<COLOR16>(GetRValue(a) << 8), static_cast<COLOR16>(GetGValue(a) << 8), static_cast<COLOR16>(GetBValue(a) << 8), 0 },
                           { r.right, r.bottom, static_cast<COLOR16>(GetRValue(b) << 8), static_cast<COLOR16>(GetGValue(b) << 8), static_cast<COLOR16>(GetBValue(b) << 8), 0 } };
        GRADIENT_RECT g{ 0, 1 };
        GradientFill(dc, v, 2, &g, 1, vertical ? GRADIENT_FILL_RECT_V : GRADIENT_FILL_RECT_H);
    }

    void Fill(HDC dc, const RECT& r, COLORREF c)
    {
        HBRUSH b = CreateSolidBrush(c);
        FillRect(dc, &r, b);
        DeleteObject(b);
    }

    void Frame(HDC dc, const RECT& r, COLORREF c, int t)
    {
        Fill(dc, RECT{ r.left, r.top, r.right, r.top + t }, c);
        Fill(dc, RECT{ r.left, r.bottom - t, r.right, r.bottom }, c);
        Fill(dc, RECT{ r.left, r.top, r.left + t, r.bottom }, c);
        Fill(dc, RECT{ r.right - t, r.top, r.right, r.bottom }, c);
    }

    void Text(HDC dc, const std::wstring& s, RECT r, HFONT f, COLORREF c, UINT fmt)
    {
        SelectObject(dc, f);
        SetTextColor(dc, c);
        DrawTextW(dc, s.c_str(), -1, &r, fmt);
    }

    void Button(HDC dc, const RECT& r, const wchar_t* label, bool primary, bool enabled = true)
    {
        const bool hot = enabled && PtInRect(&r, g_mouse);
        if (primary && enabled)
            Gradient(dc, r, hot ? RGB(255, 60, 170) : kPink, kPurple, false);
        else
            Fill(dc, r, enabled ? (hot ? RGB(80, 50, 110) : RGB(52, 34, 72)) : RGB(45, 38, 55));
        if (hot)
            Frame(dc, r, kWhite, 2);
        Text(dc, label, r, g_big, enabled ? kWhite : RGB(140, 130, 150), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void Check(HDC dc, const RECT& r, const wchar_t* label, bool on)
    {
        const RECT box{ r.left, r.top + 6, r.left + 22, r.top + 28 };
        Fill(dc, box, RGB(52, 34, 72));
        Frame(dc, box, PtInRect(&r, g_mouse) ? kWhite : RGB(190, 160, 220), 2);
        if (on)
            Gradient(dc, RECT{ box.left + 5, box.top + 5, box.right - 5, box.bottom - 5 }, kPink, kPurple, false);
        Text(dc, label, RECT{ r.left + 34, r.top, r.right, r.bottom }, g_text, kWhite, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    void Paint()
    {
        PAINTSTRUCT ps;
        HDC target = BeginPaint(g_hwnd, &ps);
        RECT c;
        GetClientRect(g_hwnd, &c);
        HDC dc = CreateCompatibleDC(target);
        HBITMAP bmp = CreateCompatibleBitmap(target, c.right, c.bottom);
        HGDIOBJ old = SelectObject(dc, bmp);
        SetBkMode(dc, TRANSPARENT);
        Gradient(dc, c, RGB(40, 16, 64), RGB(120, 40, 100), true);
        Gradient(dc, RECT{ 0, 0, c.right, 6 }, kPink, kPurple, false);
        // "VI" in the gradient, then the page.
        SelectObject(dc, g_title);
        BeginPath(dc);
        TextOutW(dc, 36, 18, L"VI", 2);
        EndPath(dc);
        SelectClipPath(dc, RGN_COPY);
        Gradient(dc, RECT{ 36, 18, 140, 110 }, RGB(255, 70, 170), RGB(110, 60, 230), true);
        SelectClipRgn(dc, nullptr);
        Text(dc, IsUninstaller() ? T(L"Uninstall", L"Désinstallation") : IsPatcher() ? T(L"Update", L"Mise à jour") : T(L"Setup", L"Installation"), RECT{ 132, 44, c.right, 90 }, g_big, RGB(255, 190, 225),
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const RECT body{ 40, 130, c.right - 40, c.bottom - 90 };
        RECT r = body;
        g_back = g_next = g_cancel = g_browse = RECT{};
        for (RECT& k : g_check)
            k = RECT{};
        const RECT nextR{ c.right - 40 - 170, c.bottom - 70, c.right - 40, c.bottom - 26 };
        const RECT backR{ nextR.left - 14 - 130, nextR.top, nextR.left - 14, nextR.bottom };
        const RECT cancelR{ 40, nextR.top, 40 + 130, nextR.bottom };
        switch (g_page)
        {
        case kWelcome:
            if (IsPatcher())
            {
                Text(dc, T(L"Update VI Launcher", L"Mettre à jour VI Launcher"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
                Text(dc, (g_oldVersion.empty() ? std::wstring(L"?") : g_oldVersion) + L"  \x2192  " + VI_VERSION_WSTR, RECT{ r.left, r.top + 44, r.right, r.top + 80 },
                     g_big, RGB(255, 190, 225), DT_LEFT | DT_SINGLELINE);
                const RECT path{ r.left, r.top + 96, r.right - 150, r.top + 138 };
                Fill(dc, path, RGB(30, 16, 44));
                Frame(dc, path, RGB(190, 160, 220), 1);
                Text(dc, g_dir.empty() ? T(L"(VI Launcher not found: choose its folder)", L"(VI Launcher introuvable : choisis son dossier)") : g_dir.wstring(),
                     RECT{ path.left + 12, path.top, path.right - 8, path.bottom }, g_text, g_dir.empty() ? RGB(160, 140, 180) : kWhite,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
                g_browse = RECT{ path.right + 12, path.top, r.right, path.bottom };
                Button(dc, g_browse, T(L"Browse...", L"Parcourir..."), false);
                Text(dc, g_folderOk ? T(L"Only VI Launcher, VI-MP and the runner files are replaced. Your game files, saves and settings are not touched.",
                                        L"Seuls VI Launcher, VI-MP et les fichiers du lanceur sont remplacés. Tes fichiers du jeu, sauvegardes et réglages ne sont pas touchés.")
                                    : g_folderNote,
                     RECT{ r.left, path.bottom + 16, r.right, r.bottom }, g_text, g_folderOk ? RGB(235, 225, 245) : RGB(255, 140, 150), DT_LEFT | DT_WORDBREAK);
                g_next = nextR;
                Button(dc, g_next, T(L"Update", L"Mettre à jour"), true, g_folderOk);
            }
            else if (IsUninstaller())
            {
                Text(dc, T(L"Remove VI Launcher", L"Retirer VI Launcher"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
                r.top += 50;
                Text(dc, T(L"This removes VI Launcher, VI-MP, VI-SP and their shortcuts from:\n", L"Ceci retire VI Launcher, VI-MP, VI-SP et leurs raccourcis de :\n") +
                             g_dir.wstring() + T(L"\n\nYour game files and saves are not touched.", L"\n\nTes fichiers du jeu et tes sauvegardes ne sont pas touchés."),
                     r, g_text, RGB(235, 225, 245), DT_LEFT | DT_WORDBREAK);
                g_check[0] = RECT{ r.left, r.top + 150, r.right, r.top + 184 };
                Check(dc, g_check[0], T(L"Move the game files back out of Content (as before the install)",
                                        L"Ressortir les fichiers du jeu de Content (comme avant l'installation)"), g_moveBack);
                g_next = nextR;
                Button(dc, g_next, T(L"Uninstall", L"Désinstaller"), true);
            }
            else
            {
                Text(dc, T(L"Welcome", L"Bienvenue"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
                r.top += 50;
                Text(dc, T(L"This installs VI Launcher, VI-MP and the VI-SP runner next to the Content folder of your own copy of the game.\n\n"
                           L"Unofficial project, not affiliated with Rockstar Games or Take-Two Interactive. No game files are included: "
                           L"you need your own, legally obtained copy of the game. Your game files and saves are never changed.",
                           L"Ceci installe VI Launcher, VI-MP et le lanceur VI-SP à côté du dossier Content de ta propre copie du jeu.\n\n"
                           L"Projet non officiel, sans lien avec Rockstar Games ou Take-Two Interactive. Aucun fichier du jeu n'est inclus : "
                           L"il te faut ta propre copie du jeu, obtenue légalement. Tes fichiers du jeu et tes sauvegardes ne sont jamais modifiés."),
                     r, g_text, RGB(235, 225, 245), DT_LEFT | DT_WORDBREAK);
                g_next = nextR;
                Button(dc, g_next, T(L"Next", L"Suivant"), true);
            }
            g_cancel = cancelR;
            Button(dc, g_cancel, T(L"Cancel", L"Annuler"), false);
            break;
        case kFolder:
        {
            Text(dc, T(L"Choose your game folder", L"Choisis le dossier du jeu"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
            Text(dc, T(L"The folder that holds Content (with game_scarlett_master.exe inside).", L"Le dossier qui contient Content (avec game_scarlett_master.exe dedans)."),
                 RECT{ r.left, r.top + 44, r.right, r.top + 70 }, g_text, RGB(235, 225, 245), DT_LEFT | DT_SINGLELINE);
            const RECT path{ r.left, r.top + 86, r.right - 150, r.top + 128 };
            Fill(dc, path, RGB(30, 16, 44));
            Frame(dc, path, RGB(190, 160, 220), 1);
            Text(dc, g_dir.empty() ? T(L"(no folder chosen)", L"(aucun dossier choisi)") : g_dir.wstring(), RECT{ path.left + 12, path.top, path.right - 8, path.bottom }, g_text,
                 g_dir.empty() ? RGB(160, 140, 180) : kWhite, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            g_browse = RECT{ path.right + 12, path.top, r.right, path.bottom };
            Button(dc, g_browse, T(L"Browse...", L"Parcourir..."), false);
            if (!g_folderNote.empty())
                Text(dc, g_folderNote, RECT{ r.left, path.bottom + 16, r.right, path.bottom + 80 }, g_text, g_folderOk ? RGB(140, 240, 170) : RGB(255, 140, 150),
                     DT_LEFT | DT_WORDBREAK);
            g_back = backR;
            Button(dc, g_back, T(L"Back", L"Retour"), false);
            g_next = nextR;
            Button(dc, g_next, T(L"Next", L"Suivant"), true, g_folderOk);
            g_cancel = cancelR;
            Button(dc, g_cancel, T(L"Cancel", L"Annuler"), false);
            break;
        }
        case kMove:
        {
            Text(dc, T(L"Your game files go into a Content folder", L"Tes fichiers du jeu vont dans un dossier Content"), RECT{ r.left, r.top, r.right, r.top + 36 },
                 g_big, kWhite, DT_LEFT | DT_SINGLELINE);
            Text(dc, T(L"They are only moved (renamed on the same disk): nothing is copied, changed or deleted. Uninstalling can move them back. These ",
                       L"Ils sont seulement déplacés (renommés sur le même disque) : rien n'est copié, modifié ni supprimé. La désinstallation peut les remettre. Ces ") +
                         std::to_wstring(g_toMove.size()) + T(L" items move:", L" éléments seront déplacés :"),
                 RECT{ r.left, r.top + 40, r.right, r.top + 86 }, g_text, RGB(235, 225, 245), DT_LEFT | DT_WORDBREAK);
            std::wstring list;
            const std::size_t shown = std::min<std::size_t>(g_toMove.size(), 12);
            for (std::size_t i = 0; i < shown; ++i)
                list += (i ? (i % 2 ? L"        " : L"\n") : L"") + g_toMove[i];
            if (g_toMove.size() > shown)
                list += L"\n" + std::wstring(T(L"... and ", L"... et ")) + std::to_wstring(g_toMove.size() - shown) + T(L" more", L" autres");
            Text(dc, list, RECT{ r.left + 10, r.top + 92, r.right, r.bottom }, g_small, RGB(255, 200, 230), DT_LEFT | DT_WORDBREAK | DT_EXPANDTABS);
            g_back = backR;
            Button(dc, g_back, T(L"Back", L"Retour"), false);
            g_next = nextR;
            Button(dc, g_next, T(L"OK, move", L"OK, déplacer"), true);
            g_cancel = cancelR;
            Button(dc, g_cancel, T(L"Cancel", L"Annuler"), false);
            break;
        }
        case kOptions:
            Text(dc, T(L"Ready to install", L"Prêt à installer"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
            Text(dc, T(L"Into: ", L"Dans : ") + g_dir.wstring(), RECT{ r.left, r.top + 44, r.right, r.top + 70 }, g_text, RGB(235, 225, 245),
                 DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            g_check[0] = RECT{ r.left, r.top + 96, r.right, r.top + 130 };
            g_check[1] = RECT{ r.left, r.top + 136, r.right, r.top + 170 };
            Check(dc, g_check[0], T(L"Shortcut on the desktop", L"Raccourci sur le bureau"), g_desktop);
            Check(dc, g_check[1], T(L"Shortcut in the Start menu", L"Raccourci dans le menu Démarrer"), g_startMenu);
            g_back = backR;
            Button(dc, g_back, T(L"Back", L"Retour"), false);
            g_next = nextR;
            Button(dc, g_next, T(L"Install", L"Installer"), true);
            g_cancel = cancelR;
            Button(dc, g_cancel, T(L"Cancel", L"Annuler"), false);
            break;
        case kWorking:
        {
            Text(dc, IsUninstaller() ? T(L"Removing...", L"Suppression...") : IsPatcher() ? T(L"Updating...", L"Mise à jour...") : T(L"Installing...", L"Installation..."), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big,
                 kWhite, DT_LEFT | DT_SINGLELINE);
            const RECT bar{ r.left, r.top + 70, r.right, r.top + 92 };
            Fill(dc, bar, RGB(30, 16, 44));
            const int w = static_cast<int>((bar.right - bar.left) * std::clamp(static_cast<double>(g_done) / std::max(1, g_total.load()), 0.0, 1.0));
            if (w > 0)
                Gradient(dc, RECT{ bar.left, bar.top, bar.left + w, bar.bottom }, kPink, kPurple, false);
            Text(dc, g_current, RECT{ r.left, bar.bottom + 12, r.right, bar.bottom + 40 }, g_small, RGB(220, 205, 235), DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            break;
        }
        case kFinish:
            if (IsUninstaller())
            {
                Text(dc, T(L"VI Launcher is removed", L"VI Launcher est désinstallé"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
                Text(dc, T(L"Your game files and saves are still there. You can now delete VI-Uninstall.exe.", L"Tes fichiers du jeu et tes sauvegardes sont toujours là. Tu peux maintenant supprimer VI-Uninstall.exe."),
                     RECT{ r.left, r.top + 50, r.right, r.bottom }, g_text, RGB(235, 225, 245), DT_LEFT | DT_WORDBREAK);
            }
            else
            {
                Text(dc, IsPatcher() ? std::wstring(T(L"VI Launcher is up to date: ", L"VI Launcher est à jour : ")) + VI_VERSION_WSTR : std::wstring(T(L"VI Launcher is installed", L"VI Launcher est installé")), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, kWhite, DT_LEFT | DT_SINGLELINE);
                Text(dc, T(L"Start it from the shortcut, or from \"VI Launcher.exe\" in your game folder.",
                           L"Lance-le depuis le raccourci, ou depuis « VI Launcher.exe » dans le dossier du jeu."),
                     RECT{ r.left, r.top + 50, r.right, r.top + 100 }, g_text, RGB(235, 225, 245), DT_LEFT | DT_WORDBREAK);
                g_check[2] = RECT{ r.left, r.top + 110, r.right, r.top + 144 };
                Check(dc, g_check[2], T(L"Launch VI Launcher now", L"Lancer VI Launcher maintenant"), g_launch);
            }
            g_next = nextR;
            Button(dc, g_next, T(L"Finish", L"Terminer"), true);
            break;
        case kError:
            Text(dc, T(L"Something went wrong", L"Un problème est survenu"), RECT{ r.left, r.top, r.right, r.top + 36 }, g_big, RGB(255, 150, 160), DT_LEFT | DT_SINGLELINE);
            Text(dc, g_error, RECT{ r.left, r.top + 50, r.right, r.bottom }, g_text, RGB(235, 225, 245), DT_LEFT | DT_WORDBREAK);
            g_next = nextR;
            Button(dc, g_next, g_locked ? T(L"Retry", L"Réessayer") : T(L"Close", L"Fermer"), true);
            if (g_locked)
            {
                g_cancel = cancelR;
                Button(dc, g_cancel, T(L"Cancel", L"Annuler"), false);
            }
            break;
        }
        BitBlt(target, 0, 0, c.right, c.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        EndPaint(g_hwnd, &ps);
    }

    // --- The list of installed files -------------------------------------------------
    fs::path ListPath() { return g_dir / kList; }

    // The list written anew (its folder made, its hidden attribute off: a hidden file cannot be truncated).
    std::ofstream NewList()
    {
        std::error_code ec;
        fs::create_directories(ListPath().parent_path(), ec);
        SetFileAttributesW(ListPath().c_str(), FILE_ATTRIBUTE_NORMAL);
        return std::ofstream(ListPath(), std::ios::binary | std::ios::trunc);
    }

    void HideList()
    {
        SetFileAttributesW(ListPath().c_str(), FILE_ATTRIBUTE_HIDDEN);
    }

    // Before 1.1.1 the list was vi-installed.txt at the root, and README.txt was there too:
    // the list moves next to VI-SP.exe (its own line changed), the root README.txt goes
    // (it is in Content\bin now).
    // 1.2.0: the runner's folder is Content\App (it was Content\bin): an older install's folder is renamed
    // (with everything in it: the runner's files, the player's mods there), before anything is written.
    void MigrateBin()
    {
        std::error_code ec;
        const fs::path bin = g_dir / L"Content" / L"bin", app = g_dir / L"Content" / L"App";
        if (fs::exists(bin, ec) && !fs::exists(app, ec))
            fs::rename(bin, app, ec);
    }

    void MigrateList()
    {
        std::error_code ec;
        const fs::path old = g_dir / kOldList;
        if (!fs::exists(old, ec))
            return;
        std::ifstream in(old, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        std::string out;
        bool readme = false;
        std::size_t at = 0;
        while (at < text.size())
        {
            std::size_t end = text.find('\n', at);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(at, end - at);
            at = end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line == "vi-installed.txt")
                continue;
            if (line == "README.txt")
            {
                readme = true;
                continue;
            }
            out += line + "\r\n";
        }
        out += Narrow(kList) + "\r\n";
        fs::create_directories(ListPath().parent_path(), ec);
        SetFileAttributesW(ListPath().c_str(), FILE_ATTRIBUTE_NORMAL);
        std::ofstream list(ListPath(), std::ios::binary | std::ios::trunc);
        list << out;
        list.close();
        if (!list.fail())
        {
            fs::remove(old, ec);
            if (readme)
                fs::remove(g_dir / L"README.txt", ec);
        }
        HideList();
    }

    // --- Folder --------------------------------------------------------------------
    // Our own files at the folder's root: never moved into Content (a second install).
    bool OursAtRoot(const std::wstring& name)
    {
        for (const wchar_t* n : { L"VI Launcher.exe", L"VI-MP.exe", L"VI-Uninstall.exe", L"README.txt", L"vi-installed.txt", L"launcher.ini", L"servers.json", L"Server" })
            if (_wcsicmp(name.c_str(), n) == 0)
                return true;
        return false;
    }

    // The folder holds the game: its files at the root (they will be moved into Content),
    // or already in Content (nothing to move). The Content folder itself chosen: its parent.
    void CheckFolder()
    {
        std::error_code ec;
        g_toMove.clear();
        if (_wcsicmp(g_dir.filename().c_str(), L"Content") == 0 && fs::exists(g_dir / L"game_scarlett_master.exe", ec))
            g_dir = g_dir.parent_path();
        if (fs::exists(g_dir / L"Content" / L"game_scarlett_master.exe", ec))
        {
            g_folderOk = true;
            g_folderNote = T(L"Game found in Content. VI Launcher will be installed here.", L"Jeu trouvé dans Content. VI Launcher sera installé ici.");
            return;
        }
        g_folderOk = fs::exists(g_dir / L"game_scarlett_master.exe", ec) && !fs::exists(g_dir / L"Content", ec);
        if (g_folderOk)
        {
            const fs::path self = ExePath();
            for (const auto& e : fs::directory_iterator(g_dir, ec))
            {
                const std::wstring name = e.path().filename().wstring();
                if (!OursAtRoot(name) && !fs::equivalent(e.path(), self, ec))
                    g_toMove.push_back(name);
            }
            std::sort(g_toMove.begin(), g_toMove.end());
            g_folderNote = T(L"Game found. Its files will be moved into a Content folder here (next page lists them).",
                             L"Jeu trouvé. Ses fichiers seront rangés dans un dossier Content ici (la page suivante les liste).");
        }
        else if (fs::exists(g_dir / L"game_scarlett_master.exe", ec))
            g_folderNote = T(L"This folder already has a Content folder without the game in it: move or rename it, then try again.",
                             L"Ce dossier a déjà un dossier Content sans le jeu dedans : déplace-le ou renomme-le, puis réessaie.");
        else
            g_folderNote = T(L"No game_scarlett_master.exe in this folder. Choose the folder where your game's files are.",
                             L"Pas de game_scarlett_master.exe dans ce dossier. Choisis le dossier où sont les fichiers de ton jeu.");
    }

    // Moves the game files into Content: renames on the same disk only (nothing copied or
    // deleted); on any failure, everything already moved goes back.
    bool MoveIntoContent(std::wstring& failed)
    {
        std::vector<std::wstring> moved;
        const fs::path content = g_dir / L"Content";
        const bool created = CreateDirectoryW(content.c_str(), nullptr) != 0;
        for (const std::wstring& name : g_toMove)
        {
            g_current = name;
            PostMessageW(g_hwnd, kProgress, 0, 0);
            if (!MoveFileExW((g_dir / name).c_str(), (content / name).c_str(), 0))   // no MOVEFILE_COPY_ALLOWED: rename only
            {
                failed = name;
                for (auto it = moved.rbegin(); it != moved.rend(); ++it)
                    MoveFileExW((content / *it).c_str(), (g_dir / *it).c_str(), 0);
                if (created)
                    RemoveDirectoryW(content.c_str());   // only if empty again
                return false;
            }
            moved.push_back(name);
            ++g_done;
        }
        return true;
    }

    // --- Update installer: the install to update -----------------------------------------
    std::wstring FileVersionOf(const fs::path& exe)
    {
        DWORD handle = 0;
        const DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &handle);
        if (!size)
            return {};
        std::vector<BYTE> data(size);
        VS_FIXEDFILEINFO* info = nullptr;
        UINT len = 0;
        if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data()) || !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info)
            return {};
        return std::to_wstring(HIWORD(info->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(info->dwFileVersionMS)) + L"." +
               std::to_wstring(HIWORD(info->dwFileVersionLS));
    }

    void PatchCheckFolder()
    {
        std::error_code ec;
        g_folderOk = fs::exists(g_dir / L"VI Launcher.exe", ec) && fs::is_directory(g_dir / L"Content", ec);
        g_oldVersion = g_folderOk ? FileVersionOf(g_dir / L"VI Launcher.exe") : L"";
        if (g_oldVersion.empty() && g_folderOk)
            g_oldVersion = L"1.0";   // the first builds had no version information
        g_folderNote = g_folderOk ? L""
                                  : T(L"No VI Launcher.exe with a Content folder here. Choose the folder where VI Launcher is installed.",
                                      L"Pas de VI Launcher.exe avec un dossier Content ici. Choisis le dossier où VI Launcher est installé.");
    }

    // Where the setup installed VI Launcher (its Apps & features entry), else next to this exe.
    fs::path FindInstall()
    {
        wchar_t path[MAX_PATH] = {};
        DWORD size = sizeof(path);
        if (RegGetValueW(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation", RRF_RT_REG_SZ, nullptr, path, &size) == ERROR_SUCCESS && *path)
            return path;
        std::error_code ec;
        if (fs::exists(ExePath().parent_path() / L"VI Launcher.exe", ec))
            return ExePath().parent_path();
        return {};
    }

    void Browse()
    {
        ComPtr<IFileOpenDialog> dlg;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
            return;
        DWORD opts = 0;
        dlg->GetOptions(&opts);
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        dlg->SetTitle(T(L"Choose your game folder", L"Choisis le dossier du jeu"));
        if (SUCCEEDED(dlg->Show(g_hwnd)))
        {
            ComPtr<IShellItem> item;
            PWSTR path = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            {
                g_dir = path;
                CoTaskMemFree(path);
                IsPatcher() ? PatchCheckFolder() : CheckFolder();
            }
        }
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }

    // --- Shortcuts and the uninstall entry ---------------------------------------------
    fs::path KnownFolder(REFKNOWNFOLDERID id)
    {
        PWSTR p = nullptr;
        fs::path out;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)))
            out = p;
        CoTaskMemFree(p);
        return out;
    }

    fs::path DesktopLink() { return KnownFolder(FOLDERID_Desktop) / L"VI Launcher.lnk"; }
    fs::path StartLink() { return KnownFolder(FOLDERID_Programs) / L"VI Launcher.lnk"; }

    bool MakeLink(const fs::path& link, const fs::path& target)
    {
        ComPtr<IShellLinkW> sl;
        ComPtr<IPersistFile> pf;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sl))))
            return false;
        sl->SetPath(target.c_str());
        sl->SetWorkingDirectory(target.parent_path().c_str());
        sl->SetDescription(L"VI Launcher");
        return SUCCEEDED(sl.As(&pf)) && SUCCEEDED(pf->Save(link.c_str(), TRUE));
    }

    void SetString(HKEY k, const wchar_t* name, const std::wstring& v)
    {
        RegSetValueExW(k, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t)));
    }

    void Register(std::uint64_t bytes)
    {
        HKEY k = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS)
            return;
        const fs::path un = g_dir / L"VI-Uninstall.exe";
        SetString(k, L"DisplayName", L"VI Launcher");
        SetString(k, L"DisplayVersion", VI_VERSION_WSTR);
        SetString(k, L"Publisher", L"VI Launcher");
        SetString(k, L"InstallLocation", g_dir.wstring());
        SetString(k, L"DisplayIcon", (g_dir / L"VI Launcher.exe").wstring());
        SetString(k, L"UninstallString", L"\"" + un.wstring() + L"\"");
        SetString(k, L"URLInfoAbout", L"https://github.com/elaaabozak/VI-Launcher");
        const DWORD one = 1, kb = static_cast<DWORD>(bytes / 1024);
        RegSetValueExW(k, L"NoModify", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&one), sizeof(one));
        RegSetValueExW(k, L"NoRepair", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&one), sizeof(one));
        RegSetValueExW(k, L"EstimatedSize", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&kb), sizeof(kb));
        RegCloseKey(k);
    }

    // --- Install -------------------------------------------------------------------------
    struct Item { int id; std::wstring path; };

    bool Resource(int id, const BYTE*& data, DWORD& size)
    {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        HGLOBAL h = res ? LoadResource(nullptr, res) : nullptr;
        if (!h)
            return false;
        data = static_cast<const BYTE*>(LockResource(h));
        size = SizeofResource(nullptr, res);
        return data != nullptr;
    }

    std::vector<Item> Manifest()
    {
        std::vector<Item> items;
        const BYTE* data = nullptr;
        DWORD size = 0;
        if (!Resource(100, data, size))
            return items;
        const std::string text(reinterpret_cast<const char*>(data), size);
        std::size_t at = 0;
        while (at < text.size())
        {
            auto end = text.find('\n', at);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(at, end - at);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            const auto bar = line.find('|');
            if (bar != std::string::npos)
                items.push_back({ std::atoi(line.substr(0, bar).c_str()), Widen(line.substr(bar + 1)) });
            at = end + 1;
        }
        return items;
    }

    bool WriteFileData(const fs::path& path, const BYTE* data, DWORD size)
    {
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data), size);
        return static_cast<bool>(out);
    }

    // A VI program still open (the 2026-12-13 test: the setup ran while the launcher was open): its name, else
    // empty. Nothing is installed, updated or removed while one runs; the player is asked to close it.
    std::wstring RunningProgram()
    {
        static const wchar_t* const kNames[] = { L"VI Launcher.exe", L"VI-Browser.exe", L"VI-MP-App.exe", L"VI-MP.exe", L"VI-SP.exe",
                                                 L"Launch Server.exe", L"VI-Uninstall.exe" };
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE)
            return L"";
        PROCESSENTRY32W pe{ sizeof(pe) };
        std::wstring found;
        const DWORD self = GetCurrentProcessId();
        for (BOOL ok = Process32FirstW(snap, &pe); ok && found.empty(); ok = Process32NextW(snap, &pe))
            if (pe.th32ProcessID != self)
                for (const wchar_t* n : kNames)
                    if (_wcsicmp(pe.szExeFile, n) == 0)
                        found = n;
        CloseHandle(snap);
        return found;
    }

    // True (and the error shown) when a VI program is open.
    bool StopIfRunning()
    {
        const std::wstring name = RunningProgram();
        if (name.empty())
            return false;
        g_error = name + T(L" is running.\n\nClose VI Launcher, VI-Browser, the game and the server (also in the system tray), then run the setup again. Nothing was changed.",
                           L" est ouvert.\n\nFerme VI Launcher, VI-Browser, le jeu et le serveur (aussi dans la barre des tâches), puis relance l'installation. Rien n'a été modifié.");
        PostMessageW(g_hwnd, kDone, 0, 0);
        return true;
    }

    DWORD WINAPI InstallThread(LPVOID)
    {
        if (StopIfRunning())
            return 0;
        MigrateBin();
        std::vector<Item> items = Manifest();
        items.push_back({ 99, L"VI-Uninstall.exe" });
        g_total = static_cast<int>(items.size() + g_toMove.size());
        // 1. The game's files into Content (nothing else is done if one cannot be moved).
        if (!g_toMove.empty())
        {
            std::wstring failed;
            if (!MoveIntoContent(failed))
            {
                g_error = T(L"Could not move \"", L"Impossible de déplacer « ") + failed +
                          T(L"\" into Content. Everything was put back as it was, nothing was installed.\n\nClose the game and any program using its files, then run the setup again.",
                            L" » dans Content. Tout a été remis comme avant, rien n'a été installé.\n\nFerme le jeu et tout programme qui utilise ses fichiers, puis relance l'installation.");
                PostMessageW(g_hwnd, kDone, 0, 0);
                return 0;
            }
            std::ofstream log = NewList();   // kept even if a later step fails
            for (const std::wstring& m : g_toMove)
                log << "#moved " << Narrow(m) << "\r\n";
        }
        // 2. Our files.
        std::vector<std::wstring> written;
        std::uint64_t bytes = 0;
        for (const Item& it : items)
        {
            g_current = it.path;
            PostMessageW(g_hwnd, kProgress, 0, 0);
            const BYTE* data = nullptr;
            DWORD size = 0;
            if (!Resource(it.id, data, size) || !WriteFileData(g_dir / it.path, data, size))
            {
                g_error = T(L"Could not write ", L"Impossible d'écrire ") + (g_dir / it.path).wstring() +
                          T(L".\n\nClose VI Launcher, VI-MP and the game if they are running, then run the setup again.",
                            L".\n\nFerme VI Launcher, VI-MP et le jeu s'ils sont ouverts, puis relance l'installation.");
                PostMessageW(g_hwnd, kDone, 0, 0);
                return 0;
            }
            written.push_back(it.path);
            bytes += size;
            ++g_done;
        }
        // What was installed (for the uninstaller), the shortcuts, the Apps & features entry.
        {
            std::ofstream list = NewList();
            for (const std::wstring& m : g_toMove)
                list << "#moved " << Narrow(m) << "\r\n";
            for (const std::wstring& w : written)
                list << Narrow(w) << "\r\n";
            list << Narrow(kList) << "\r\n";
        }
        const fs::path launcher = g_dir / L"VI Launcher.exe";
        std::ofstream links(ListPath(), std::ios::binary | std::ios::app);
        if (g_desktop && MakeLink(DesktopLink(), launcher))
            links << "#link " << Narrow(DesktopLink().wstring()) << "\r\n";
        if (g_startMenu && MakeLink(StartLink(), launcher))
            links << "#link " << Narrow(StartLink().wstring()) << "\r\n";
        links.close();
        HideList();
        Register(bytes);
        PostMessageW(g_hwnd, kDone, 1, 0);
        return 0;
    }

    // --- Uninstall -----------------------------------------------------------------------
    DWORD WINAPI UninstallThread(LPVOID)
    {
        if (StopIfRunning())
            return 0;
        MigrateList();
        SetFileAttributesW(ListPath().c_str(), FILE_ATTRIBUTE_NORMAL);
        std::ifstream in(ListPath(), std::ios::binary);
        std::vector<std::string> lines;
        for (std::string l; std::getline(in, l);)
        {
            if (!l.empty() && l.back() == '\r')
                l.pop_back();
            if (!l.empty())
                lines.push_back(l);
        }
        in.close();
        g_total = static_cast<int>(lines.size()) + 1;
        const fs::path self = ExePath();
        std::error_code ec;
        std::vector<std::wstring> moved;
        for (const std::string& l : lines)
        {
            fs::path p;
            if (l.rfind("#moved ", 0) == 0)
            {
                moved.push_back(Widen(l.substr(7)));
                continue;
            }
            bool link = false;
            if (l.rfind("#link ", 0) == 0)
            {
                // Only the two shortcuts the setup itself makes (security review, finding 14): a path
                // of anything else written in the list is left alone.
                const std::wstring named = Widen(l.substr(6));
                if (_wcsicmp(named.c_str(), DesktopLink().c_str()) != 0 && _wcsicmp(named.c_str(), StartLink().c_str()) != 0)
                    continue;
                p = named;
                link = true;
            }
            else
            {
                const fs::path rel = Widen(l);
                if (rel.is_absolute() || rel.wstring().find(L"..") != std::wstring::npos)
                    continue;   // only files inside the game folder, as written by the setup
                p = g_dir / rel;
            }
            g_current = p.wstring();
            PostMessageW(g_hwnd, kProgress, 0, 0);
            if (fs::equivalent(p, self, ec))
                continue;   // removed after this exits
            fs::remove(p, ec);
            if (link)
            {
                ++g_done;
                continue;   // a shortcut: its folder (Desktop, Start menu) stays
            }
            // Empty folders the setup made (Content\bin\dlss...), never Content or the game folder.
            for (fs::path d = p.parent_path(); d != g_dir && d != g_dir / L"Content" && d.wstring().size() > g_dir.wstring().size(); d = d.parent_path())
                if (!fs::is_empty(d, ec) || !fs::remove(d, ec))
                    break;
            ++g_done;
        }
        // The launchers' own files (Content\config; older: next to VI Launcher.exe).
        fs::remove(g_dir / L"launcher.ini", ec);
        fs::remove(g_dir / L"servers.json", ec);
        fs::remove_all(g_dir / L"Content" / L"config", ec);
        // The game's files back where they were (renames only), if asked; Content goes if empty.
        if (g_moveBack && !moved.empty())
        {
            const fs::path content = g_dir / L"Content";
            for (const std::wstring& m : moved)
                if (m.find(L'\\') == std::wstring::npos && m.find(L'/') == std::wstring::npos && m != L".." && !fs::exists(g_dir / m, ec))
                    MoveFileExW((content / m).c_str(), (g_dir / m).c_str(), 0);
            RemoveDirectoryW(content.c_str());   // only if empty
        }
        RegDeleteKeyW(HKEY_CURRENT_USER, kUninstallKey);
        ++g_done;
        PostMessageW(g_hwnd, kDone, 1, 0);
        return 0;
    }

    // --- Update installer: replace our files ---------------------------------------------
    // 1. Every file to replace must be free (VI Launcher, VI-MP and the game closed): else
    //    the player is asked to close them and retry (nothing is killed, nothing changed).
    // 2. The current files move to vi-update-backup\ (renames), the new ones are written;
    //    on any failure the new ones go and the old ones come back.
    // 3. Success: the backup goes, the version of the Apps & features entry is updated.
    // Only the payload's files: never the game's files, saves or any .ini.
    DWORD WINAPI PatchThread(LPVOID)
    {
        if (StopIfRunning())
            return 0;
        MigrateBin();
        MigrateList();
        g_locked = false;
        g_error.clear();
        // The uninstaller too: an older one only knows the old root list (vi-installed.txt).
        std::vector<Item> items = Manifest();
        items.push_back({ 99, L"VI-Uninstall.exe" });
        g_total = static_cast<int>(items.size()) * 2;
        g_done = 0;
        std::error_code ec;
        for (const Item& it : items)
        {
            const fs::path target = g_dir / it.path;
            if (!fs::exists(target, ec))
                continue;
            HANDLE h = CreateFileW(target.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE)
            {
                g_locked = true;
                g_error = T(L"\"", L"« ") + it.path +
                          T(L"\" is in use.\n\nClose VI Launcher, VI-MP and the game, then click Retry. Nothing was changed.",
                            L" » est utilisé.\n\nFerme VI Launcher, VI-MP et le jeu, puis clique sur Réessayer. Rien n'a été modifié.");
                PostMessageW(g_hwnd, kDone, 0, 0);
                return 0;
            }
            CloseHandle(h);
        }
        const fs::path backup = g_dir / L"vi-update-backup";
        fs::remove_all(backup, ec);   // a backup left by an interrupted update: our files only
        std::vector<std::wstring> backedUp, written;
        auto rollback = [&]()
        {
            for (const std::wstring& w : written)
                fs::remove(g_dir / w, ec);
            for (const std::wstring& b : backedUp)
                MoveFileExW((backup / b).c_str(), (g_dir / b).c_str(), MOVEFILE_REPLACE_EXISTING);
            fs::remove_all(backup, ec);
        };
        for (const Item& it : items)
        {
            g_current = it.path;
            PostMessageW(g_hwnd, kProgress, 0, 0);
            const fs::path target = g_dir / it.path;
            if (fs::exists(target, ec))
            {
                fs::create_directories((backup / it.path).parent_path(), ec);
                if (!MoveFileExW(target.c_str(), (backup / it.path).c_str(), 0))
                {
                    rollback();
                    g_error = T(L"Could not set aside ", L"Impossible de mettre de côté ") + target.wstring() +
                              T(L". Everything was put back as it was.", L". Tout a été remis comme avant.");
                    PostMessageW(g_hwnd, kDone, 0, 0);
                    return 0;
                }
                backedUp.push_back(it.path);
            }
            ++g_done;
        }
        for (const Item& it : items)
        {
            g_current = it.path;
            PostMessageW(g_hwnd, kProgress, 0, 0);
            const BYTE* data = nullptr;
            DWORD size = 0;
#ifdef VI_SETUP_TESTS
            const bool simulateFailure = GetEnvironmentVariableW(L"VI_UPDATE_TEST_FAIL", nullptr, 0) && it.path.find(L"VI-MP.exe") != std::wstring::npos;
#else
            constexpr bool simulateFailure = false;   // the test hook only exists in test builds (security review, finding 14)
#endif
            if (simulateFailure || !Resource(it.id, data, size) || !WriteFileData(g_dir / it.path, data, size))
            {
                rollback();
                g_error = T(L"Could not write ", L"Impossible d'écrire ") + (g_dir / it.path).wstring() +
                          T(L". Everything was put back as it was.", L". Tout a été remis comme avant.");
                PostMessageW(g_hwnd, kDone, 0, 0);
                return 0;
            }
            written.push_back(it.path);
            ++g_done;
        }
        // 1.1.0: the runner is VI-SP.exe; the older one (ours) goes.
        for (const wchar_t* old : { L"Content\\App\\IVGame.exe", L"Content\\App\\IVGame-LICENSE.txt" })
            if (fs::exists(g_dir / VI_SP_EXE, ec))
                fs::remove(g_dir / old, ec);
        // 1.2.0: VI-MP's menus are Content\bin\VI-MP-App.exe; the older VI-MP.exe beside VI Launcher goes.
        if (fs::exists(g_dir / L"Content\\App\\VI-MP-App.exe", ec) || fs::exists(g_dir / L"Content\\App\\VI-Browser.exe", ec))
            for (const wchar_t* old : { L"VI-MP.exe", L"discord_partner_sdk.dll" })
                fs::remove(g_dir / old, ec);
        // 1.3.0: VI-MP's menus were renamed VI-Browser.exe; the old VI-MP-App.exe goes.
        if (fs::exists(g_dir / L"Content\\App\\VI-Browser.exe", ec))
            fs::remove(g_dir / L"Content\\App\\VI-MP-App.exe", ec);
        fs::remove_all(backup, ec);
        // The uninstaller's list: the new files too.
        {
            std::ifstream in(ListPath(), std::ios::binary);
            std::string listed((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            in.close();
            std::ofstream out(ListPath(), std::ios::binary | std::ios::app);
            for (const std::wstring& w : written)
                if (listed.find(Narrow(w) + "\r\n") == std::string::npos)
                    out << Narrow(w) << "\r\n";
        }
        HideList();
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS)
        {
            SetString(k, L"DisplayVersion", VI_VERSION_WSTR);
            RegCloseKey(k);
        }
        PostMessageW(g_hwnd, kDone, 1, 0);
        return 0;
    }

    void Next()
    {
        switch (g_page)
        {
        case kWelcome:
            if (IsPatcher())
            {
                if (g_folderOk)
                {
                    g_page = kWorking;
                    CreateThread(nullptr, 0, PatchThread, nullptr, 0, nullptr);
                }
            }
            else if (IsUninstaller())
            {
                g_page = kWorking;
                CreateThread(nullptr, 0, UninstallThread, nullptr, 0, nullptr);
            }
            else
            {
                g_page = kFolder;
                if (!g_dir.empty())
                    CheckFolder();
            }
            break;
        case kFolder:
            if (g_folderOk)
                g_page = g_toMove.empty() ? kOptions : kMove;
            break;
        case kMove:
            g_page = kOptions;
            break;
        case kOptions:
            g_page = kWorking;
            CreateThread(nullptr, 0, InstallThread, nullptr, 0, nullptr);
            break;
        case kFinish:
            if (!IsUninstaller() && g_launch)
                ShellExecuteW(nullptr, L"open", (g_dir / L"VI Launcher.exe").c_str(), nullptr, g_dir.c_str(), SW_SHOWNORMAL);
            DestroyWindow(g_hwnd);
            break;
        case kError:
            if (g_locked)
            {
                g_page = kWorking;   // Retry
                CreateThread(nullptr, 0, PatchThread, nullptr, 0, nullptr);
            }
            else
                DestroyWindow(g_hwnd);
            break;
        default:
            break;
        }
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_PAINT:
            Paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
            g_mouse = { static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            for (const RECT& r : { g_next, g_back, g_cancel, g_browse, g_check[0], g_check[1], g_check[2] })
                if (LOWORD(lp) == HTCLIENT && PtInRect(&r, pt))
                {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
            break;
        }
        case WM_LBUTTONUP:
        {
            const POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            if (PtInRect(&g_next, pt))
                Next();
            else if (PtInRect(&g_back, pt))
                g_page = g_page == kOptions ? (g_toMove.empty() ? kFolder : kMove) : g_page == kMove ? kFolder : kWelcome;
            else if (PtInRect(&g_cancel, pt))
                DestroyWindow(hwnd);
            else if (PtInRect(&g_browse, pt))
                Browse();
            else if (PtInRect(&g_check[0], pt) && IsUninstaller())
                g_moveBack = !g_moveBack;
            else if (PtInRect(&g_check[0], pt))
                g_desktop = !g_desktop;
            else if (PtInRect(&g_check[1], pt))
                g_startMenu = !g_startMenu;
            else if (PtInRect(&g_check[2], pt))
                g_launch = !g_launch;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_RETURN && g_page != kWorking && (g_page != kFolder || g_folderOk))
                Next();
            else if (wp == VK_ESCAPE && g_page != kWorking)
                DestroyWindow(hwnd);
            return 0;
        case kProgress:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case kDone:
            g_page = wp ? kFinish : kError;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            if (g_page == kWorking)
                return 0;   // not in the middle of copying
            break;
        case WM_DESTROY:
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
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    g_title = CreateFontW(-84, 0, 0, 0, FW_BLACK, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Bahnschrift Bold Condensed");
    g_big = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_text = CreateFontW(-17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_small = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

    // Command line (test builds only, -DVI_SETUP_TESTS; security review, finding 20): --dir "<folder>"
    // picks the folder, --silent (no window), --no-shortcuts, --keep-content. The uninstaller works where it is.
#ifdef VI_SETUP_TESTS
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i + 1 < argc; ++i)
        if (wcscmp(argv[i], L"--dir") == 0)
            g_dir = argv[i + 1];
    const bool silent = wcsstr(GetCommandLineW(), L"--silent") != nullptr;   // no window: for tests and scripts
    if (wcsstr(GetCommandLineW(), L"--no-shortcuts"))
        g_desktop = g_startMenu = false;
    if (wcsstr(GetCommandLineW(), L"--keep-content"))
        g_moveBack = false;
    LocalFree(argv);
#else
    constexpr bool silent = false;
#endif
    // An install already there (Apps & features): the setup updates it, as the update installer did.
    if constexpr (!kUninstaller && !kPatcher)
        if (g_dir.empty())
        {
            std::error_code ec;
            const fs::path found = FindInstall();
            if (!found.empty() && fs::exists(found / L"VI Launcher.exe", ec))
                g_updateMode = true;
        }
    if (IsPatcher())
    {
        if (g_dir.empty())
            g_dir = FindInstall();
        PatchCheckFolder();
    }
    else if (IsUninstaller())
        g_dir = ExePath().parent_path();
    else if (g_dir.empty())
    {
        std::error_code ec;
        if (fs::exists(ExePath().parent_path() / L"Content" / L"game_scarlett_master.exe", ec) ||
            fs::exists(ExePath().parent_path() / L"game_scarlett_master.exe", ec))
            g_dir = ExePath().parent_path();   // started from the game folder itself
    }
    if (silent)
    {
        if (IsPatcher())
        {
            if (!g_folderOk)
                return 2;
            PatchThread(nullptr);
        }
        else if (IsUninstaller())
        {
            UninstallThread(nullptr);
        }
        else
        {
            CheckFolder();
            if (!g_folderOk)
                return 2;
            InstallThread(nullptr);
        }
        CoUninitialize();
        return g_error.empty() ? 0 : 1;
    }

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"VISetup";
    RegisterClassExW(&wc);
    RECT r{ 0, 0, kW, kH };
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    g_hwnd = CreateWindowW(wc.lpszClassName, IsUninstaller() ? L"VI Launcher - Uninstall" : IsPatcher() ? L"VI Launcher - Update" : L"VI Launcher - Setup", style,
                           (GetSystemMetrics(SM_CXSCREEN) - (r.right - r.left)) / 2, (GetSystemMetrics(SM_CYSCREEN) - (r.bottom - r.top)) / 2, r.right - r.left,
                           r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    ShowWindow(g_hwnd, show);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
