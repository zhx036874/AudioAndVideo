#include "MainWindow.h"

#include "Log.h"
#include "Messages.h"
#include "RemoteMedia.h"
#include "Util.h"
#include "Version.h"
#include "resource.h"

#include <commctrl.h>
#include <magnification.h>
#include <magnification.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <windowsx.h>

#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace Gdiplus {
using std::max;
using std::min;
}
#include <objidl.h>
#include <gdiplus.h>

#ifdef small
#undef small
#endif

namespace {

constexpr UINT IDM_OPEN = 41001;
constexpr UINT IDM_OPEN_URL = 41008;
constexpr UINT IDM_OPEN_FOLDER = 41002;
constexpr UINT WM_REMOTE = WM_APP + 12;
constexpr UINT IDM_ADD = 41003;
constexpr UINT IDM_LOAD_LIST = 41004;
constexpr UINT IDM_SAVE_LIST = 41005;
constexpr UINT IDM_CLEAR = 41006;
constexpr UINT IDM_EXIT = 41007;
constexpr UINT IDM_PLAY = 41101;
constexpr UINT IDM_STOP = 41102;
constexpr UINT IDM_PREV = 41103;
constexpr UINT IDM_NEXT = 41104;
constexpr UINT IDM_MUTE = 41105;
constexpr UINT IDM_SEEK_BACK = 41106;
constexpr UINT IDM_SEEK_FWD = 41107;
constexpr UINT IDM_SEEK_BACK_LONG = 41108;
constexpr UINT IDM_SEEK_FWD_LONG = 41109;
constexpr UINT IDM_VOL_UP = 41110;
constexpr UINT IDM_VOL_DOWN = 41111;
constexpr UINT IDM_LIST_UP = 41112;
constexpr UINT IDM_LIST_DOWN = 41113;
constexpr UINT IDM_PLAY_SELECTED = 41114;
constexpr UINT IDM_REMOVE = 41115;
constexpr UINT IDM_SPEED_BASE = 41200;
constexpr UINT IDM_LOOP_OFF = 41300;
constexpr UINT IDM_LOOP_ONE = 41301;
constexpr UINT IDM_LOOP_ALL = 41302;
constexpr UINT IDM_TOGGLE_LIST = 41401;
constexpr UINT IDM_FULLSCREEN = 41402;
constexpr UINT IDM_ZOOM = 41404;
constexpr UINT IDM_LOUPE = 41405;
constexpr UINT IDM_SUBTITLE_OPEN = 41406;
constexpr UINT IDM_SUBTITLE_TOGGLE = 41407;
constexpr UINT IDM_ESCAPE = 41403;
constexpr UINT IDM_TEST_TONE = 41501;
constexpr UINT IDM_SHORTCUTS = 41502;
constexpr UINT IDM_ABOUT = 41503;
constexpr UINT IDM_CTX_PLAY = 41601;
constexpr UINT IDM_CTX_REMOVE = 41602;
constexpr UINT IDM_CTX_REVEAL = 41603;

constexpr float kSpeeds[] = {0.5f, 0.75f, 1.f, 1.25f, 1.5f, 2.f};
constexpr std::int64_t kSecond = 10000000LL;

const Gdiplus::Color kBg(255, 14, 14, 18);
const Gdiplus::Color kHeader(255, 18, 18, 24);
const Gdiplus::Color kPanel(255, 22, 22, 30);
const Gdiplus::Color kHover(255, 42, 44, 60);
const Gdiplus::Color kOn(255, 46, 54, 86);
const Gdiplus::Color kLine(255, 48, 48, 62);
const Gdiplus::Color kText(255, 236, 236, 242);
const Gdiplus::Color kDim(255, 148, 150, 168);
const Gdiplus::Color kAccent(255, 124, 156, 255);
const Gdiplus::Color kAccentDeep(255, 86, 112, 214);
const Gdiplus::Color kDanger(255, 230, 104, 122);
const Gdiplus::Color kTrack(255, 48, 48, 62);
const Gdiplus::Color kWhite(255, 248, 248, 252);

std::wstring DownloadAmount(std::int64_t bytes) {
    if (bytes < 0) {
        bytes = 0;
    }
    if (bytes < 1024) {
        return std::to_wstring(bytes) + L" B";
    }
    if (bytes < 1024 * 1024) {
        return std::to_wstring(bytes / 1024) + L" KB";
    }
    wchar_t buf[32]{};
    swprintf_s(buf, L"%.1f MB", static_cast<double>(bytes) / 1048576.0);
    return buf;
}

bool Empty(const RECT& r) {
    return r.right <= r.left || r.bottom <= r.top;
}

Gdiplus::RectF RF(const RECT& r) {
    return {static_cast<Gdiplus::REAL>(r.left), static_cast<Gdiplus::REAL>(r.top), static_cast<Gdiplus::REAL>(r.right - r.left),
            static_cast<Gdiplus::REAL>(r.bottom - r.top)};
}

void AddRound(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rc, float radius) {
    const float d = radius * 2.f;
    if (d <= 1.f || d > rc.Width || d > rc.Height) {
        path.AddRectangle(rc);
        return;
    }
    path.AddArc(rc.X, rc.Y, d, d, 180, 90);
    path.AddArc(rc.X + rc.Width - d, rc.Y, d, d, 270, 90);
    path.AddArc(rc.X + rc.Width - d, rc.Y + rc.Height - d, d, d, 0, 90);
    path.AddArc(rc.X, rc.Y + rc.Height - d, d, d, 90, 90);
    path.CloseFigure();
}

void FillRound(Gdiplus::Graphics& g, const Gdiplus::RectF& rc, float radius, const Gdiplus::Color& color) {
    if (rc.Width <= 1.f || rc.Height <= 1.f) {
        return;
    }
    Gdiplus::GraphicsPath path;
    AddRound(path, rc, radius);
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

void DrawLabel(Gdiplus::Graphics& g, const Gdiplus::Font* font, const std::wstring& text, const Gdiplus::RectF& rc, const Gdiplus::Color& color,
               Gdiplus::StringAlignment align) {
    if (font == nullptr || text.empty() || rc.Width <= 1.f) {
        return;
    }
    Gdiplus::StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush brush(color);
    g.DrawString(text.c_str(), -1, font, rc, &format, &brush);
}

std::wstring FormatRate(float rate) {
    wchar_t buffer[16];
    const float doubled = rate * 2.f;
    if (std::fabs(doubled - std::round(doubled)) < 0.05f) {
        swprintf_s(buffer, L"%.1fx", rate);
    } else {
        swprintf_s(buffer, L"%.2fx", rate);
    }
    return buffer;
}

const wchar_t* LoopLabel(RepeatMode mode) {
    switch (mode) {
    case RepeatMode::One:
        return L"单曲";
    case RepeatMode::All:
        return L"列表";
    default:
        return L"顺序";
    }
}

float UnitFromX(const RECT& rc, int x) {
    const int width = rc.right - rc.left;
    if (width <= 0) {
        return 0.f;
    }
    return std::clamp(static_cast<float>(x - rc.left) / static_cast<float>(width), 0.f, 1.f);
}

std::int64_t SeekAt(const RECT& rc, int x, std::int64_t duration) {
    if (duration <= 0) {
        return 0;
    }
    const double t = UnitFromX(rc, x);
    return static_cast<std::int64_t>(t * static_cast<double>(duration));
}

std::unique_ptr<Gdiplus::Font> MakeFont(const wchar_t* name, float size, INT style) {
    auto font = std::make_unique<Gdiplus::Font>(name, size, style, Gdiplus::UnitPixel);
    if (font && font->IsAvailable()) {
        return font;
    }
    return std::make_unique<Gdiplus::Font>(L"Segoe UI", size, style, Gdiplus::UnitPixel);
}

void DrawTriangle(Gdiplus::Graphics& g, float cx, float cy, float r, bool left, const Gdiplus::Color& color) {
    const float dir = left ? -1.f : 1.f;
    const Gdiplus::PointF points[3] = {{cx - dir * r * 0.15f, cy - r * 0.55f}, {cx - dir * r * 0.15f, cy + r * 0.55f}, {cx + dir * r * 0.7f, cy}};
    Gdiplus::SolidBrush brush(color);
    g.FillPolygon(&brush, points, 3);
}

void DrawPlayGlyph(Gdiplus::Graphics& g, const RECT& rc, bool playing) {
    const float cx = (rc.left + rc.right) / 2.f;
    const float cy = (rc.top + rc.bottom) / 2.f;
    const float r = std::min(rc.right - rc.left, rc.bottom - rc.top) / 2.f;
    Gdiplus::SolidBrush brush(kWhite);
    if (!playing) {
        const Gdiplus::PointF points[3] = {{cx - r * 0.22f, cy - r * 0.38f}, {cx - r * 0.22f, cy + r * 0.38f}, {cx + r * 0.42f, cy}};
        g.FillPolygon(&brush, points, 3);
        return;
    }
    const float w = r * 0.16f;
    const float h = r * 0.62f;
    const float gap = r * 0.14f;
    g.FillRectangle(&brush, cx - gap - w, cy - h / 2.f, w, h);
    g.FillRectangle(&brush, cx + gap, cy - h / 2.f, w, h);
}

void DrawSpeaker(Gdiplus::Graphics& g, const RECT& rc, bool muted) {
    const float cx = (rc.left + rc.right) / 2.f;
    const float cy = (rc.top + rc.bottom) / 2.f;
    const float s = std::min(rc.right - rc.left, rc.bottom - rc.top) * 0.22f;
    Gdiplus::SolidBrush brush(muted ? kDanger : kText);
    g.FillRectangle(&brush, cx - s * 1.3f, cy - s * 0.45f, s * 0.7f, s * 0.9f);
    const Gdiplus::PointF cone[3] = {{cx - s * 0.7f, cy - s * 0.45f}, {cx - s * 0.7f, cy + s * 0.45f}, {cx + s * 0.55f, cy + s * 1.05f}};
    // cone pointing right-up is easier as a polygon from body
    const Gdiplus::PointF horn[3] = {{cx - s * 0.65f, cy - s * 0.45f}, {cx + s * 0.35f, cy - s * 1.15f}, {cx + s * 0.35f, cy + s * 1.15f}};
    g.FillPolygon(&brush, horn, 3);
    Gdiplus::Pen pen(muted ? kDanger : kText, 1.6f);
    if (muted) {
        g.DrawLine(&pen, cx + s * 0.7f, cy - s * 0.7f, cx + s * 1.6f, cy + s * 0.7f);
        g.DrawLine(&pen, cx + s * 1.6f, cy - s * 0.7f, cx + s * 0.7f, cy + s * 0.7f);
    } else {
        g.DrawArc(&pen, cx + s * 0.2f, cy - s * 0.55f, s * 0.9f, s * 1.1f, -50, 100);
        g.DrawArc(&pen, cx + s * 0.45f, cy - s * 0.9f, s * 1.3f, s * 1.8f, -50, 100);
    }
    (void)cone;
}

std::vector<std::wstring> SplitOpenFiles(const wchar_t* buffer) {
    std::vector<std::wstring> parts;
    const wchar_t* cursor = buffer;
    while (cursor != nullptr && *cursor != L'\0') {
        parts.emplace_back(cursor);
        cursor += wcslen(cursor) + 1;
    }
    if (parts.size() <= 1) {
        return parts;
    }
    std::vector<std::wstring> files;
    for (std::size_t i = 1; i < parts.size(); ++i) {
        files.push_back(parts[0] + L"\\" + parts[i]);
    }
    return files;
}

std::vector<std::wstring> PickFiles(HWND owner, bool mustExist) {
    std::vector<wchar_t> buffer(32768, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter =
        L"媒体文件\0*.mp4;*.m4v;*.mov;*.wmv;*.asf;*.avi;*.mkv;*.webm;*.mpg;*.mpeg;*.mp3;*.wav;*.aac;*.m4a;*.wma;*.flac;*.ogg;*.m3u;*.m3u8\0"
        L"所有文件\0*.*\0";
    ofn.lpstrFile = buffer.data();
    ofn.nMaxFile = static_cast<DWORD>(buffer.size());
    ofn.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_PATHMUSTEXIST | (mustExist ? OFN_FILEMUSTEXIST : 0);
    ofn.lpstrTitle = L"选择媒体文件";
    if (!GetOpenFileNameW(&ofn)) {
        return {};
    }
    return SplitOpenFiles(buffer.data());
}

std::wstring PickFolder(HWND owner) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.GetAddressOf()));
    if (FAILED(hr)) {
        return {};
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(L"选择包含媒体文件的文件夹");
    if (FAILED(dialog->Show(owner))) {
        return {};
    }
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (FAILED(dialog->GetResult(item.GetAddressOf()))) {
        return {};
    }
    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) || path == nullptr) {
        return {};
    }
    std::wstring result = path;
    CoTaskMemFree(path);
    return result;
}

std::wstring PickPlaylist(HWND owner, bool save) {
    wchar_t buffer[MAX_PATH] = L"播放列表.m3u";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"M3U 播放列表\0*.m3u;*.m3u8\0";
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"m3u";
    ofn.lpstrTitle = save ? L"保存播放列表" : L"载入播放列表";
    ofn.Flags = OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    return ok ? std::wstring(buffer) : std::wstring();
}

int NearestSpeed(float rate) {
    int index = 2;
    float best = 100.f;
    for (int i = 0; i < 6; ++i) {
        const float distance = std::fabs(kSpeeds[i] - rate);
        if (distance < best) {
            best = distance;
            index = i;
        }
    }
    return index;
}

}  // namespace

struct MainWindow::UiFonts {
    std::unique_ptr<Gdiplus::Font> ui;
    std::unique_ptr<Gdiplus::Font> bold;
    std::unique_ptr<Gdiplus::Font> small;
    std::unique_ptr<Gdiplus::Font> title;
    std::unique_ptr<Gdiplus::Font> time;
    std::unique_ptr<Gdiplus::Font> hero;
};

MainWindow::MainWindow(HINSTANCE instance, int showCommand, std::vector<std::wstring> initialFiles)
    : instance_(instance), showCommand_(showCommand), initial_(std::move(initialFiles)) {
    restored_.length = sizeof(restored_);
    const std::wstring dir = AppDataDir();
    settingsPath_ = dir + L"\\settings.ini";
    playlistPath_ = dir + L"\\playlist.m3u";
    settings_.load(settingsPath_);
    volume_ = std::clamp(static_cast<float>(settings_.getDouble(L"volume", 0.8)), 0.f, 1.f);
    muted_ = settings_.getBool(L"muted", false);
    playlistVisible_ = settings_.getBool(L"playlist", true);
    int repeat = settings_.getInt(L"repeat", 0);
    if (repeat < 0 || repeat > 2) {
        repeat = 0;
    }
    repeat_ = static_cast<RepeatMode>(repeat);
    rate_ = static_cast<float>(settings_.getDouble(L"rate", 1.0));
    if (rate_ < 0.25f || rate_ > 4.f) {
        rate_ = 1.f;
    }
    if (initial_.empty() && playlist_.loadM3u(playlistPath_)) {
        const int index = settings_.getInt(L"playlist.index", 0);
        if (index >= 0 && index < playlist_.size()) {
            playlist_.setCurrent(index);
            selected_ = index;
        } else if (!playlist_.empty()) {
            playlist_.setCurrent(0);
            selected_ = 0;
        }
    }
}

