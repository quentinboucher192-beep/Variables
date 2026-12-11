// Lanceur Windows : Win32 + Direct3D 11. C'est l'exécutable livré (XSYStudio.exe, autonome).
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include "app.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "platform.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static HWND g_hwnd = nullptr;
static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static IDXGISwapChain* g_swapChain = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static UINT g_resizeW = 0, g_resizeH = 0;
static bool g_occluded = false;
static bool g_running = true;
static std::vector<std::string> g_dropped;

// ------------------------------------------------------------------ UTF-8 <-> UTF-16

static std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static std::string lastErrorText() {
    DWORD e = GetLastError();
    wchar_t* buf = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, (LPWSTR)&buf, 0, nullptr);
    std::string s = buf ? narrow(buf) : ("erreur " + std::to_string(e));
    if (buf) LocalFree(buf);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '.')) s.pop_back();
    return s;
}

// ------------------------------------------------------------------ services système

namespace plat {

bool hasNativeDialogs() { return true; }

struct KindInfo { const wchar_t* filter; const wchar_t* ext; const wchar_t* title; };
static KindInfo kindInfo(FileKind k, bool save) {
    switch (k) {
        case FK_XSY: return {L"Variables Control Expert (*.xsy)\0*.xsy\0Tous les fichiers (*.*)\0*.*\0", L"XSY", L"Exporter le fichier XSY"};
        case FK_XEF: return {L"Projet Control Expert (*.xef)\0*.xef\0Tous les fichiers (*.*)\0*.*\0", L"XEF", L"Exporter le projet (XEF)"};
        case FK_ZEF: return {L"Projet Control Expert compressé (*.zef)\0*.zef\0Tous les fichiers (*.*)\0*.*\0", L"ZEF", L"Exporter le projet (ZEF)"};
        case FK_XDD: return {L"Type de données DDT (*.xdd)\0*.xdd\0Tous les fichiers (*.*)\0*.*\0", L"XDD", L"Exporter le DDT"};
        case FK_XDB: return {L"Bloc fonction DFB (*.xdb)\0*.xdb\0Tous les fichiers (*.*)\0*.*\0", L"XDB", L"Exporter le DFB"};
        case FK_TYPES: return {L"DDT, DFB ou projet (*.xdd;*.xdb;*.xef;*.zef;*.xsy)\0*.xdd;*.xdb;*.xef;*.zef;*.xsy\0Tous les fichiers (*.*)\0*.*\0", L"", L"Importer des DDT / DFB"};
        default: return {L"Fichiers Control Expert (*.xsy;*.xef;*.zef)\0*.xsy;*.xef;*.zef\0Variables (*.xsy)\0*.xsy\0Projet (*.xef;*.zef)\0*.xef;*.zef\0Tous les fichiers (*.*)\0*.*\0",
                         L"", save ? L"Enregistrer" : L"Ouvrir un fichier XSY ou un projet XEF / ZEF"};
    }
}

std::string openFileDialog(FileKind kind) {
    wchar_t file[4096] = L"";
    KindInfo ki = kindInfo(kind, false);
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = ki.filter;
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)(sizeof file / sizeof file[0]);
    ofn.lpstrTitle = ki.title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return {};
    return narrow(file);
}

std::string saveFileDialog(const std::string& suggested, FileKind kind) {
    wchar_t file[4096] = L"";
    std::wstring s = widen(suggested);
    if (s.size() < 4000) wcscpy(file, s.c_str());
    KindInfo ki = kindInfo(kind, true);
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = ki.filter;
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)(sizeof file / sizeof file[0]);
    ofn.lpstrDefExt = ki.ext;
    ofn.lpstrTitle = ki.title;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return {};
    return narrow(file);
}

bool readFile(const std::string& path, std::string& out, std::string& err) {
    HANDLE h = CreateFileW(widen(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = "ouverture impossible : " + lastErrorText(); return false; }
    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart > (1LL << 31)) { CloseHandle(h); err = "fichier trop gros ou illisible"; return false; }
    out.assign((size_t)size.QuadPart, '\0');
    DWORD got = 0;
    BOOL ok = size.QuadPart == 0 || ReadFile(h, &out[0], (DWORD)size.QuadPart, &got, nullptr);
    CloseHandle(h);
    if (!ok || got != (DWORD)size.QuadPart) { err = "lecture interrompue : " + lastErrorText(); return false; }
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& data, std::string& err) {
    std::wstring wp = widen(path), tmp = wp + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = "écriture impossible : " + lastErrorText(); return false; }
    DWORD written = 0;
    BOOL ok = data.empty() || WriteFile(h, data.data(), (DWORD)data.size(), &written, nullptr);
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || written != (DWORD)data.size()) { err = "écriture interrompue : " + lastErrorText(); DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), wp.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        err = "remplacement impossible (fichier ouvert ailleurs ?) : " + lastErrorText();
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

