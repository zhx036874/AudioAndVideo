#pragma once

#include "FrameZoom.h"
#include "Player.h"
#include "Playlist.h"
#include "RemoteMedia.h"
#include "Subtitles.h"
#include "Settings.h"
#include "Win.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Gdiplus {
class Graphics;
}

class MainWindow {
public:
    MainWindow(HINSTANCE instance, int showCommand, std::vector<std::wstring> initialFiles);
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool create();
    int run();

private:
    enum class Hot {
        None,
        Prev,
        Play,
        Next,
        Seek,
        Mute,
        Volume,
        Speed,
        Loop,
        Zoom,
        Loupe,
        List,
        Row,
        Scroll
    };

    struct Layout {
        RECT header{};
        RECT logo{};
        RECT title{};
        RECT listBtn{};
        RECT video{};
        RECT playlist{};
        RECT listBody{};
        RECT scroll{};
        RECT controls{};
        RECT fetch{};
        RECT seek{};
        RECT prev{};
        RECT play{};
        RECT next{};
        RECT time{};
        RECT mute{};
        RECT volume{};
        RECT speed{};
        RECT loop{};
        RECT zoom{};
        RECT loupe{};
    };

    struct UiFonts;

    friend void PaintUi(MainWindow& window, Gdiplus::Graphics& graphics);

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK VideoProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK VideoChildProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data);
    static BOOL CALLBACK HookVideoChild(HWND child, LPARAM lp);

    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    void onCreate();
    void onCommand(UINT id);
    void onPaint(HDC hdc);
    void onTimer();
    void onDrop(HDROP drop);
    void onNotice(const PlayerNotice& notice);
    void onEnded();
    void onVideoClick();

    void startup();
    void createMenu();
    void createAccel();
    void updateMenu(HMENU menu);
    void layout();
    void rebuildFonts();
    void invalidate();
    int scale(int px) const;
    bool listShown() const;
    bool cursorHidden() const;
    int rowHeight() const;
    int visibleRows() const;
    void clampScroll();
    void ensureVisible(int index);
    RECT thumbRect() const;
    Hot hitTest(POINT point, int* row) const;

    void openPaths(const std::vector<std::wstring>& paths, bool replace);
    void promptRemote();
    void openRemote(const std::wstring& text, bool replace);
    void rememberRemote(const std::wstring& text);
    std::vector<std::wstring> urlHistory() const;
    void stopRemote();
    void startFtp(int index, bool autoPlay);
    void showDownloadBar(const std::wstring& name);
    void hideDownloadBar();
    void clearSubtitles();
    void loadSubtitleFile(const std::wstring& path, bool announce);
    void attachSidecar(const std::wstring& mediaPath);
    void updateSubtitleOverlay();
    void onRemote();
    int addItem(const std::wstring& path, bool withTags);
    void ensureTags(int index);
    void playIndex(int index, bool autoPlay);
    void removeAt(int index);
    void seekBy(std::int64_t delta);
    void changeVolume(float delta);
    void applyVolume();
    void cycleSpeed(int direction);
    void setSpeed(float rate);
    void cycleRepeat();
    void setRepeat(RepeatMode mode);
    void toggleFullscreen();
    bool canPauseZoom() const;
    void resetVideoZoom();
    void applyVideoZoom(const FrameZoom& next);
    void zoomAtClient(POINT client, int steps);
    void panVideoPixels(int dx, int dy);
    void stepVideoZoom();
    void onVideoWheel(WPARAM wp, LPARAM lp);
    bool beginVideoPan(HWND hwnd, LPARAM lp);
    bool moveVideoPan(HWND hwnd, LPARAM lp);
    bool endVideoPan(HWND hwnd);
    void hookVideoChildren();
    void toggleLoupe();
    void setLoupeZoom(float zoom);
    void updateLoupe();
    void hideLoupe();
    void ensureLoupe();
    void enterFullscreen();
    void exitFullscreen();
    void togglePlaylist();
    void playTestTone();
    void showShortcuts();
    void showAbout();
    void setStatus(const std::wstring& text, bool error, DWORD durationMs = 4000);
    void saveState();
    void updateTitle();
    std::wstring nowPlaying() const;
    void reveal(const std::wstring& path);
    void pollCursor();

    HINSTANCE instance_;
    int showCommand_;
    std::vector<std::wstring> initial_;
    HWND hwnd_ = nullptr;
    HWND video_ = nullptr;
    HACCEL accel_ = nullptr;
    std::unique_ptr<Player> player_;
    Playlist playlist_;
    Settings settings_;
    std::wstring settingsPath_;
    std::wstring playlistPath_;

    bool playlistVisible_ = true;
    bool fullscreen_ = false;
    FrameZoom frameZoom_{};
    bool videoPanning_ = false;
    bool videoPanMoved_ = false;
    HWND videoPanHwnd_ = nullptr;
    POINT videoPanLast_{};
    bool loupeOn_ = false;
    bool loupeReady_ = false;
    float loupeZoom_ = 3.f;
    int loupeSize_ = 0;
    HWND loupeHost_ = nullptr;
    HWND loupeMag_ = nullptr;
    bool chrome_ = true;
    RepeatMode repeat_ = RepeatMode::Off;
    float volume_ = 0.8f;
    bool muted_ = false;
    float rate_ = 1.f;
    int selected_ = -1;
    int scroll_ = 0;
    int hoverRow_ = -1;
    Hot hot_ = Hot::None;
    Hot pressed_ = Hot::None;
    bool seeking_ = false;
    bool volumeDrag_ = false;
    bool scrollDrag_ = false;
    int scrollAnchorY_ = 0;
    int scrollAnchor_ = 0;
    std::int64_t seekPreview_ = 0;
    DWORD lastActivity_ = 0;
    DWORD lastVideoClick_ = 0;
    POINT lastCursor_{};
    std::wstring status_;
    bool statusError_ = false;
    int downloadIndex_ = -1;
    std::int64_t downloadGot_ = -1;
    std::int64_t downloadTotal_ = -1;
    SubtitleFile subtitles_;
    bool subtitlesOn_ = true;
    std::wstring subtitleShown_;
    POINT subtitleOrigin_{};
    int subtitleWidth_ = 0;
    HWND subtitleHwnd_ = nullptr;
    HBITMAP subtitleBitmap_ = nullptr;
    int downloadPhase_ = 0;
    std::wstring downloadName_;
    std::wstring downloadNote_;
    DWORD downloadUntil_ = 0;
    DWORD statusUntil_ = 0;
    UINT dpi_ = 96;
    Layout lay_{};
    std::unique_ptr<UiFonts> fonts_;
    WINDOWPLACEMENT restored_{};
    LONG savedStyle_ = 0;
    LONG savedExStyle_ = 0;
    HMENU savedMenu_ = nullptr;
    int contextRow_ = -1;

    struct RemoteUpdate {
        int token = 0;
        int index = -1;
        bool done = false;
        bool ok = false;
        bool canceled = false;
        bool autoPlay = true;
        std::wstring status;
        std::wstring local;
        std::int64_t got = 0;
        std::int64_t total = -1;
    };

    FtpCancel remoteCancel_;
    std::thread remoteThread_;
    std::mutex remoteMu_;
    RemoteUpdate remoteUpdate_;
    std::atomic<bool> remoteAlive_{true};
    int remoteToken_ = 0;
};