MainWindow::~MainWindow() {
    {
        std::lock_guard<std::mutex> lock(remoteMu_);
        remoteAlive_.store(false);
    }
    stopRemote();
    if (accel_ != nullptr) {
        DestroyAcceleratorTable(accel_);
        accel_ = nullptr;
    }
    fonts_.reset();
    hideLoupe();
    if (loupeHost_ != nullptr) {
        DestroyWindow(loupeHost_);
        loupeHost_ = nullptr;
        loupeMag_ = nullptr;
    }
    if (subtitleHwnd_ != nullptr) {
        DestroyWindow(subtitleHwnd_);
        subtitleHwnd_ = nullptr;
    }
    if (subtitleBitmap_ != nullptr) {
        DeleteObject(subtitleBitmap_);
        subtitleBitmap_ = nullptr;
    }
    if (loupeReady_) {
        MagUninitialize();
        loupeReady_ = false;
    }
}

LRESULT CALLBACK LoupeHostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillRect(reinterpret_cast<HDC>(wp), &rc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool MainWindow::create() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = L"LuminaMainWindow";
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::error(L"注册主窗口类失败");
        return false;
    }

    WNDCLASSEXW video{};
    video.cbSize = sizeof(video);
    video.lpfnWndProc = VideoProc;
    video.hInstance = instance_;
    video.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    video.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    video.lpszClassName = L"LuminaVideoView";
    if (RegisterClassExW(&video) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::error(L"注册视频窗口类失败");
        return false;
    }

    WNDCLASSEXW loupe{};
    loupe.cbSize = sizeof(loupe);
    loupe.lpfnWndProc = LoupeHostProc;
    loupe.hInstance = instance_;
    loupe.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    loupe.lpszClassName = L"LuminaLoupeHost";
    if (RegisterClassExW(&loupe) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::error(L"注册放大镜窗口类失败");
        return false;
    }

    int width = std::clamp(settings_.getInt(L"window.w", 1280), 720, 3840);
    int height = std::clamp(settings_.getInt(L"window.h", 800), 480, 2160);
    int x = 0;
    int y = 0;
    if (settings_.has(L"window.x") && settings_.has(L"window.y")) {
        x = settings_.getInt(L"window.x", 0);
        y = settings_.getInt(L"window.y", 0);
        RECT rc{x, y, x + width, y + height};
        if (MonitorFromRect(&rc, MONITOR_DEFAULTTONULL) == nullptr) {
            x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
            y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
        }
    } else {
        x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
        y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
    }

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, L"LuminaMainWindow", kAppName, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, x, y, width,
                             height, nullptr, nullptr, instance_, this);
    if (hwnd_ == nullptr) {
        Log::error(L"CreateWindow 失败");
        return false;
    }
    return true;
}

int MainWindow::run() {
    const bool maximized = settings_.getBool(L"window.max", false);
    int command = showCommand_;
    if (maximized && (command == SW_SHOWNORMAL || command == SW_SHOWDEFAULT || command == SW_SHOW || command == SW_RESTORE)) {
        command = SW_SHOWMAXIMIZED;
    }
    ShowWindow(hwnd_, command);
    UpdateWindow(hwnd_);
    startup();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (accel_ == nullptr || TranslateAcceleratorW(hwnd_, accel_, &msg) == 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->hwnd_ = hwnd;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (self == nullptr) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    }
    return self->handle(msg, wp, lp);
}

LRESULT CALLBACK MainWindow::VideoProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self != nullptr && msg == WM_PARENTNOTIFY && LOWORD(wp) == WM_CREATE) {
        self->hookVideoChildren();
    }
    if (msg == WM_PARENTNOTIFY && LOWORD(wp) == WM_LBUTTONDOWN && self != nullptr) {
        self->onVideoClick();
    }
    if (self != nullptr && msg == WM_MOUSEWHEEL) {
        self->onVideoWheel(wp, lp);
        return 0;
    }
    if (msg == WM_ERASEBKGND) {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        FillRect(reinterpret_cast<HDC>(wp), &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        return 1;
    }
    if (msg == WM_SETCURSOR && self != nullptr && self->cursorHidden()) {
        SetCursor(nullptr);
        return TRUE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::VideoChildProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto* self = reinterpret_cast<MainWindow*>(data);
    if (self == nullptr) {
        return DefSubclassProc(hwnd, msg, wp, lp);
    }
    switch (msg) {
    case WM_MOUSEWHEEL:
        self->onVideoWheel(wp, lp);
        return 0;
    case WM_LBUTTONDOWN:
        if (self->beginVideoPan(hwnd, lp)) {
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (self->moveVideoPan(hwnd, lp)) {
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (self->endVideoPan(hwnd)) {
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (self->cursorHidden()) {
            SetCursor(nullptr);
            return TRUE;
        }
        if (self->frameZoom_.active() && self->canPauseZoom()) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return TRUE;
        }
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, VideoChildProc, 1);
        break;
    default:
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

BOOL CALLBACK MainWindow::HookVideoChild(HWND child, LPARAM lp) {
    auto* self = reinterpret_cast<MainWindow*>(lp);
    if (child != nullptr && self != nullptr) {
        SetWindowSubclass(child, VideoChildProc, 1, reinterpret_cast<DWORD_PTR>(self));
        EnumChildWindows(child, HookVideoChild, lp);
    }
    return TRUE;
}

LRESULT MainWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        onCreate();
        return 0;
    case WM_CLOSE:
        saveState();
        {
            std::lock_guard<std::mutex> lock(remoteMu_);
            remoteAlive_.store(false);
        }
        stopRemote();
        if (player_) {
            player_->setListener(nullptr);
            player_->close();
        }
        DestroyWindow(hwnd_);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd_, 1);
        PostQuitMessage(0);
        return 0;
    case WM_ENDSESSION:
        saveState();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd_, &ps);
        onPaint(hdc);
        EndPaint(hwnd_, &ps);
        return 0;
    }
    case WM_SIZE:
        layout();
        invalidate();
        return 0;
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wp);
        auto* rc = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd_, nullptr, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, SWP_NOZORDER | SWP_NOACTIVATE);
        rebuildFonts();
        layout();
        invalidate();
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize.x = scale(760);
        info->ptMinTrackSize.y = scale(480);
        return 0;
    }
    case WM_COMMAND:
        if (player_ && player_->busy()) {
            return 0;
        }
        onCommand(LOWORD(wp));
        return 0;
    case WM_INITMENUPOPUP:
        updateMenu(reinterpret_cast<HMENU>(wp));
        return 0;
    case WM_TIMER:
        onTimer();
        return 0;
    case WM_REMOTE:
        onRemote();
        return 0;
    case WM_PLAYER_NOTE:
        if (player_) {
            player_->pumpNote(reinterpret_cast<void*>(lp));
        }
        return 0;
    case WM_PLAY_ENDED:
        onEnded();
        return 0;
    case WM_DROPFILES:
        onDrop(reinterpret_cast<HDROP>(wp));
        return 0;
    case WM_MOUSEMOVE: {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        lastActivity_ = GetTickCount();
        if (fullscreen_ && !chrome_) {
            chrome_ = true;
            layout();
        }
        if (seeking_) {
            seekPreview_ = SeekAt(lay_.seek, point.x, player_ ? player_->duration() : 0);
        } else if (volumeDrag_) {
            volume_ = UnitFromX(lay_.volume, point.x);
            if (volume_ > 0.001f) {
                muted_ = false;
            }
            applyVolume();
        } else if (scrollDrag_) {
            const int rh = std::max(1, rowHeight());
            scroll_ = scrollAnchor_ + (point.y - scrollAnchorY_) / rh;
            clampScroll();
        } else {
            int row = -1;
            hot_ = hitTest(point, &row);
            hoverRow_ = row;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&track);
        }
        invalidate();
        return 0;
    }
    case WM_MOUSELEAVE:
        if (!seeking_ && !volumeDrag_ && !scrollDrag_) {
            hot_ = Hot::None;
            hoverRow_ = -1;
            invalidate();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int row = -1;
        hot_ = hitTest(point, &row);
        pressed_ = hot_;
        SetCapture(hwnd_);
        if (hot_ == Hot::Seek) {
            seeking_ = true;
            seekPreview_ = SeekAt(lay_.seek, point.x, player_ ? player_->duration() : 0);
        } else if (hot_ == Hot::Volume) {
            volumeDrag_ = true;
            volume_ = UnitFromX(lay_.volume, point.x);
            if (volume_ > 0.001f) {
                muted_ = false;
            }
            applyVolume();
        } else if (hot_ == Hot::Scroll) {
            const RECT thumb = thumbRect();
            if (!Empty(thumb) && PtInRect(&thumb, point)) {
                scrollDrag_ = true;
                scrollAnchorY_ = point.y;
                scrollAnchor_ = scroll_;
            } else if (!Empty(thumb) && point.y < thumb.top) {
                scroll_ -= visibleRows();
                clampScroll();
            } else {
                scroll_ += visibleRows();
                clampScroll();
            }
        } else if (hot_ == Hot::Row) {
            selected_ = row;
        }
        invalidate();
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int row = -1;
        const Hot hot = hitTest(point, &row);
        const Hot armed = pressed_;
        pressed_ = Hot::None;
        if (seeking_ && player_) {
            player_->seek(seekPreview_);
        }
        seeking_ = false;
        const bool draggedVolume = volumeDrag_;
        volumeDrag_ = false;
        scrollDrag_ = false;
        ReleaseCapture();
        if (armed == hot) {
            switch (armed) {
            case Hot::Prev:
                onCommand(IDM_PREV);
                break;
            case Hot::Play:
                onCommand(IDM_PLAY);
                break;
            case Hot::Next:
                onCommand(IDM_NEXT);
                break;
            case Hot::Mute:
                onCommand(IDM_MUTE);
                break;
            case Hot::Speed:
                cycleSpeed(1);
                break;
            case Hot::Loop:
                cycleRepeat();
                break;
            case Hot::Zoom:
                stepVideoZoom();
                break;
            case Hot::Loupe:
                toggleLoupe();
                break;
            case Hot::List:
                togglePlaylist();
                break;
            case Hot::Row:
                if (row >= 0) {
                    selected_ = row;
                }
                break;
            default:
                break;
            }
        }
        if (draggedVolume) {
            saveState();
        }
        invalidate();
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int row = -1;
        const Hot hot = hitTest(point, &row);
        if (hot == Hot::Row && row >= 0) {
            playIndex(row, true);
        } else if ((hot == Hot::None || hot == Hot::Seek) && PtInRect(&lay_.video, point) && !PtInRect(&lay_.controls, point)) {
            toggleFullscreen();
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int row = -1;
        if (hitTest(point, &row) == Hot::Row && row >= 0) {
            selected_ = row;
            contextRow_ = row;
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, IDM_CTX_PLAY, L"播放");
            AppendMenuW(menu, MF_STRING, IDM_CTX_REVEAL, L"在资源管理器中显示");
            AppendMenuW(menu, MF_STRING, IDM_CTX_REMOVE, L"从列表移除");
            POINT screen = point;
            ClientToScreen(hwnd_, &screen);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr);
            DestroyMenu(menu);
            invalidate();
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd_, &point);
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (listShown() && PtInRect(&lay_.playlist, point)) {
            scroll_ -= (delta / WHEEL_DELTA) * 3;
            clampScroll();
            invalidate();
        } else if (loupeOn_ && PtInRect(&lay_.video, point) && player_ && player_->hasVideo()) {
            setLoupeZoom(NextLoupeZoom(loupeZoom_, delta > 0 ? 1 : -1));
        } else if (PtInRect(&lay_.video, point) && canPauseZoom()) {
            zoomAtClient(point, delta / WHEEL_DELTA);
        } else {
            changeVolume(delta > 0 ? 0.05f : -0.05f);
        }
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            if (cursorHidden()) {
                SetCursor(nullptr);
                return TRUE;
            }
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(hwnd_, &point);
            const Hot hot = hitTest(point, nullptr);
            const bool hand = hot != Hot::None && hot != Hot::Seek && hot != Hot::Volume && hot != Hot::Scroll && hot != Hot::Row;
            SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    default:
        break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

void MainWindow::onCreate() {
    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0) {
        dpi_ = 96;
    }
    rebuildFonts();
    video_ = CreateWindowExW(0, L"LuminaVideoView", L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 0, 0, hwnd_, nullptr, instance_, this);
    player_ = std::make_unique<Player>(hwnd_);
    player_->setVideoWindow(video_);
    player_->setVolume(volume_);
    player_->setMuted(muted_);
    player_->setRate(rate_);
    player_->setListener([this](const PlayerNotice& notice) { onNotice(notice); });
    DragAcceptFiles(hwnd_, TRUE);
    createMenu();
    createAccel();
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd_, 19, &dark, sizeof(dark));
    lastActivity_ = GetTickCount();
    GetCursorPos(&lastCursor_);
    SetTimer(hwnd_, 1, 100, nullptr);
    subtitleHwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP,
                                    0, 0, 0, 0, hwnd_, nullptr, instance_, nullptr);
    layout();
    if (video_ != nullptr) {
        ShowWindow(video_, SW_HIDE);
    }
}

void MainWindow::startup() {
    if (!initial_.empty()) {
        openPaths(initial_, true);
        initial_.clear();
        return;
    }
    ensureVisible(selected_);
    updateTitle();
    invalidate();
}