std::string configDir() {
    wchar_t buf[MAX_PATH] = L"";
    std::wstring d;
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) d = std::wstring(buf) + L"\\XSYStudio";
    else d = L".";
    CreateDirectoryW(d.c_str(), nullptr);
    return narrow(d);
}

std::vector<std::string> takeDroppedFiles() {
    auto v = g_dropped;
    g_dropped.clear();
    return v;
}

void setWindowTitle(const std::string& t) { if (g_hwnd) SetWindowTextW(g_hwnd, widen(t).c_str()); }

std::string fileName(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

} // namespace plat

// ------------------------------------------------------------------ Direct3D 11

static void createRenderTarget() {
    ID3D11Texture2D* back = nullptr;
    g_swapChain->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_device->CreateRenderTargetView(back, nullptr, &g_rtv); back->Release(); }
}

static void cleanupRenderTarget() {
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
}

static bool createDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL level;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 3, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &level, &g_context);
    if (hr == DXGI_ERROR_UNSUPPORTED)   // pas de carte graphique compatible (bureau à distance, VM) : rendu logiciel WARP
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 3, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &level, &g_context);
    if (FAILED(hr)) return false;
    createRenderTarget();
    return true;
}

static void cleanupDevice() {
    cleanupRenderTarget();
    if (g_swapChain) { g_swapChain->Release(); g_swapChain = nullptr; }
    if (g_context) { g_context->Release(); g_context = nullptr; }
    if (g_device) { g_device->Release(); g_device = nullptr; }
}

// ------------------------------------------------------------------ fenêtre

static LRESULT WINAPI wndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_resizeW = (UINT)LOWORD(lParam);
        g_resizeH = (UINT)HIWORD(lParam);
        return 0;
    case WM_GETMINMAXINFO: {
        auto* mm = (MINMAXINFO*)lParam;
        mm->ptMinTrackSize.x = 900;
        mm->ptMinTrackSize.y = 560;
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT* r = (const RECT*)lParam;
        SetWindowPos(hWnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wParam;
        UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n; ++i) {
            UINT len = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring w(len, L'\0');
            DragQueryFileW(drop, i, &w[0], len + 1);
            g_dropped.push_back(narrow(w));
        }
        DragFinish(drop);
        SetForegroundWindow(hWnd);
        return 0;
    }
    case WM_CLOSE:
        if (app::requestQuit()) g_running = false;   // sinon l'application demande confirmation
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;   // Alt seul ne doit pas geler la fenêtre
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    ImGui_ImplWin32_EnableDpiAwareness();
    float scale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
    if (scale <= 0) scale = 1.0f;

    WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, wndProc, 0L, 0L, inst, LoadIconW(inst, L"IDI_APP"), LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW),
                      nullptr, nullptr, L"XSYStudioWindow", LoadIconW(inst, L"IDI_APP")};
    RegisterClassExW(&wc);
    int w = (int)(1440 * scale), h = (int)(880 * scale);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    w = std::min<int>(w, work.right - work.left);
    h = std::min<int>(h, work.bottom - work.top);
    g_hwnd = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, L"XSY Studio", WS_OVERLAPPEDWINDOW,
                             work.left + (work.right - work.left - w) / 2, work.top + (work.bottom - work.top - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
    if (!createDevice(g_hwnd)) {
        cleanupDevice();
        MessageBoxW(nullptr, L"Direct3D 11 n'est pas disponible sur ce poste.", L"XSY Studio", MB_ICONERROR);
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }
    ShowWindow(g_hwnd, SW_SHOWMAXIMIZED);
    UpdateWindow(g_hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);
    app::init(scale);

    // fichier passé en argument (double-clic sur un .xsy associé, ou glisser sur l'exe)
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) app::openPath(narrow(argv[1]));
    if (argv) LocalFree(argv);

    const float clear[4] = {0.765f, 0.776f, 0.788f, 1.0f};
    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }
        if (!g_running) break;
        if (app::quitConfirmed()) break;
        if (g_occluded && g_swapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) { Sleep(10); continue; }
        g_occluded = false;
        if (g_resizeW != 0 && g_resizeH != 0) {
            cleanupRenderTarget();
            g_swapChain->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0);
            g_resizeW = g_resizeH = 0;
            createRenderTarget();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        app::frame();
        ImGui::Render();
        app::afterRender();
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_context->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        HRESULT hr = g_swapChain->Present(1, 0);
        g_occluded = (hr == DXGI_STATUS_OCCLUDED);
    }

    app::shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanupDevice();
    DestroyWindow(g_hwnd);
    UnregisterClassW(wc.lpszClassName, inst);
    return 0;
}