void MainWindow::createMenu() {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_OPEN, L"打开文件…\tCtrl+O");
    AppendMenuW(file, MF_STRING, IDM_OPEN_FOLDER, L"打开文件夹…\tCtrl+D");
    AppendMenuW(file, MF_STRING, IDM_OPEN_URL, L"打开网址…\tCtrl+U");
    AppendMenuW(file, MF_STRING, IDM_ADD, L"添加到播放列表…\tCtrl+Shift+O");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_LOAD_LIST, L"载入播放列表…");
    AppendMenuW(file, MF_STRING, IDM_SAVE_LIST, L"保存播放列表…\tCtrl+S");
    AppendMenuW(file, MF_STRING, IDM_CLEAR, L"清空播放列表");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"退出\tCtrl+Q");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"文件");

    HMENU play = CreatePopupMenu();
    AppendMenuW(play, MF_STRING, IDM_PLAY, L"播放/暂停\t空格");
    AppendMenuW(play, MF_STRING, IDM_STOP, L"停止");
    AppendMenuW(play, MF_STRING, IDM_PREV, L"上一项\tP");
    AppendMenuW(play, MF_STRING, IDM_NEXT, L"下一项\tN");
    AppendMenuW(play, MF_SEPARATOR, 0, nullptr);
    HMENU speed = CreatePopupMenu();
    const wchar_t* labels[] = {L"0.5x", L"0.75x", L"1.0x", L"1.25x", L"1.5x", L"2.0x"};
    for (UINT i = 0; i < 6; ++i) {
        AppendMenuW(speed, MF_STRING, IDM_SPEED_BASE + i, labels[i]);
    }
    AppendMenuW(play, MF_POPUP, reinterpret_cast<UINT_PTR>(speed), L"播放速度");
    AppendMenuW(play, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(play, MF_STRING, IDM_LOOP_OFF, L"顺序播放");
    AppendMenuW(play, MF_STRING, IDM_LOOP_ONE, L"单曲循环");
    AppendMenuW(play, MF_STRING, IDM_LOOP_ALL, L"列表循环");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(play), L"播放");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_TOGGLE_LIST, L"播放列表\tCtrl+L");
    AppendMenuW(view, MF_STRING, IDM_FULLSCREEN, L"全屏\tF");
    AppendMenuW(view, MF_STRING, IDM_ZOOM, L"放大画面");
    AppendMenuW(view, MF_STRING, IDM_LOUPE, L"放大镜");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, IDM_SUBTITLE_OPEN, L"加载字幕…");
    AppendMenuW(view, MF_STRING, IDM_SUBTITLE_TOGGLE, L"显示字幕");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"视图");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_TEST_TONE, L"播放测试音");
    AppendMenuW(help, MF_STRING, IDM_SHORTCUTS, L"快捷键");
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"关于 Lumina");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"帮助");
    SetMenu(hwnd_, bar);
}

void MainWindow::createAccel() {
    ACCEL acc[] = {
        {FCONTROL | FVIRTKEY, 'O', IDM_OPEN},
        {FCONTROL | FVIRTKEY, 'U', IDM_OPEN_URL},
        {FCONTROL | FSHIFT | FVIRTKEY, 'O', IDM_ADD},
        {FCONTROL | FVIRTKEY, 'D', IDM_OPEN_FOLDER},
        {FCONTROL | FVIRTKEY, 'L', IDM_TOGGLE_LIST},
        {FCONTROL | FVIRTKEY, 'Q', IDM_EXIT},
        {FCONTROL | FVIRTKEY, 'S', IDM_SAVE_LIST},
        {FVIRTKEY, VK_SPACE, IDM_PLAY},
        {FVIRTKEY, VK_MEDIA_PLAY_PAUSE, IDM_PLAY},
        {FVIRTKEY, VK_MEDIA_STOP, IDM_STOP},
        {FVIRTKEY, VK_MEDIA_NEXT_TRACK, IDM_NEXT},
        {FVIRTKEY, VK_MEDIA_PREV_TRACK, IDM_PREV},
        {FVIRTKEY, 'N', IDM_NEXT},
        {FVIRTKEY, 'P', IDM_PREV},
        {FVIRTKEY, 'M', IDM_MUTE},
        {FVIRTKEY, 'F', IDM_FULLSCREEN},
        {FALT | FVIRTKEY, VK_RETURN, IDM_FULLSCREEN},
        {FVIRTKEY, VK_ESCAPE, IDM_ESCAPE},
        {FVIRTKEY, VK_LEFT, IDM_SEEK_BACK},
        {FVIRTKEY, VK_RIGHT, IDM_SEEK_FWD},
        {FSHIFT | FVIRTKEY, VK_LEFT, IDM_SEEK_BACK_LONG},
        {FSHIFT | FVIRTKEY, VK_RIGHT, IDM_SEEK_FWD_LONG},
        {FVIRTKEY, VK_UP, IDM_VOL_UP},
        {FVIRTKEY, VK_DOWN, IDM_VOL_DOWN},
        {FCONTROL | FVIRTKEY, VK_UP, IDM_LIST_UP},
        {FCONTROL | FVIRTKEY, VK_DOWN, IDM_LIST_DOWN},
        {FVIRTKEY, VK_RETURN, IDM_PLAY_SELECTED},
        {FVIRTKEY, VK_DELETE, IDM_REMOVE},
    };
    accel_ = CreateAcceleratorTableW(acc, static_cast<int>(sizeof(acc) / sizeof(acc[0])));
}

void MainWindow::updateMenu(HMENU menu) {
    CheckMenuItem(menu, IDM_TOGGLE_LIST, MF_BYCOMMAND | (playlistVisible_ ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_FULLSCREEN, MF_BYCOMMAND | (fullscreen_ ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_SUBTITLE_TOGGLE, MF_BYCOMMAND | (subtitlesOn_ ? MF_CHECKED : MF_UNCHECKED));
    EnableMenuItem(menu, IDM_SUBTITLE_TOGGLE, MF_BYCOMMAND | (subtitles_.cues.empty() ? MF_GRAYED : MF_ENABLED));
    CheckMenuRadioItem(menu, IDM_LOOP_OFF, IDM_LOOP_ALL, IDM_LOOP_OFF + static_cast<UINT>(repeat_), MF_BYCOMMAND);
    CheckMenuRadioItem(menu, IDM_SPEED_BASE, IDM_SPEED_BASE + 5, IDM_SPEED_BASE + static_cast<UINT>(NearestSpeed(rate_)), MF_BYCOMMAND);
    EnableMenuItem(menu, IDM_PREV, MF_BYCOMMAND | (playlist_.empty() ? MF_GRAYED : MF_ENABLED));
    EnableMenuItem(menu, IDM_NEXT, MF_BYCOMMAND | (playlist_.empty() ? MF_GRAYED : MF_ENABLED));
    EnableMenuItem(menu, IDM_REMOVE, MF_BYCOMMAND | (selected_ < 0 ? MF_GRAYED : MF_ENABLED));
}

void MainWindow::onCommand(UINT id) {
    if (id >= IDM_SPEED_BASE && id < IDM_SPEED_BASE + 6) {
        setSpeed(kSpeeds[id - IDM_SPEED_BASE]);
        return;
    }
    switch (id) {
    case IDM_OPEN:
        openPaths(PickFiles(hwnd_, true), true);
        break;
    case IDM_ADD:
        openPaths(PickFiles(hwnd_, true), false);
        break;
    case IDM_OPEN_URL:
        promptRemote();
        break;
    case IDM_OPEN_FOLDER: {
        const std::wstring folder = PickFolder(hwnd_);
        if (!folder.empty()) {
            openPaths({folder}, true);
        }
        break;
    }
    case IDM_LOAD_LIST: {
        const std::wstring path = PickPlaylist(hwnd_, false);
        if (path.empty()) {
            break;
        }
        Playlist loaded;
        if (!loaded.loadM3u(path)) {
            setStatus(L"无法读取播放列表", true);
            break;
        }
        if (player_) {
            player_->close();
        }
        playlist_ = std::move(loaded);
        selected_ = playlist_.empty() ? -1 : 0;
        if (!playlist_.empty()) {
            playlist_.setCurrent(0);
        }
        scroll_ = 0;
        setStatus(L"已载入播放列表", false, 2000);
        updateTitle();
        saveState();
        invalidate();
        break;
    }
    case IDM_SAVE_LIST: {
        const std::wstring path = PickPlaylist(hwnd_, true);
        if (path.empty()) {
            break;
        }
        if (!playlist_.saveM3u(path)) {
            setStatus(L"无法保存播放列表", true);
        } else {
            setStatus(L"播放列表已保存", false, 2000);
        }
        break;
    }
    case IDM_CLEAR:
        if (player_) {
            player_->close();
        }
        playlist_.clear();
        selected_ = -1;
        scroll_ = 0;
        updateTitle();
        saveState();
        invalidate();
        break;
    case IDM_EXIT:
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        break;
    case IDM_PLAY:
        if (!player_) {
            break;
        }
        if (player_->state() == PlayerState::Playing) {
            player_->pause();
        } else if (!player_->path().empty() && (player_->state() == PlayerState::Paused || player_->state() == PlayerState::Stopped ||
                                                player_->state() == PlayerState::Ended)) {
            resetVideoZoom();
            player_->play();
        } else if (playlist_.current() >= 0) {
            playIndex(playlist_.current(), true);
        } else if (selected_ >= 0) {
            playIndex(selected_, true);
        } else if (!playlist_.empty()) {
            playIndex(0, true);
        } else {
            openPaths(PickFiles(hwnd_, true), true);
        }
        break;
    case IDM_STOP:
        resetVideoZoom();
        if (player_) {
            player_->stop();
        }
        break;
    case IDM_PREV:
        if (playlist_.empty()) {
            break;
        }
        if (player_ && !player_->path().empty() && player_->position() > 3 * kSecond) {
            player_->seek(0);
            if (player_->state() != PlayerState::Playing && player_->state() != PlayerState::Opening) {
                player_->play();
            }
            break;
        }
        playlist_.previous(repeat_ == RepeatMode::All ? RepeatMode::All : RepeatMode::Off);
        playIndex(playlist_.current(), true);
        break;
    case IDM_NEXT:
        if (playlist_.empty()) {
            break;
        }
        if (!playlist_.next(repeat_ == RepeatMode::All ? RepeatMode::All : RepeatMode::Off)) {
            setStatus(L"已经是最后一项", false, 1500);
            break;
        }
        playIndex(playlist_.current(), true);
        break;
    case IDM_MUTE:
        muted_ = !muted_;
        applyVolume();
        setStatus(muted_ ? L"已静音" : L"已取消静音", false, 1000);
        saveState();
        break;
    case IDM_SEEK_BACK:
        seekBy(-5 * kSecond);
        break;
    case IDM_SEEK_FWD:
        seekBy(5 * kSecond);
        break;
    case IDM_SEEK_BACK_LONG:
        seekBy(-30 * kSecond);
        break;
    case IDM_SEEK_FWD_LONG:
        seekBy(30 * kSecond);
        break;
    case IDM_VOL_UP:
        changeVolume(0.05f);
        break;
    case IDM_VOL_DOWN:
        changeVolume(-0.05f);
        break;
    case IDM_LIST_UP:
    case IDM_LIST_DOWN:
        if (playlist_.empty()) {
            break;
        }
        if (selected_ < 0) {
            selected_ = 0;
        } else {
            selected_ += id == IDM_LIST_DOWN ? 1 : -1;
        }
        selected_ = std::clamp(selected_, 0, playlist_.size() - 1);
        ensureVisible(selected_);
        invalidate();
        break;
    case IDM_PLAY_SELECTED:
        if (selected_ >= 0) {
            playIndex(selected_, true);
        }
        break;
    case IDM_REMOVE:
        removeAt(selected_);
        break;
    case IDM_LOOP_OFF:
        setRepeat(RepeatMode::Off);
        break;
    case IDM_LOOP_ONE:
        setRepeat(RepeatMode::One);
        break;
    case IDM_LOOP_ALL:
        setRepeat(RepeatMode::All);
        break;
    case IDM_TOGGLE_LIST:
        togglePlaylist();
        break;
    case IDM_FULLSCREEN:
        toggleFullscreen();
        break;
    case IDM_ZOOM:
        stepVideoZoom();
        break;
    case IDM_LOUPE:
        toggleLoupe();
        break;
    case IDM_SUBTITLE_OPEN: {
        std::vector<wchar_t> buffer(32768, L'\0');
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd_;
        ofn.lpstrFilter = L"字幕\0*.srt;*.vtt;*.ass;*.ssa\0所有文件\0*.*\0";
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = static_cast<DWORD>(buffer.size());
        ofn.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
        ofn.lpstrTitle = L"加载字幕";
        if (GetOpenFileNameW(&ofn)) {
            loadSubtitleFile(buffer.data(), true);
        }
        break;
    }
    case IDM_SUBTITLE_TOGGLE:
        subtitlesOn_ = !subtitlesOn_;
        subtitleShown_.clear();
        updateSubtitleOverlay();
        setStatus(subtitlesOn_ ? L"字幕已显示" : L"字幕已关闭", false, 1500);
        break;
    case IDM_ESCAPE:
        if (fullscreen_) {
            exitFullscreen();
        }
        break;
    case IDM_TEST_TONE:
        playTestTone();
        break;
    case IDM_SHORTCUTS:
        showShortcuts();
        break;
    case IDM_ABOUT:
        showAbout();
        break;
    case IDM_CTX_PLAY:
        if (contextRow_ >= 0) {
            playIndex(contextRow_, true);
        }
        break;
    case IDM_CTX_REMOVE:
        removeAt(contextRow_);
        break;
    case IDM_CTX_REVEAL:
        if (const PlaylistItem* item = playlist_.item(contextRow_)) {
            reveal(item->path);
        }
        break;
    default:
        break;
    }
}

void MainWindow::onPaint(HDC hdc) {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width <= 0 || height <= 0 || fonts_ == nullptr) {
        return;
    }
    HDC memory = CreateCompatibleDC(hdc);
    HBITMAP bitmap = CreateCompatibleBitmap(hdc, width, height);
    HGDIOBJ old = SelectObject(memory, bitmap);
    {
        Gdiplus::Graphics graphics(memory);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        PaintUi(*this, graphics);
    }
    BitBlt(hdc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

void PaintUi(MainWindow& window, Gdiplus::Graphics& g) {
    RECT client{};
    GetClientRect(window.hwnd_, &client);
    Gdiplus::SolidBrush bg(kBg);
    g.FillRectangle(&bg, 0, 0, client.right, client.bottom);
    if (window.chrome_) {
        Gdiplus::SolidBrush accent(kAccent);
        g.FillRectangle(&accent, 0, 0, client.right, std::max(2, window.scale(3)));
    }

    const bool video = window.player_ && window.player_->hasVideo();
    const std::int64_t duration = window.player_ ? window.player_->duration() : 0;
    const std::int64_t position = window.seeking_ ? window.seekPreview_ : (window.player_ ? window.player_->position() : 0);
    const float ratio = duration > 0 ? std::clamp(static_cast<float>(static_cast<double>(position) / static_cast<double>(duration)), 0.f, 1.f) : 0.f;

    if (!video && !Empty(window.lay_.video)) {
        Gdiplus::SolidBrush stage(Gdiplus::Color(255, 12, 12, 16));
        g.FillRectangle(&stage, RF(window.lay_.video));
        const float cx = (window.lay_.video.left + window.lay_.video.right) / 2.f;
        const float cy = window.lay_.video.top + (window.lay_.video.bottom - window.lay_.video.top) * 0.42f;
        const float radius = std::max(48.f, std::min(window.lay_.video.right - window.lay_.video.left, window.lay_.video.bottom - window.lay_.video.top) * 0.22f);
        const bool hasMedia = window.player_ && !window.player_->path().empty();
        if (hasMedia) {
            Gdiplus::Pen track(kTrack, static_cast<Gdiplus::REAL>(window.scale(7)));
            g.DrawEllipse(&track, cx - radius, cy - radius, radius * 2.f, radius * 2.f);
            if (ratio > 0.001f) {
                Gdiplus::Pen prog(kAccent, static_cast<Gdiplus::REAL>(window.scale(7)));
                prog.SetStartCap(Gdiplus::LineCapRound);
                prog.SetEndCap(Gdiplus::LineCapRound);
                g.DrawArc(&prog, cx - radius, cy - radius, radius * 2.f, radius * 2.f, -90.f, 360.f * ratio);
            }
            const float inner = radius - window.scale(16);
            Gdiplus::GraphicsPath disc;
            disc.AddEllipse(cx - inner, cy - inner, inner * 2.f, inner * 2.f);
            Gdiplus::PathGradientBrush gradient(&disc);
            gradient.SetCenterColor(Gdiplus::Color(255, 78, 88, 122));
            Gdiplus::Color surround[] = {Gdiplus::Color(255, 28, 30, 44)};
            INT count = 1;
            gradient.SetSurroundColors(surround, &count);
            g.FillEllipse(&gradient, cx - inner, cy - inner, inner * 2.f, inner * 2.f);
            Gdiplus::SolidBrush hole(kBg);
            const float holeR = static_cast<float>(window.scale(12));
            g.FillEllipse(&hole, cx - holeR, cy - holeR, holeR * 2.f, holeR * 2.f);

            const PlaylistItem* item = window.playlist_.currentItem();
            std::wstring title = item != nullptr ? window.nowPlaying() : FileStemOf(window.player_->path());
            std::wstring artist = item != nullptr ? item->artist : L"";
            Gdiplus::RectF titleRc(static_cast<float>(window.lay_.video.left + window.scale(24)), cy + radius + window.scale(18),
                                   static_cast<float>(window.lay_.video.right - window.lay_.video.left - window.scale(48)), static_cast<float>(window.scale(36)));
            DrawLabel(g, window.fonts_->hero.get(), title, titleRc, kText, Gdiplus::StringAlignmentCenter);
            Gdiplus::RectF subRc = titleRc;
            subRc.Y += window.scale(34);
            subRc.Height = static_cast<float>(window.scale(22));
            DrawLabel(g, window.fonts_->ui.get(), artist.empty() ? L"音频" : artist, subRc, kDim, Gdiplus::StringAlignmentCenter);
            Gdiplus::RectF timeRc = subRc;
            timeRc.Y += window.scale(26);
            DrawLabel(g, window.fonts_->time.get(), FormatMediaTime(position) + L"  /  " + (duration > 0 ? FormatMediaTime(duration) : std::wstring(L"--:--")),
                      timeRc, kAccent, Gdiplus::StringAlignmentCenter);
        } else {
            DrawLabel(g, window.fonts_->hero.get(), L"将音视频文件拖到这里",
                      Gdiplus::RectF(static_cast<float>(window.lay_.video.left), cy - window.scale(20), static_cast<float>(window.lay_.video.right - window.lay_.video.left),
                                     static_cast<float>(window.scale(40))),
                      kText, Gdiplus::StringAlignmentCenter);
            DrawLabel(g, window.fonts_->ui.get(), L"或按 Ctrl+O 打开，Ctrl+D 打开文件夹",
                      Gdiplus::RectF(static_cast<float>(window.lay_.video.left), cy + window.scale(24), static_cast<float>(window.lay_.video.right - window.lay_.video.left),
                                     static_cast<float>(window.scale(28))),
                      kDim, Gdiplus::StringAlignmentCenter);
            DrawLabel(g, window.fonts_->small.get(), L"MP4 · WMV · AVI · MP3 · WAV · AAC · M4A · WMA",
                      Gdiplus::RectF(static_cast<float>(window.lay_.video.left), cy + window.scale(56), static_cast<float>(window.lay_.video.right - window.lay_.video.left),
                                     static_cast<float>(window.scale(22))),
                      kDim, Gdiplus::StringAlignmentCenter);
        }
    }

    if (window.chrome_ && !Empty(window.lay_.header)) {
        Gdiplus::SolidBrush header(kHeader);
        g.FillRectangle(&header, RF(window.lay_.header));
        FillRound(g, RF(window.lay_.logo), static_cast<float>(window.scale(8)), kAccent);
        DrawPlayGlyph(g, window.lay_.logo, false);
        Gdiplus::RectF brand(static_cast<float>(window.lay_.logo.right + window.scale(10)), static_cast<float>(window.lay_.logo.top), static_cast<float>(window.scale(90)),
                             static_cast<float>(window.lay_.logo.bottom - window.lay_.logo.top));
        DrawLabel(g, window.fonts_->bold.get(), L"Lumina", brand, kText, Gdiplus::StringAlignmentNear);

        std::wstring chip;
        Gdiplus::Color chipColor = kDim;
        if (window.statusError_ && !window.status_.empty()) {
            chip = window.status_;
            chipColor = kDanger;
        } else if (!window.status_.empty() && GetTickCount() <= window.statusUntil_) {
            chip = window.status_;
        }
        Gdiplus::RectF titleRc = RF(window.lay_.title);
        titleRc.X = brand.X + brand.Width;
        titleRc.Width = RF(window.lay_.listBtn).X - titleRc.X - window.scale(12);
        if (!chip.empty()) {
            const float chipW = static_cast<float>(window.scale(230));
            Gdiplus::RectF chipRc(titleRc.X + titleRc.Width - chipW, titleRc.Y + window.scale(4), chipW, titleRc.Height - window.scale(8));
            FillRound(g, chipRc, chipRc.Height / 2.f, Gdiplus::Color(255, 32, 32, 42));
            DrawLabel(g, window.fonts_->small.get(), chip, chipRc, chipColor, Gdiplus::StringAlignmentCenter);
            titleRc.Width -= chipW + window.scale(8);
        }
        const std::wstring playing = window.nowPlaying();
        DrawLabel(g, window.fonts_->title.get(), playing.empty() ? L"准备就绪" : playing, titleRc, playing.empty() ? kDim : kText, Gdiplus::StringAlignmentNear);

        const bool listHot = window.hot_ == MainWindow::Hot::List || window.playlistVisible_;
        FillRound(g, RF(window.lay_.listBtn), static_cast<float>(window.scale(8)), listHot ? kOn : kPanel);
        DrawLabel(g, window.fonts_->small.get(), L"列表", RF(window.lay_.listBtn), listHot ? kAccent : kText, Gdiplus::StringAlignmentCenter);
    }

    if (window.listShown() && !Empty(window.lay_.playlist)) {
        Gdiplus::SolidBrush panel(kPanel);
        g.FillRectangle(&panel, RF(window.lay_.playlist));
        Gdiplus::Pen line(kLine, 1.f);
        g.DrawLine(&line, static_cast<INT>(window.lay_.playlist.left), static_cast<INT>(window.lay_.playlist.top),
                   static_cast<INT>(window.lay_.playlist.left), static_cast<INT>(window.lay_.playlist.bottom));
        Gdiplus::RectF head(static_cast<float>(window.lay_.playlist.left + window.scale(16)), static_cast<float>(window.lay_.playlist.top),
                            static_cast<float>(window.lay_.playlist.right - window.lay_.playlist.left - window.scale(70)), static_cast<float>(window.scale(42)));
        DrawLabel(g, window.fonts_->bold.get(), L"播放列表", head, kText, Gdiplus::StringAlignmentNear);
        Gdiplus::RectF countRc(static_cast<float>(window.lay_.playlist.right - window.scale(64)), head.Y, static_cast<float>(window.scale(48)), head.Height);
        DrawLabel(g, window.fonts_->small.get(), std::to_wstring(window.playlist_.size()), countRc, kDim, Gdiplus::StringAlignmentFar);
        if (window.playlist_.empty()) {
            DrawLabel(g, window.fonts_->small.get(), L"列表是空的", RF(window.lay_.listBody), kDim, Gdiplus::StringAlignmentCenter);
        } else {
            const int rh = window.rowHeight();
            const int visible = window.visibleRows();
            for (int i = 0; i < visible; ++i) {
                const int index = window.scroll_ + i;
                const PlaylistItem* item = window.playlist_.item(index);
                if (item == nullptr) {
                    break;
                }
                RECT row{window.lay_.listBody.left + window.scale(8), window.lay_.listBody.top + i * rh, window.lay_.listBody.right - window.scale(6),
                         window.lay_.listBody.top + (i + 1) * rh - window.scale(4)};
                const bool current = index == window.playlist_.current();
                const bool selected = index == window.selected_ || index == window.hoverRow_;
                if (current || selected) {
                    FillRound(g, RF(row), static_cast<float>(window.scale(8)), current ? kOn : kHover);
                }
                if (current) {
                    Gdiplus::SolidBrush bar(kAccent);
                    g.FillRectangle(&bar, row.left, row.top + window.scale(8), window.scale(3), row.bottom - row.top - window.scale(16));
                }
                std::wstring name = item->title.empty() ? FileStemOf(item->path) : item->title;
                const bool fetching = index == window.downloadIndex_ && window.downloadGot_ >= 0;
                std::wstring mark;
                if (fetching) {
                    if (window.downloadTotal_ > 0) {
                        int percent = static_cast<int>(window.downloadGot_ * 100 / window.downloadTotal_);
                        if (percent > 100) {
                            percent = 100;
                        }
                        mark = std::to_wstring(percent) + L"%";
                        const float span = static_cast<float>(row.right - row.left - window.scale(20));
                        const float filled = span * static_cast<float>(percent) / 100.f;
                        const float barY = static_cast<float>(row.bottom - window.scale(6));
                        const float barX = static_cast<float>(row.left + window.scale(12));
                        Gdiplus::SolidBrush track(kTrack);
                        g.FillRectangle(&track, barX, barY, span, static_cast<float>(window.scale(3)));
                        if (filled > 0.f) {
                            Gdiplus::SolidBrush prog(kAccent);
                            g.FillRectangle(&prog, barX, barY, filled, static_cast<float>(window.scale(3)));
                        }
                    } else {
                        mark = std::to_wstring(window.downloadGot_ / 1024) + L" KB";
                    }
                }
                Gdiplus::RectF nameRc(static_cast<float>(row.left + window.scale(12)), static_cast<float>(row.top), static_cast<float>(row.right - row.left - window.scale(78)),
                                      static_cast<float>(row.bottom - row.top));
                DrawLabel(g, current ? window.fonts_->bold.get() : window.fonts_->ui.get(), name, nameRc, current ? kWhite : kText, Gdiplus::StringAlignmentNear);
                Gdiplus::RectF durRc(static_cast<float>(row.right - window.scale(64)), nameRc.Y, static_cast<float>(window.scale(56)), nameRc.Height);
                DrawLabel(g, window.fonts_->small.get(), fetching ? mark : (item->durationHns > 0 ? FormatMediaTime(item->durationHns) : L""), durRc, fetching ? kAccent : kDim,
                          Gdiplus::StringAlignmentFar);
            }
            const RECT thumb = window.thumbRect();
            if (!Empty(thumb)) {
                FillRound(g, RF(thumb), static_cast<float>(window.scale(3)), kDim);
            }
        }
    }

    if (window.chrome_ && !Empty(window.lay_.controls)) {
        Gdiplus::SolidBrush bar(kHeader);
        g.FillRectangle(&bar, RF(window.lay_.controls));
        Gdiplus::Pen line(kLine, 1.f);
        g.DrawLine(&line, static_cast<INT>(window.lay_.controls.left), static_cast<INT>(window.lay_.controls.top),
                   static_cast<INT>(window.lay_.controls.right), static_cast<INT>(window.lay_.controls.top));

        if (!Empty(window.lay_.fetch)) {
            const RECT& card = window.lay_.fetch;
            FillRound(g, RF(card), static_cast<float>(window.scale(8)), kPanel);
            std::wstring state = L"下载中";
            Gdiplus::Color stateColor = kAccent;
            float fetched = 0.f;
            if (window.downloadPhase_ == 2) {
                state = L"下载成功";
                stateColor = Gdiplus::Color(255, 126, 214, 158);
                fetched = 1.f;
            } else if (window.downloadPhase_ == 3) {
                state = L"下载失败";
                stateColor = kDanger;
                if (window.downloadTotal_ > 0) {
                    fetched = std::clamp(static_cast<float>(static_cast<double>(window.downloadGot_) / static_cast<double>(window.downloadTotal_)), 0.f, 1.f);
                }
            } else if (window.downloadTotal_ > 0) {
                int percent = static_cast<int>(window.downloadGot_ * 100 / window.downloadTotal_);
                if (percent > 100) {
                    percent = 100;
                }
                if (percent < 0) {
                    percent = 0;
                }
                state = std::to_wstring(percent) + L"%";
                fetched = static_cast<float>(percent) / 100.f;
            }
            const float stateW = static_cast<float>(window.scale(88));
            Gdiplus::RectF nameRc(static_cast<float>(card.left + window.scale(12)), static_cast<float>(card.top + window.scale(4)),
                                  static_cast<float>(card.right - card.left) - stateW - window.scale(20), static_cast<float>(window.scale(18)));
            DrawLabel(g, window.fonts_->small.get(), window.downloadName_.empty() ? L"FTP 下载" : window.downloadName_, nameRc, kText, Gdiplus::StringAlignmentNear);
            Gdiplus::RectF stateRc(static_cast<float>(card.right) - stateW - window.scale(8), nameRc.Y, stateW, nameRc.Height);
            DrawLabel(g, window.fonts_->small.get(), state, stateRc, stateColor, Gdiplus::StringAlignmentFar);
            Gdiplus::RectF noteRc(nameRc.X, nameRc.Y + nameRc.Height, nameRc.Width + stateW, static_cast<float>(window.scale(16)));
            DrawLabel(g, window.fonts_->small.get(), window.downloadNote_, noteRc, window.downloadPhase_ == 3 ? kDanger : kDim, Gdiplus::StringAlignmentNear);
            const float barH = static_cast<float>(window.scale(4));
            Gdiplus::RectF track(nameRc.X, static_cast<float>(card.bottom) - barH - window.scale(6), static_cast<float>(card.right - card.left) - window.scale(24), barH);
            FillRound(g, track, barH / 2.f, kTrack);
            if (fetched > 0.f) {
                Gdiplus::RectF filled = track;
                filled.Width = std::max(barH, track.Width * fetched);
                FillRound(g, filled, barH / 2.f, window.downloadPhase_ == 3 ? kDanger : (window.downloadPhase_ == 2 ? stateColor : kAccent));
            }
        }

        const RECT& seek = window.lay_.seek;
        const float midY = (seek.top + seek.bottom) / 2.f;
        const float trackH = static_cast<float>(window.scale(5));
        Gdiplus::RectF track(static_cast<float>(seek.left), midY - trackH / 2.f, static_cast<float>(seek.right - seek.left), trackH);
        FillRound(g, track, trackH / 2.f, kTrack);
        Gdiplus::RectF played = track;
        played.Width = std::max(trackH, track.Width * ratio);
        FillRound(g, played, trackH / 2.f, kAccent);
        const float knob = static_cast<float>(window.scale(7));
        Gdiplus::SolidBrush knobBrush(kWhite);
        g.FillEllipse(&knobBrush, track.X + track.Width * ratio - knob, midY - knob, knob * 2.f, knob * 2.f);

        auto buttonColor = [&window](MainWindow::Hot hot, const Gdiplus::Color& normal) {
            if (window.pressed_ == hot) {
                return kAccentDeep;
            }
            if (window.hot_ == hot) {
                return kHover;
            }
            return normal;
        };
        FillRound(g, RF(window.lay_.prev), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Prev, kPanel));
        FillRound(g, RF(window.lay_.next), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Next, kPanel));
        const float pr = (window.lay_.play.right - window.lay_.play.left) / 2.f;
        Gdiplus::SolidBrush playBrush(window.hot_ == MainWindow::Hot::Play ? kAccent : kAccentDeep);
        g.FillEllipse(&playBrush, static_cast<float>(window.lay_.play.left), static_cast<float>(window.lay_.play.top), pr * 2.f, pr * 2.f);
        const bool playing = window.player_ && window.player_->state() == PlayerState::Playing;
        DrawPlayGlyph(g, window.lay_.play, playing);
        {
            const float cx = (window.lay_.prev.left + window.lay_.prev.right) / 2.f;
            const float cy = (window.lay_.prev.top + window.lay_.prev.bottom) / 2.f;
            DrawTriangle(g, cx + window.scale(2), cy, static_cast<float>(window.scale(7)), true, kText);
            Gdiplus::SolidBrush brush(kText);
            g.FillRectangle(&brush, cx - window.scale(8), cy - window.scale(6), static_cast<float>(window.scale(2)), static_cast<float>(window.scale(12)));
        }
        {
            const float cx = (window.lay_.next.left + window.lay_.next.right) / 2.f;
            const float cy = (window.lay_.next.top + window.lay_.next.bottom) / 2.f;
            DrawTriangle(g, cx - window.scale(2), cy, static_cast<float>(window.scale(7)), false, kText);
            Gdiplus::SolidBrush brush(kText);
            g.FillRectangle(&brush, cx + window.scale(6), cy - window.scale(6), static_cast<float>(window.scale(2)), static_cast<float>(window.scale(12)));
        }
        const std::wstring clock = FormatMediaTime(position) + L" / " + (duration > 0 ? FormatMediaTime(duration) : std::wstring(L"--:--"));
        DrawLabel(g, window.fonts_->time.get(), clock, RF(window.lay_.time), kText, Gdiplus::StringAlignmentNear);

        FillRound(g, RF(window.lay_.mute), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Mute, kPanel));
        DrawSpeaker(g, window.lay_.mute, window.muted_);
        {
            const RECT& vol = window.lay_.volume;
            const float y = (vol.top + vol.bottom) / 2.f;
            const float h = static_cast<float>(window.scale(4));
            Gdiplus::RectF all(static_cast<float>(vol.left), y - h / 2.f, static_cast<float>(vol.right - vol.left), h);
            FillRound(g, all, h / 2.f, kTrack);
            Gdiplus::RectF level = all;
            level.Width = std::max(h, all.Width * (window.muted_ ? 0.f : window.volume_));
            FillRound(g, level, h / 2.f, window.muted_ ? kDim : kAccent);
        }
        FillRound(g, RF(window.lay_.speed), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Speed, kPanel));
        DrawLabel(g, window.fonts_->small.get(), FormatRate(window.rate_), RF(window.lay_.speed), kText, Gdiplus::StringAlignmentCenter);
        FillRound(g, RF(window.lay_.zoom), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Zoom, window.frameZoom_.active() ? kOn : kPanel));
        std::wstring zoomText = L"放大";
        if (window.frameZoom_.active()) {
            wchar_t zoomBuf[16]{};
            swprintf_s(zoomBuf, L"%.1f×", window.frameZoom_.zoom);
            zoomText = zoomBuf;
        }
        DrawLabel(g, window.fonts_->small.get(), zoomText, RF(window.lay_.zoom), window.frameZoom_.active() ? kAccent : kText, Gdiplus::StringAlignmentCenter);
        FillRound(g, RF(window.lay_.loupe), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Loupe, window.loupeOn_ ? kOn : kPanel));
        std::wstring loupeText = L"放大镜";
        if (window.loupeOn_) {
            wchar_t loupeBuf[16]{};
            swprintf_s(loupeBuf, L"%.0f×镜", window.loupeZoom_);
            loupeText = loupeBuf;
        }
        DrawLabel(g, window.fonts_->small.get(), loupeText, RF(window.lay_.loupe), window.loupeOn_ ? kAccent : kText, Gdiplus::StringAlignmentCenter);
        FillRound(g, RF(window.lay_.loop), static_cast<float>(window.scale(8)), buttonColor(MainWindow::Hot::Loop, window.repeat_ == RepeatMode::Off ? kPanel : kOn));
        DrawLabel(g, window.fonts_->small.get(), LoopLabel(window.repeat_), RF(window.lay_.loop), window.repeat_ == RepeatMode::Off ? kText : kAccent,
                  Gdiplus::StringAlignmentCenter);
    }
}

void MainWindow::onTimer() {
    pollCursor();
    updateLoupe();
    const bool playing = player_ && player_->state() == PlayerState::Playing;
    if (fullscreen_ && playing && !seeking_ && !volumeDrag_ && pressed_ == Hot::None) {
        if (chrome_ && lastActivity_ != 0 && GetTickCount() - lastActivity_ > 2200) {
            chrome_ = false;
            hot_ = Hot::None;
            layout();
        }
    } else if (fullscreen_ && !chrome_ && !playing) {
        chrome_ = true;
        layout();
    }
    if (!statusError_ && !status_.empty() && GetTickCount() > statusUntil_) {
        status_.clear();
    }
    if (downloadPhase_ >= 2 && downloadUntil_ != 0 && GetTickCount() > downloadUntil_) {
        hideDownloadBar();
    }
    if (cursorHidden()) {
        SetCursor(nullptr);
    }
    updateSubtitleOverlay();
    invalidate();
}

void MainWindow::onDrop(HDROP drop) {
    const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    std::vector<std::wstring> files;
    files.reserve(count);
    for (UINT i = 0; i < count; ++i) {
        const UINT length = DragQueryFileW(drop, i, nullptr, 0);
        std::wstring path(length, L'\0');
        DragQueryFileW(drop, i, path.data(), length + 1);
        files.push_back(std::move(path));
    }
    DragFinish(drop);
    openPaths(files, false);
}

void MainWindow::onNotice(const PlayerNotice& notice) {
    if (notice.ended) {
        PostMessageW(hwnd_, WM_PLAY_ENDED, 0, 0);
    }
    if (notice.state == PlayerState::Playing || notice.state == PlayerState::Opening || notice.state == PlayerState::Stopped ||
        notice.state == PlayerState::Closed || notice.state == PlayerState::Error) {
        resetVideoZoom();
    }
    if (!notice.error.empty()) {
        setStatus(notice.error, true);
    } else if (notice.state == PlayerState::Playing) {
        status_.clear();
        statusError_ = false;
    } else if (notice.state == PlayerState::Paused && notice.hasVideo) {
        setStatus(L"已暂停，滚轮或「放大」可以放大这一帧", false, 3500);
    } else if (notice.state == PlayerState::Opening) {
        setStatus(L"正在打开…", false, 15000);
    }
    if (PlaylistItem* item = playlist_.item(playlist_.current())) {
        if (player_ && player_->duration() > 0) {
            item->durationHns = player_->duration();
        }
    }
    if (video_ != nullptr) {
        ShowWindow(video_, player_ && player_->hasVideo() ? SW_SHOW : SW_HIDE);
    }
    hookVideoChildren();
    layout();
    if (notice.hasVideo && notice.state == PlayerState::Playing) {
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
    } else {
        SetThreadExecutionState(ES_CONTINUOUS);
    }
    updateTitle();
    invalidate();
}

void MainWindow::onEnded() {
    if (!player_ || player_->state() != PlayerState::Ended) {
        return;
    }
    if (repeat_ == RepeatMode::One) {
        player_->seek(0);
        return;
    }
    if (!playlist_.next(repeat_)) {
        setStatus(L"播放结束", false, 3000);
        updateTitle();
        invalidate();
        return;
    }
    playIndex(playlist_.current(), true);
}

void MainWindow::onVideoClick() {
    const DWORD now = GetTickCount();
    if (lastVideoClick_ != 0 && now - lastVideoClick_ < GetDoubleClickTime()) {
        lastVideoClick_ = 0;
        toggleFullscreen();
    } else {
        lastVideoClick_ = now;
    }
}

bool MainWindow::canPauseZoom() const {
    if (!player_ || !player_->hasVideo()) {
        return false;
    }
    const PlayerState state = player_->state();
    return state == PlayerState::Paused || state == PlayerState::Ended;
}

void MainWindow::resetVideoZoom() {
    const bool was = frameZoom_.active();
    frameZoom_ = {};
    videoPanning_ = false;
    videoPanMoved_ = false;
    videoPanHwnd_ = nullptr;
    if (player_) {
        player_->setVideoCrop(0.f, 0.f, 1.f, 1.f);
    }
    if (was) {
        invalidate();
    }
}

void MainWindow::applyVideoZoom(const FrameZoom& next) {
    frameZoom_ = Normalized(next);
    if (player_) {
        player_->setVideoCrop(frameZoom_.left, frameZoom_.top, frameZoom_.left + frameZoom_.width(), frameZoom_.top + frameZoom_.height());
    }
    if (frameZoom_.active()) {
        wchar_t text[64]{};
        swprintf_s(text, L"已放大 %.1f×，拖动查看，播放后恢复", frameZoom_.zoom);
        setStatus(text, false, 8000);
    } else {
        setStatus(L"已恢复原始画面", false, 1500);
    }
    invalidate();
}

void MainWindow::zoomAtClient(POINT client, int steps) {
    if (steps == 0 || !canPauseZoom()) {
        return;
    }
    const float px = static_cast<float>(client.x - lay_.video.left);
    const float py = static_cast<float>(client.y - lay_.video.top);
    const float boxW = static_cast<float>(lay_.video.right - lay_.video.left);
    const float boxH = static_cast<float>(lay_.video.bottom - lay_.video.top);
    int nativeW = 0;
    int nativeH = 0;
    player_->nativeVideoSize(nativeW, nativeH);
    float nx = 0.f;
    float ny = 0.f;
    if (!PictureCursor(boxW, boxH, static_cast<float>(nativeW), static_cast<float>(nativeH), px, py, nx, ny)) {
        return;
    }
    const float factor = std::pow(1.25f, static_cast<float>(steps));
    applyVideoZoom(ZoomAt(frameZoom_, frameZoom_.zoom * factor, nx, ny));
}

void MainWindow::panVideoPixels(int dx, int dy) {
    if ((dx == 0 && dy == 0) || !canPauseZoom() || !frameZoom_.active()) {
        return;
    }
    int nativeW = 0;
    int nativeH = 0;
    player_->nativeVideoSize(nativeW, nativeH);
    const float boxW = static_cast<float>(lay_.video.right - lay_.video.left);
    const float boxH = static_cast<float>(lay_.video.bottom - lay_.video.top);
    const PictureFit fit = FitContain(boxW, boxH, static_cast<float>(nativeW), static_cast<float>(nativeH));
    if (fit.w <= 1.f || fit.h <= 1.f) {
        return;
    }
    const float du = -static_cast<float>(dx) / fit.w * frameZoom_.width();
    const float dv = -static_cast<float>(dy) / fit.h * frameZoom_.height();
    applyVideoZoom(PanBy(frameZoom_, du, dv));
}

void MainWindow::stepVideoZoom() {
    if (!canPauseZoom()) {
        setStatus(L"先暂停，再放大这一帧", false, 2500);
        return;
    }
    float target = 2.f;
    if (frameZoom_.zoom >= 7.f) {
        target = 1.f;
    } else if (frameZoom_.zoom >= 3.5f) {
        target = 8.f;
    } else if (frameZoom_.zoom >= 1.5f) {
        target = 4.f;
    }
    applyVideoZoom(ZoomAt(frameZoom_, target, 0.5f, 0.5f));
}

void MainWindow::onVideoWheel(WPARAM wp, LPARAM lp) {
    POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd_, &point);
    if (!PtInRect(&lay_.video, point)) {
        return;
    }
    const int steps = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
    if (steps == 0) {
        return;
    }
    if (loupeOn_ && player_ && player_->hasVideo()) {
        setLoupeZoom(NextLoupeZoom(loupeZoom_, steps > 0 ? 1 : -1));
        return;
    }
    zoomAtClient(point, steps);
}

void MainWindow::toggleLoupe() {
    if (!loupeOn_ && (!player_ || !player_->hasVideo())) {
        setStatus(L"先打开一段视频，再使用放大镜", false, 2500);
        return;
    }
    loupeOn_ = !loupeOn_;
    if (!loupeOn_) {
        hideLoupe();
        setStatus(L"已关闭放大镜", false, 1500);
    } else {
        ensureLoupe();
        wchar_t text[64]{};
        swprintf_s(text, L"放大镜 %.0f×，在画面上移动，滚轮改倍数", loupeZoom_);
        setStatus(text, false, 4000);
        updateLoupe();
    }
    invalidate();
}

void MainWindow::setLoupeZoom(float zoom) {
    const float next = NextLoupeZoom(zoom, 0);
    if (std::fabs(next - loupeZoom_) < 0.01f && loupeMag_ == nullptr) {
        loupeZoom_ = next;
        return;
    }
    loupeZoom_ = next;
    if (loupeMag_ != nullptr) {
        MAGTRANSFORM transform{};
        transform.v[0][0] = loupeZoom_;
        transform.v[1][1] = loupeZoom_;
        transform.v[2][2] = 1.f;
        MagSetWindowTransform(loupeMag_, &transform);
    }
    wchar_t text[48]{};
    swprintf_s(text, L"放大镜 %.0f×", loupeZoom_);
    setStatus(text, false, 1500);
    invalidate();
    updateLoupe();
}

void MainWindow::hideLoupe() {
    if (loupeHost_ != nullptr) {
        ShowWindow(loupeHost_, SW_HIDE);
    }
}

void MainWindow::ensureLoupe() {
    if (loupeHost_ != nullptr || hwnd_ == nullptr) {
        return;
    }
    if (!loupeReady_) {
        if (!MagInitialize()) {
            setStatus(L"系统放大镜不可用", true);
            loupeOn_ = false;
            return;
        }
        loupeReady_ = true;
    }
    loupeSize_ = std::max(120, scale(168));
    loupeHost_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                 L"LuminaLoupeHost", L"", WS_POPUP, 0, 0, loupeSize_, loupeSize_, hwnd_, nullptr, instance_, nullptr);
    if (loupeHost_ == nullptr) {
        setStatus(L"无法创建放大镜", true);
        loupeOn_ = false;
        return;
    }
    SetLayeredWindowAttributes(loupeHost_, 0, 255, LWA_ALPHA);
    const int inset = std::max(3, scale(4));
    loupeMag_ = CreateWindowW(WC_MAGNIFIER, L"", WS_CHILD | WS_VISIBLE, inset, inset, loupeSize_ - inset * 2, loupeSize_ - inset * 2,
                              loupeHost_, nullptr, instance_, nullptr);
    if (loupeMag_ == nullptr) {
        DestroyWindow(loupeHost_);
        loupeHost_ = nullptr;
        setStatus(L"无法创建放大镜", true);
        loupeOn_ = false;
        return;
    }
    HRGN region = CreateEllipticRgn(0, 0, loupeSize_, loupeSize_);
    SetWindowRgn(loupeHost_, region, TRUE);
    MAGTRANSFORM transform{};
    transform.v[0][0] = loupeZoom_;
    transform.v[1][1] = loupeZoom_;
    transform.v[2][2] = 1.f;
    MagSetWindowTransform(loupeMag_, &transform);
    MagSetWindowFilterList(loupeMag_, MW_FILTERMODE_EXCLUDE, 1, &loupeHost_);
}

void MainWindow::updateLoupe() {
    if (!loupeOn_ || hwnd_ == nullptr) {
        return;
    }
    if (!player_ || !player_->hasVideo()) {
        hideLoupe();
        return;
    }
    ensureLoupe();
    if (loupeHost_ == nullptr || loupeMag_ == nullptr) {
        return;
    }
    POINT screen{};
    if (!GetCursorPos(&screen)) {
        return;
    }
    POINT client = screen;
    ScreenToClient(hwnd_, &client);
    const float px = static_cast<float>(client.x - lay_.video.left);
    const float py = static_cast<float>(client.y - lay_.video.top);
    const float boxW = static_cast<float>(lay_.video.right - lay_.video.left);
    const float boxH = static_cast<float>(lay_.video.bottom - lay_.video.top);
    int nativeW = 0;
    int nativeH = 0;
    player_->nativeVideoSize(nativeW, nativeH);
    float nx = 0.f;
    float ny = 0.f;
    if (!PtInRect(&lay_.video, client) ||
        !PictureCursor(boxW, boxH, static_cast<float>(nativeW), static_cast<float>(nativeH), px, py, nx, ny)) {
        hideLoupe();
        return;
    }
    const int size = std::max(120, scale(168));
    if (size != loupeSize_) {
        loupeSize_ = size;
        const int inset = std::max(3, scale(4));
        SetWindowPos(loupeMag_, nullptr, inset, inset, size - inset * 2, size - inset * 2, SWP_NOZORDER | SWP_NOACTIVATE);
        HRGN region = CreateEllipticRgn(0, 0, size, size);
        SetWindowRgn(loupeHost_, region, TRUE);
    }
    const int source = std::max(8, static_cast<int>(size / loupeZoom_));
    RECT sourceRect{screen.x - source / 2, screen.y - source / 2, 0, 0};
    sourceRect.right = sourceRect.left + source;
    sourceRect.bottom = sourceRect.top + source;
    SetWindowPos(loupeHost_, HWND_TOPMOST, screen.x - size / 2, screen.y - size / 2, size, size,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    MagSetWindowSource(loupeMag_, sourceRect);
}

bool MainWindow::beginVideoPan(HWND hwnd, LPARAM lp) {
    if (!canPauseZoom() || !frameZoom_.active()) {
        return false;
    }
    videoPanning_ = true;
    videoPanMoved_ = false;
    videoPanHwnd_ = hwnd;
    videoPanLast_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    SetCapture(hwnd);
    return true;
}

bool MainWindow::moveVideoPan(HWND hwnd, LPARAM lp) {
    if (!videoPanning_ || hwnd != videoPanHwnd_) {
        return false;
    }
    const int x = GET_X_LPARAM(lp);
    const int y = GET_Y_LPARAM(lp);
    const int dx = x - videoPanLast_.x;
    const int dy = y - videoPanLast_.y;
    videoPanLast_ = {x, y};
    if (std::abs(dx) + std::abs(dy) > 2) {
        videoPanMoved_ = true;
    }
    panVideoPixels(dx, dy);
    return true;
}

bool MainWindow::endVideoPan(HWND hwnd) {
    if (!videoPanning_ || hwnd != videoPanHwnd_) {
        return false;
    }
    videoPanning_ = false;
    videoPanHwnd_ = nullptr;
    ReleaseCapture();
    if (!videoPanMoved_) {
        onVideoClick();
    }
    return true;
}

void MainWindow::hookVideoChildren() {
    if (video_ == nullptr) {
        return;
    }
    EnumChildWindows(video_, HookVideoChild, reinterpret_cast<LPARAM>(this));
}

void MainWindow::layout() {
    if (hwnd_ == nullptr) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = std::max(0L, client.right);
    const int height = std::max(0L, client.bottom);
    const bool list = listShown();
    const int header = chrome_ ? scale(64) : 0;
    const int fetchH = chrome_ && downloadPhase_ != 0 ? scale(64) : 0;
    const int controls = chrome_ ? scale(96) + fetchH : 0;
    const int listW = list ? scale(300) : 0;
    lay_.header = {0, 0, width, header};
    lay_.controls = {0, height - controls, width, height};
    lay_.playlist = {width - listW, header, width, height - controls};
    lay_.video = {0, header, width - listW, std::max(header, height - controls)};

    const int pad = scale(18);
    if (header > 0) {
        const int box = scale(32);
        const int top = scale(16);
        lay_.logo = {pad, top, pad + box, top + box};
        lay_.listBtn = {width - pad - scale(72), top, width - pad, top + box};
        lay_.title = {lay_.logo.right + scale(12), top, lay_.listBtn.left - scale(12), top + box};
    } else {
        lay_.logo = lay_.title = lay_.listBtn = {};
    }
    if (controls > 0) {
        if (fetchH > 0) {
            lay_.fetch = {pad, lay_.controls.top + scale(8), width - pad, lay_.controls.top + scale(8) + scale(52)};
        } else {
            lay_.fetch = {};
        }
        const int seekTop = lay_.controls.top + fetchH + scale(12);
        lay_.seek = {pad, seekTop, width - pad, seekTop + scale(18)};
        const int y = lay_.controls.top + scale(40);
        const int small = scale(36);
        const int big = scale(48);
        int x = pad;
        lay_.prev = {x, y + scale(6), x + small, y + scale(6) + small};
        x = lay_.prev.right + scale(8);
        lay_.play = {x, y, x + big, y + big};
        x = lay_.play.right + scale(8);
        lay_.next = {x, y + scale(6), x + small, y + scale(6) + small};
        x = lay_.next.right + scale(14);
        lay_.time = {x, y, x + scale(160), y + big};
        int right = width - pad;
        const int loopW = scale(72);
        const int speedW = scale(64);
        const int volW = scale(120);
        lay_.loop = {right - loopW, y + scale(6), right, y + scale(6) + small};
        right = lay_.loop.left - scale(8);
        lay_.speed = {right - speedW, y + scale(6), right, y + scale(6) + small};
        right = lay_.speed.left - scale(8);
        const int zoomW = scale(56);
        lay_.zoom = {right - zoomW, y + scale(6), right, y + scale(6) + small};
        right = lay_.zoom.left - scale(8);
        const int loupeW = scale(72);
        lay_.loupe = {right - loupeW, y + scale(6), right, y + scale(6) + small};
        right = lay_.loupe.left - scale(8);
        lay_.volume = {right - volW, y + scale(10), right, y + scale(10) + small - scale(8)};
        right = lay_.volume.left - scale(6);
        lay_.mute = {right - small, y + scale(6), right, y + scale(6) + small};
    } else {
        lay_.fetch = lay_.seek = lay_.prev = lay_.play = lay_.next = lay_.time = {};
        lay_.mute = lay_.volume = lay_.speed = lay_.loop = lay_.zoom = lay_.loupe = {};
    }
    if (list) {
        lay_.listBody = {lay_.playlist.left, lay_.playlist.top + scale(42), lay_.playlist.right - scale(12), lay_.playlist.bottom};
        lay_.scroll = {lay_.playlist.right - scale(12), lay_.listBody.top, lay_.playlist.right, lay_.listBody.bottom};
    } else {
        lay_.listBody = lay_.scroll = {};
    }
    clampScroll();
    if (video_ != nullptr) {
        const int videoWidth = std::max(0, static_cast<int>(lay_.video.right - lay_.video.left));
        const int videoHeight = std::max(0, static_cast<int>(lay_.video.bottom - lay_.video.top));
        MoveWindow(video_, lay_.video.left, lay_.video.top, videoWidth, videoHeight, TRUE);
    }
    if (player_) {
        player_->updateVideoLayout();
    }
}

void MainWindow::rebuildFonts() {
    fonts_ = std::make_unique<UiFonts>();
    const float ui = static_cast<float>(scale(15));
    const float small = static_cast<float>(scale(12));
    const float title = static_cast<float>(scale(16));
    const float time = static_cast<float>(scale(14));
    const float hero = static_cast<float>(scale(26));
    fonts_->ui = MakeFont(L"Microsoft YaHei UI", ui, Gdiplus::FontStyleRegular);
    fonts_->bold = MakeFont(L"Microsoft YaHei UI", ui, Gdiplus::FontStyleBold);
    fonts_->small = MakeFont(L"Microsoft YaHei UI", small, Gdiplus::FontStyleRegular);
    fonts_->title = MakeFont(L"Microsoft YaHei UI", title, Gdiplus::FontStyleBold);
    fonts_->time = MakeFont(L"Consolas", time, Gdiplus::FontStyleRegular);
    fonts_->hero = MakeFont(L"Microsoft YaHei UI", hero, Gdiplus::FontStyleRegular);
}

void MainWindow::invalidate() {
    if (hwnd_ != nullptr) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

int MainWindow::scale(int px) const {
    return MulDiv(px, static_cast<int>(dpi_), 96);
}

bool MainWindow::listShown() const {
    return playlistVisible_ && !fullscreen_ && chrome_;
}

bool MainWindow::cursorHidden() const {
    return fullscreen_ && !chrome_;
}

int MainWindow::rowHeight() const {
    return std::max(28, scale(44));
}

int MainWindow::visibleRows() const {
    const int height = lay_.listBody.bottom - lay_.listBody.top;
    return std::max(1, height / rowHeight());
}

void MainWindow::clampScroll() {
    const int maxScroll = std::max(0, playlist_.size() - visibleRows());
    scroll_ = std::clamp(scroll_, 0, maxScroll);
}

void MainWindow::ensureVisible(int index) {
    if (index < 0) {
        return;
    }
    const int visible = visibleRows();
    if (index < scroll_) {
        scroll_ = index;
    } else if (index >= scroll_ + visible) {
        scroll_ = index - visible + 1;
    }
    clampScroll();
}

RECT MainWindow::thumbRect() const {
    RECT none{};
    const int count = playlist_.size();
    const int visible = visibleRows();
    if (!listShown() || count <= visible) {
        return none;
    }
    const int track = lay_.scroll.bottom - lay_.scroll.top;
    if (track <= 0) {
        return none;
    }
    const int thumb = std::max(scale(28), track * visible / std::max(1, count));
    const int maxScroll = std::max(1, count - visible);
    const int travel = std::max(1, track - thumb);
    const int y = lay_.scroll.top + travel * scroll_ / maxScroll;
    return {lay_.scroll.left + scale(3), y, lay_.scroll.right - scale(3), y + thumb};
}

MainWindow::Hot MainWindow::hitTest(POINT point, int* row) const {
    if (row != nullptr) {
        *row = -1;
    }
    if (!chrome_) {
        return Hot::None;
    }
    if (listShown() && PtInRect(&lay_.scroll, point)) {
        return Hot::Scroll;
    }
    if (listShown() && PtInRect(&lay_.listBody, point)) {
        const int index = scroll_ + (point.y - lay_.listBody.top) / rowHeight();
        if (index >= 0 && index < playlist_.size()) {
            if (row != nullptr) {
                *row = index;
            }
            return Hot::Row;
        }
    }
    if (PtInRect(&lay_.play, point)) return Hot::Play;
    if (PtInRect(&lay_.prev, point)) return Hot::Prev;
    if (PtInRect(&lay_.next, point)) return Hot::Next;
    if (PtInRect(&lay_.seek, point)) return Hot::Seek;
    if (PtInRect(&lay_.mute, point)) return Hot::Mute;
    if (PtInRect(&lay_.volume, point)) return Hot::Volume;
    if (PtInRect(&lay_.speed, point)) return Hot::Speed;
    if (PtInRect(&lay_.zoom, point)) return Hot::Zoom;
    if (PtInRect(&lay_.loupe, point)) return Hot::Loupe;
    if (PtInRect(&lay_.loop, point)) return Hot::Loop;
    if (PtInRect(&lay_.listBtn, point)) return Hot::List;
    return Hot::None;
}

namespace {

struct DialogBytes {
    std::vector<unsigned char> bytes;

    void align() {
        while (bytes.size() % 4 != 0) {
            bytes.push_back(0);
        }
    }
    void push16(WORD value) {
        bytes.push_back(static_cast<unsigned char>(value & 0xFF));
        bytes.push_back(static_cast<unsigned char>((value >> 8) & 0xFF));
    }
    void push32(DWORD value) {
        push16(LOWORD(value));
        push16(HIWORD(value));
    }
    void pushText(const wchar_t* text) {
        while (*text != L'\0') {
            push16(static_cast<WORD>(*text));
            ++text;
        }
        push16(0);
    }
    void item(DWORD style, short x, short y, short cx, short cy, WORD id, WORD klass, const wchar_t* title) {
        align();
        push32(style);
        push32(0);
        push16(static_cast<WORD>(x));
        push16(static_cast<WORD>(y));
        push16(static_cast<WORD>(cx));
        push16(static_cast<WORD>(cy));
        push16(id);
        push16(0xFFFF);
        push16(klass);
        pushText(title);
        push16(0);
    }
};

struct UrlPromptState {
    std::wstring text;
    int action = 0;
    std::vector<std::wstring> history;
};

INT_PTR CALLBACK UrlPromptProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<UrlPromptState*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        state = reinterpret_cast<UrlPromptState*>(lp);
        SendDlgItemMessageW(hwnd, 1002, CB_LIMITTEXT, 2000, 0);
        for (const std::wstring& item : state->history) {
            SendDlgItemMessageW(hwnd, 1002, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        }
        if (!state->history.empty()) {
            SetDlgItemTextW(hwnd, 1002, state->history.front().c_str());
        }
        SetFocus(GetDlgItem(hwnd, 1002));
        return FALSE;
    }
    if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == 1001 || LOWORD(wp) == IDCANCEL)) {
        if (LOWORD(wp) == IDCANCEL) {
            EndDialog(hwnd, 0);
            return TRUE;
        }
        wchar_t buffer[2048];
        GetDlgItemTextW(hwnd, 1002, buffer, 2048);
        if (buffer[0] == L'\0') {
            MessageBeep(MB_ICONWARNING);
            return TRUE;
        }
        if (state != nullptr) {
            state->text = buffer;
            state->action = LOWORD(wp) == IDOK ? 1 : 2;
        }
        EndDialog(hwnd, 1);
        return TRUE;
    }
    return FALSE;
}

}  // namespace

std::vector<std::wstring> MainWindow::urlHistory() const {
    std::vector<std::wstring> items;
    auto pushUnique = [&items](const std::wstring& url) {
        if (url.empty() || !IsRemoteAddress(url)) {
            return;
        }
        for (const std::wstring& item : items) {
            if (_wcsicmp(item.c_str(), url.c_str()) == 0) {
                return;
            }
        }
        if (items.size() < 12) {
            items.push_back(url);
        }
    };
    const std::wstring packed = settings_.getString(L"url.history", L"");
    std::wstring current;
    for (wchar_t ch : packed) {
        if (ch == L'\x1f') {
            pushUnique(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    pushUnique(current);
    for (int i = 0; i < playlist_.size(); ++i) {
        pushUnique(playlist_.at(i).path);
    }
    return items;
}

void MainWindow::rememberRemote(const std::wstring& text) {
    const RemoteAddress remote = ParseRemote(text);
    if (remote.kind == RemoteKind::None) {
        return;
    }
    std::vector<std::wstring> items;
    items.push_back(remote.raw);
    for (const std::wstring& item : urlHistory()) {
        if (_wcsicmp(item.c_str(), remote.raw.c_str()) != 0) {
            items.push_back(item);
        }
        if (items.size() >= 12) {
            break;
        }
    }
    std::wstring packed;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i != 0) {
            packed.push_back(L'\x1f');
        }
        packed += items[i];
    }
    settings_.setString(L"url.history", packed);
}

void MainWindow::promptRemote() {
    DialogBytes dialog;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER | DS_SETFONT;
    dialog.push32(style);
    dialog.push32(0);
    dialog.push16(5);
    dialog.push16(0);
    dialog.push16(0);
    dialog.push16(320);
    dialog.push16(96);
    dialog.push16(0);
    dialog.push16(0);
    dialog.pushText(L"打开网址");
    dialog.push16(9);
    dialog.pushText(L"Segoe UI");
    dialog.item(WS_CHILD | WS_VISIBLE | SS_LEFT, 8, 8, 304, 24, 1000, 0x0082,
                L"http、https、rtsp 直接播放。ftp 先下载到临时目录再播放。");
    dialog.item(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL, 8, 34, 304, 90, 1002, 0x0085, L"");
    dialog.item(WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 8, 62, 88, 16, IDOK, 0x0080, L"打开并播放");
    dialog.item(WS_CHILD | WS_VISIBLE | WS_TABSTOP, 104, 62, 72, 16, 1001, 0x0080, L"加入列表");
    dialog.item(WS_CHILD | WS_VISIBLE | WS_TABSTOP, 232, 62, 72, 16, IDCANCEL, 0x0080, L"取消");
    UrlPromptState state;
    state.history = urlHistory();
    DialogBoxIndirectParamW(instance_, reinterpret_cast<LPCDLGTEMPLATEW>(dialog.bytes.data()), hwnd_, UrlPromptProc,
                            reinterpret_cast<LPARAM>(&state));
    if (state.action != 0) {
        openRemote(state.text, state.action == 1);
    }
}

void MainWindow::openRemote(const std::wstring& text, bool replace) {
    const RemoteAddress remote = ParseRemote(text);
    if (remote.kind == RemoteKind::None) {
        setStatus(L"只支持 http、https、rtsp 和 ftp 地址", true);
        return;
    }
    if (remote.kind == RemoteKind::Ftp && (remote.path.empty() || remote.path == "/")) {
        setStatus(L"FTP 地址需要包含文件路径", true);
        return;
    }
    rememberRemote(remote.raw);
    if (replace) {
        ++remoteToken_;
        stopRemote();
        if (player_) {
            player_->close();
        }
        playlist_.clear();
        selected_ = -1;
        scroll_ = 0;
    }
    const bool wasPlaying = player_ && player_->state() == PlayerState::Playing;
    PlaylistItem item;
    item.path = remote.raw;
    item.title = remote.name;
    item.tagsLoaded = true;
    const int index = playlist_.add(std::move(item));
    if (replace || !wasPlaying) {
        playIndex(index, true);
    } else {
        setStatus(L"已加入列表", false, 2500);
        saveState();
        invalidate();
    }
}

void MainWindow::stopRemote() {
    remoteCancel_.trip();
    if (remoteThread_.joinable()) {
        remoteThread_.join();
    }
}

void MainWindow::showDownloadBar(const std::wstring& name) {
    const bool opened = downloadPhase_ == 0;
    downloadPhase_ = 1;
    downloadName_ = name.empty() ? L"FTP 下载" : name;
    downloadNote_ = L"正在连接…";
    downloadUntil_ = 0;
    downloadGot_ = 0;
    downloadTotal_ = -1;
    if (opened) {
        layout();
    }
    invalidate();
}

void MainWindow::hideDownloadBar() {
    if (downloadPhase_ == 0) {
        return;
    }
    downloadPhase_ = 0;
    downloadUntil_ = 0;
    downloadIndex_ = -1;
    downloadGot_ = -1;
    layout();
    invalidate();
}

void MainWindow::startFtp(int index, bool autoPlay) {
    const PlaylistItem* item = playlist_.item(index);
    if (item == nullptr) {
        return;
    }
    const RemoteAddress address = ParseRemote(item->path);
    const int token = remoteToken_;
    remoteCancel_.reset();
    downloadIndex_ = index;
    const std::wstring name = item->title.empty() ? address.name : item->title;
    showDownloadBar(name);
    setStatus(L"正在从 FTP 下载…", false, 600000);
    remoteThread_ = std::thread([this, address, token, index, autoPlay]() {
        FtpRequest request;
        request.address = address;
        request.destination = RemoteCachePath(address);
        request.cancel = &remoteCancel_;
        request.progress = [this, token, index](std::int64_t got, std::int64_t total) {
            std::wstring status = L"正在下载 ";
            status += std::to_wstring(got / 1024) + L" KB";
            if (total > 0) {
                status += L" / " + std::to_wstring(total / 1024) + L" KB";
            }
            std::lock_guard<std::mutex> lock(remoteMu_);
            if (!remoteAlive_.load()) {
                return;
            }
            remoteUpdate_ = {};
            remoteUpdate_.token = token;
            remoteUpdate_.index = index;
            remoteUpdate_.got = got;
            remoteUpdate_.total = total;
            remoteUpdate_.status = status;
            PostMessageW(hwnd_, WM_REMOTE, 0, 0);
        };
        const FtpResult result = DownloadFtp(request);
        std::lock_guard<std::mutex> lock(remoteMu_);
        if (!remoteAlive_.load()) {
            return;
        }
        remoteUpdate_ = {};
        remoteUpdate_.token = token;
        remoteUpdate_.index = index;
        remoteUpdate_.done = true;
        remoteUpdate_.ok = result.ok;
        remoteUpdate_.canceled = result.canceled;
        remoteUpdate_.autoPlay = autoPlay;
        remoteUpdate_.local = result.path.wstring();
        remoteUpdate_.status = result.error.empty() ? L"下载完成" : result.error;
        PostMessageW(hwnd_, WM_REMOTE, 0, 0);
    });
}

void MainWindow::onRemote() {
    RemoteUpdate update;
    {
        std::lock_guard<std::mutex> lock(remoteMu_);
        update = remoteUpdate_;
    }
    if (update.token != remoteToken_) {
        return;
    }
    if (!update.done) {
        downloadIndex_ = update.index;
        downloadGot_ = update.got;
        downloadTotal_ = update.total;
        downloadPhase_ = 1;
        if (update.total > 0) {
            downloadNote_ = DownloadAmount(update.got) + L" / " + DownloadAmount(update.total);
        } else {
            downloadNote_ = L"已下载 " + DownloadAmount(update.got);
        }
        setStatus(update.status, false, 600000);
        return;
    }
    downloadIndex_ = -1;
    if (update.canceled) {
        hideDownloadBar();
        return;
    }
    if (!update.ok) {
        const bool opened = downloadPhase_ == 0;
        downloadPhase_ = 3;
        downloadNote_ = update.status.empty() ? L"FTP 下载失败" : update.status;
        downloadUntil_ = GetTickCount() + 8000;
        if (opened) {
            layout();
        }
        setStatus(downloadNote_, true);
        return;
    }
    {
        const bool opened = downloadPhase_ == 0;
        downloadPhase_ = 2;
        downloadNote_ = L"文件已保存，正在打开";
        downloadUntil_ = GetTickCount() + 5000;
        if (downloadTotal_ > 0) {
            downloadGot_ = downloadTotal_;
        }
        if (opened) {
            layout();
        }
    }
    if (playlist_.item(update.index) == nullptr || playlist_.current() != update.index) {
        downloadNote_ = L"下载成功";
        setStatus(L"下载成功", false, 5000);
        invalidate();
        return;
    }
    setStatus(L"下载成功，正在打开…", false, 5000);
    if (!player_->open(update.local, update.autoPlay)) {
        downloadPhase_ = 3;
        downloadNote_ = player_->error().empty() ? L"无法打开下载的文件" : player_->error();
        downloadUntil_ = GetTickCount() + 8000;
        setStatus(downloadNote_, true);
    }
    invalidate();
}

void MainWindow::openPaths(const std::vector<std::wstring>& paths, bool replace) {
    if (paths.empty()) {
        return;
    }
    if (replace) {
        ++remoteToken_;
        stopRemote();
        if (player_) {
            player_->close();
        }
        playlist_.clear();
        selected_ = -1;
        scroll_ = 0;
    }
    const bool wasPlaying = player_ && player_->state() == PlayerState::Playing;
    const int firstNew = playlist_.size();
    int added = 0;
    bool truncated = false;
    for (const std::wstring& path : paths) {
        if (IsRemoteAddress(path)) {
            const RemoteAddress remote = ParseRemote(path);
            PlaylistItem item;
            item.path = remote.raw;
            item.title = remote.name;
            item.tagsLoaded = true;
            playlist_.add(std::move(item));
            rememberRemote(remote.raw);
            ++added;
            continue;
        }
        std::error_code ec;
        if (std::filesystem::is_directory(std::filesystem::path(path), ec)) {
            bool hit = false;
            const auto files = ListMediaInFolder(path, 2000, &hit);
            truncated = truncated || hit;
            for (const std::wstring& file : files) {
                addItem(file, false);
                ++added;
            }
            continue;
        }
        if (!std::filesystem::exists(std::filesystem::path(path), ec)) {
            setStatus(L"找不到文件：" + FileNameOf(path), true);
            continue;
        }
        if (IsPlaylistFile(path)) {
            Playlist loaded;
            if (!loaded.loadM3u(path)) {
                setStatus(L"无法读取播放列表", true);
                continue;
            }
            for (int i = 0; i < loaded.size(); ++i) {
                playlist_.add(loaded.at(i));
                ++added;
            }
            continue;
        }
        addItem(path, true);
        ++added;
    }
    if (truncated) {
        setStatus(L"文件夹里的媒体很多，只加入了前 2000 个", false, 5000);
    }
    if (added <= 0) {
        if (status_.empty()) {
            setStatus(L"没有找到可播放的文件", true);
        }
        updateTitle();
        saveState();
        invalidate();
        return;
    }
    if (replace || !wasPlaying) {
        playIndex(std::min(firstNew, playlist_.size() - 1), true);
    } else {
        setStatus(L"已加入 " + std::to_wstring(added) + L" 个文件", false, 2500);
        saveState();
        invalidate();
    }
}

int MainWindow::addItem(const std::wstring& path, bool withTags) {
    PlaylistItem item;
    item.path = path;
    item.title = FileStemOf(path);
    if (withTags) {
        const MediaTags tags = ReadMediaTags(path);
        if (!tags.title.empty()) {
            item.title = tags.title;
        }
        item.artist = tags.artist;
        item.durationHns = tags.durationHns;
        item.tagsLoaded = true;
    }
    return playlist_.add(std::move(item));
}

void MainWindow::ensureTags(int index) {
    PlaylistItem* item = playlist_.item(index);
    if (item == nullptr || item->tagsLoaded) {
        return;
    }
    const MediaTags tags = ReadMediaTags(item->path);
    const std::wstring stem = FileStemOf(item->path);
    if (!tags.title.empty() && tags.title != stem) {
        item->title = tags.title;
    } else if (item->title.empty()) {
        item->title = stem;
    }
    if (!tags.artist.empty()) {
        item->artist = tags.artist;
    }
    if (item->durationHns <= 0) {
        item->durationHns = tags.durationHns;
    }
    item->tagsLoaded = true;
}

void MainWindow::clearSubtitles() {
    subtitles_ = {};
    subtitleShown_.clear();
    if (subtitleHwnd_ != nullptr) {
        ShowWindow(subtitleHwnd_, SW_HIDE);
    }
}

void MainWindow::loadSubtitleFile(const std::wstring& path, bool announce) {
    SubtitleFile file;
    std::wstring error;
    if (!LoadSubtitles(path, &file, &error)) {
        setStatus(error.empty() ? L"无法读取字幕" : error, true);
        return;
    }
    subtitles_ = std::move(file);
    subtitlesOn_ = true;
    subtitleShown_.clear();
    updateSubtitleOverlay();
    if (announce) {
        setStatus(L"已加载 " + std::to_wstring(subtitles_.cues.size()) + L" 条字幕", false, 2500);
    }
}

void MainWindow::attachSidecar(const std::wstring& mediaPath) {
    const std::wstring path = FindSidecarSubtitle(mediaPath);
    if (!path.empty()) {
        loadSubtitleFile(path, true);
    }
}

void MainWindow::updateSubtitleOverlay() {
    if (subtitleHwnd_ == nullptr) {
        return;
    }
    std::wstring text;
    if (subtitlesOn_ && player_ != nullptr && !subtitles_.cues.empty()) {
        text = subtitles_.textAt(player_->position() / 10000);
    }
    RECT video = lay_.video;
    POINT origin{video.left, video.top};
    if (hwnd_ != nullptr) {
        ClientToScreen(hwnd_, &origin);
    }
    const int box = video.right - video.left;
    if (text.empty() || box <= 0 || video.bottom <= video.top) {
        if (!subtitleShown_.empty()) {
            subtitleShown_.clear();
            ShowWindow(subtitleHwnd_, SW_HIDE);
        }
        return;
    }
    if (text == subtitleShown_ && origin.x == subtitleOrigin_.x && origin.y == subtitleOrigin_.y && box == subtitleWidth_) {
        return;
    }
    const int maxWidth = std::max(scale(40), box - scale(48));
    Gdiplus::Font font(L"Microsoft YaHei UI", static_cast<Gdiplus::REAL>(scale(20)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::StringFormat format;
    format.SetAlignment(Gdiplus::StringAlignmentCenter);
    format.SetLineAlignment(Gdiplus::StringAlignmentNear);
    Gdiplus::RectF measure(0, 0, static_cast<Gdiplus::REAL>(maxWidth), 4000);
    Gdiplus::RectF bounds;
    HDC screen = GetDC(nullptr);
    {
        Gdiplus::Graphics measureGraphics(screen);
        measureGraphics.MeasureString(text.c_str(), -1, &font, measure, &format, &bounds);
    }
    const int bmpW = std::max(1, static_cast<int>(std::ceil(bounds.Width)) + scale(8));
    const int bmpH = std::max(1, static_cast<int>(std::ceil(bounds.Height)) + scale(8));
    Gdiplus::Bitmap bitmap(bmpW, bmpH, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics canvas(&bitmap);
        canvas.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        canvas.Clear(Gdiplus::Color(0, 0, 0, 0));
        Gdiplus::SolidBrush shadow(Gdiplus::Color(220, 0, 0, 0));
        Gdiplus::SolidBrush fill(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::RectF layout(static_cast<Gdiplus::REAL>(scale(2)), static_cast<Gdiplus::REAL>(scale(2)), static_cast<Gdiplus::REAL>(maxWidth),
                              static_cast<Gdiplus::REAL>(bmpH));
        const int shifts[8][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
        for (const auto& shift : shifts) {
            Gdiplus::RectF moved = layout;
            moved.Offset(static_cast<Gdiplus::REAL>(shift[0]), static_cast<Gdiplus::REAL>(shift[1]));
            canvas.DrawString(text.c_str(), -1, &font, moved, &format, &shadow);
        }
        canvas.DrawString(text.c_str(), -1, &font, layout, &format, &fill);
    }
    Gdiplus::Rect lockRect(0, 0, bmpW, bmpH);
    Gdiplus::BitmapData locked{};
    if (bitmap.LockBits(&lockRect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &locked) != Gdiplus::Ok || locked.Scan0 == nullptr) {
        ReleaseDC(nullptr, screen);
        return;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = bmpW;
    info.bmiHeader.biHeight = -bmpH;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib == nullptr || bits == nullptr) {
        bitmap.UnlockBits(&locked);
        ReleaseDC(nullptr, screen);
        if (dib != nullptr) {
            DeleteObject(dib);
        }
        return;
    }
    const auto* src = static_cast<const unsigned char*>(locked.Scan0);
    auto* dst = static_cast<unsigned char*>(bits);
    const int stride = locked.Stride;
    for (int y = 0; y < bmpH; ++y) {
        const unsigned char* row = stride >= 0 ? src + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride)
                                                : src + static_cast<std::size_t>(bmpH - 1 - y) * static_cast<std::size_t>(-stride);
        unsigned char* out = dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(bmpW) * 4;
        std::memcpy(out, row, static_cast<std::size_t>(bmpW) * 4);
    }
    bitmap.UnlockBits(&locked);
    HDC memory = CreateCompatibleDC(screen);
    HGDIOBJ previous = SelectObject(memory, dib);
    POINT destination{origin.x + (box - bmpW) / 2, origin.y + (video.bottom - video.top) - bmpH - scale(28)};
    SIZE size{bmpW, bmpH};
    POINT source{0, 0};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(subtitleHwnd_, screen, &destination, &size, memory, &source, 0, &blend, ULW_ALPHA);
    SelectObject(memory, previous);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    if (subtitleBitmap_ != nullptr) {
        DeleteObject(subtitleBitmap_);
    }
    subtitleBitmap_ = dib;
    subtitleShown_ = text;
    subtitleOrigin_ = origin;
    subtitleWidth_ = box;
    ShowWindow(subtitleHwnd_, SW_SHOWNOACTIVATE);
}

void MainWindow::playIndex(int index, bool autoPlay) {
    if (!player_ || playlist_.item(index) == nullptr) {
        return;
    }
    resetVideoZoom();
    ++remoteToken_;
    stopRemote();
    hideDownloadBar();
    clearSubtitles();
    ensureTags(index);
    playlist_.setCurrent(index);
    selected_ = index;
    ensureVisible(index);
    updateTitle();
    if (IsFtpAddress(playlist_.at(index).path)) {
        startFtp(index, autoPlay);
        saveState();
        invalidate();
        return;
    }
    setStatus(L"正在打开…", false, 15000);
    if (!player_->open(playlist_.at(index).path, autoPlay)) {
        setStatus(player_->error().empty() ? L"无法打开文件" : player_->error(), true);
    } else if (!IsRemoteAddress(playlist_.at(index).path)) {
        attachSidecar(playlist_.at(index).path);
    }
    saveState();
    invalidate();
}

void MainWindow::removeAt(int index) {
    if (playlist_.item(index) == nullptr) {
        return;
    }
    const bool current = index == playlist_.current();
    const bool wasPlaying = player_ && player_->state() == PlayerState::Playing;
    playlist_.remove(index);
    if (playlist_.empty()) {
        selected_ = -1;
        if (player_) {
            player_->close();
        }
    } else if (current) {
        selected_ = playlist_.current();
        if (wasPlaying) {
            playIndex(selected_, true);
            return;
        }
        if (player_) {
            player_->close();
        }
    } else if (selected_ >= playlist_.size()) {
        selected_ = playlist_.size() - 1;
    }
    updateTitle();
    saveState();
    invalidate();
}

void MainWindow::seekBy(std::int64_t delta) {
    if (!player_ || player_->path().empty()) {
        return;
    }
    std::int64_t pos = player_->position() + delta;
    if (pos < 0) {
        pos = 0;
    }
    const std::int64_t duration = player_->duration();
    if (duration > 0 && pos > duration) {
        pos = duration;
    }
    player_->seek(pos);
}

void MainWindow::changeVolume(float delta) {
    if (muted_ && delta > 0.f) {
        muted_ = false;
    }
    volume_ = std::clamp(volume_ + delta, 0.f, 1.f);
    applyVolume();
    wchar_t buffer[32];
    swprintf_s(buffer, L"音量 %d%%", static_cast<int>(std::lround(volume_ * 100.0)));
    setStatus(buffer, false, 1000);
    saveState();
}

void MainWindow::applyVolume() {
    if (!player_) {
        return;
    }
    player_->setVolume(volume_);
    player_->setMuted(muted_);
}

void MainWindow::cycleSpeed(int direction) {
    int index = NearestSpeed(rate_);
    index = (index + direction) % 6;
    if (index < 0) {
        index += 6;
    }
    setSpeed(kSpeeds[index]);
}

void MainWindow::setSpeed(float rate) {
    const float previous = rate_;
    rate_ = rate;
    if (player_ && !player_->setRate(rate_)) {
        rate_ = previous;
        player_->setRate(rate_);
        setStatus(player_->error().empty() ? L"无法设置播放速度" : player_->error(), true);
        return;
    }
    setStatus(FormatRate(rate_), false, 1200);
    saveState();
    invalidate();
}

void MainWindow::cycleRepeat() {
    if (repeat_ == RepeatMode::Off) {
        setRepeat(RepeatMode::One);
    } else if (repeat_ == RepeatMode::One) {
        setRepeat(RepeatMode::All);
    } else {
        setRepeat(RepeatMode::Off);
    }
}

void MainWindow::setRepeat(RepeatMode mode) {
    repeat_ = mode;
    const wchar_t* text = mode == RepeatMode::One ? L"单曲循环" : mode == RepeatMode::All ? L"列表循环" : L"顺序播放";
    setStatus(text, false, 1200);
    saveState();
    invalidate();
}

void MainWindow::toggleFullscreen() {
    if (fullscreen_) {
        exitFullscreen();
    } else {
        enterFullscreen();
    }
}

void MainWindow::enterFullscreen() {
    if (fullscreen_ || hwnd_ == nullptr) {
        return;
    }
    saveState();
    restored_.length = sizeof(restored_);
    GetWindowPlacement(hwnd_, &restored_);
    savedStyle_ = GetWindowLongW(hwnd_, GWL_STYLE);
    savedExStyle_ = GetWindowLongW(hwnd_, GWL_EXSTYLE);
    savedMenu_ = GetMenu(hwnd_);
    SetMenu(hwnd_, nullptr);
    HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    SetWindowLongW(hwnd_, GWL_STYLE, (savedStyle_ & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_VISIBLE);
    SetWindowPos(hwnd_, HWND_TOP, info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right - info.rcMonitor.left,
                 info.rcMonitor.bottom - info.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    fullscreen_ = true;
    chrome_ = true;
    lastActivity_ = GetTickCount();
    layout();
    invalidate();
}

void MainWindow::exitFullscreen() {
    if (!fullscreen_ || hwnd_ == nullptr) {
        return;
    }
    fullscreen_ = false;
    chrome_ = true;
    SetWindowLongW(hwnd_, GWL_STYLE, savedStyle_);
    SetWindowLongW(hwnd_, GWL_EXSTYLE, savedExStyle_);
    if (savedMenu_ != nullptr) {
        SetMenu(hwnd_, savedMenu_);
    }
    SetWindowPlacement(hwnd_, &restored_);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    layout();
    invalidate();
}

void MainWindow::togglePlaylist() {
    playlistVisible_ = !playlistVisible_;
    saveState();
    layout();
    invalidate();
}

void MainWindow::playTestTone() {
    const auto path = std::filesystem::temp_directory_path() / L"Lumina-tone.wav";
    if (!WriteToneWav(path.wstring(), 4)) {
        setStatus(L"无法生成测试音频", true);
        return;
    }
    const int index = addItem(path.wstring(), false);
    PlaylistItem* item = playlist_.item(index);
    if (item != nullptr) {
        item->title = L"测试音";
        item->artist = L"Lumina";
        item->tagsLoaded = true;
    }
    playIndex(index, true);
}

void MainWindow::showShortcuts() {
    MessageBoxW(hwnd_,
                L"空格            播放 / 暂停\n"
                L"P / N           上一项 / 下一项\n"
                L"← / →          后退 / 前进 5 秒\n"
                L"Shift+← / →    后退 / 前进 30 秒\n"
                L"↑ / ↓          音量\n"
                L"滚轮            暂停时在画面上放大，否则调节音量\n"
                L"放大后拖动      查看画面其他位置\n"
                L"放大镜          只放大光标下的一块，滚轮改倍数\n"
                L"M               静音\n"
                L"F 或 Alt+Enter  全屏\n"
                L"Esc             退出全屏\n"
                L"Ctrl+O          打开文件\n"
                L"Ctrl+U          打开网址\n"
                L"Ctrl+Shift+O    添加到播放列表\n"
                L"Ctrl+D          打开文件夹\n"
                L"Ctrl+L          显示或隐藏播放列表\n"
                L"Ctrl+↑ / ↓      选择列表项\n"
                L"Enter           播放选中项\n"
                L"Delete          移除选中项\n"
                L"双击画面        全屏\n"
                L"视图里的放大    暂停后按 2×、4×、8× 放大\n"
                L"Ctrl+Q          退出",
                L"快捷键", MB_OK | MB_ICONINFORMATION);
}

void MainWindow::showAbout() {
    const std::wstring text = std::wstring(kAppName) + L" " + kVersion +
                              L"\n\n本地音视频播放器，使用 Windows Media Foundation 解码和渲染。\n\n"
                              L"支持系统已安装解码器的常见格式，例如 MP4、WMV、AVI、MP3、WAV、AAC、M4A、WMA。\n"
                              L"MKV、FLAC 等格式是否可播，取决于系统里是否有对应解码器。\n\n设置与日志：\n" +
                              AppDataDir();
    MessageBoxW(hwnd_, text.c_str(), L"关于 Lumina", MB_OK | MB_ICONINFORMATION);
}

void MainWindow::setStatus(const std::wstring& text, bool error, DWORD durationMs) {
    status_ = text;
    statusError_ = error;
    statusUntil_ = error ? 0xFFFFFFFFu : GetTickCount() + durationMs;
    invalidate();
}

void MainWindow::saveState() {
    if (hwnd_ != nullptr && !fullscreen_) {
        WINDOWPLACEMENT place{};
        place.length = sizeof(place);
        if (GetWindowPlacement(hwnd_, &place)) {
            settings_.setInt(L"window.x", place.rcNormalPosition.left);
            settings_.setInt(L"window.y", place.rcNormalPosition.top);
            settings_.setInt(L"window.w", place.rcNormalPosition.right - place.rcNormalPosition.left);
            settings_.setInt(L"window.h", place.rcNormalPosition.bottom - place.rcNormalPosition.top);
            settings_.setBool(L"window.max", place.showCmd == SW_SHOWMAXIMIZED);
        }
    }
    settings_.setDouble(L"volume", volume_);
    settings_.setBool(L"muted", muted_);
    settings_.setBool(L"playlist", playlistVisible_);
    settings_.setInt(L"repeat", static_cast<int>(repeat_));
    settings_.setDouble(L"rate", rate_);
    settings_.setInt(L"playlist.index", playlist_.current());
    settings_.save(settingsPath_);
    playlist_.saveM3u(playlistPath_);
}

void MainWindow::updateTitle() {
    if (hwnd_ == nullptr) {
        return;
    }
    const std::wstring name = nowPlaying();
    const std::wstring title = name.empty() ? std::wstring(kAppName) : name + L" - " + kAppName;
    SetWindowTextW(hwnd_, title.c_str());
}

std::wstring MainWindow::nowPlaying() const {
    const PlaylistItem* item = playlist_.currentItem();
    if (item == nullptr) {
        return {};
    }
    if (!item->artist.empty()) {
        return item->artist + L" — " + item->title;
    }
    if (!item->title.empty()) {
        return item->title;
    }
    return FileNameOf(item->path);
}

void MainWindow::reveal(const std::wstring& path) {
    if (IsRemoteAddress(path)) {
        setStatus(L"这是网络地址，没有本地文件夹", true);
        return;
    }
    const std::wstring args = L"/select,\"" + path + L"\"";
    ShellExecuteW(hwnd_, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

void MainWindow::pollCursor() {
    POINT point{};
    if (!GetCursorPos(&point)) {
        return;
    }
    if (point.x == lastCursor_.x && point.y == lastCursor_.y) {
        return;
    }
    lastCursor_ = point;
    lastActivity_ = GetTickCount();
    if (fullscreen_ && !chrome_) {
        chrome_ = true;
        layout();
    }
    POINT client = point;
    ScreenToClient(hwnd_, &client);
    int row = -1;
    if (!seeking_ && !volumeDrag_ && !scrollDrag_) {
        hot_ = hitTest(client, &row);
        hoverRow_ = row;
    }
}
