#pragma once

#include "Win.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

enum class PlayerState {
    Closed,
    Opening,
    Stopped,
    Playing,
    Paused,
    Ended,
    Error
};

struct PlayerNotice {
    PlayerState state = PlayerState::Closed;
    bool hasVideo = false;
    bool ended = false;
    std::wstring error;
};

// 界面线程上的播放器。媒体会话在界面线程创建，事件在后台线程取出后投递回来。
class Player {
public:
    using Listener = std::function<void(const PlayerNotice&)>;

    explicit Player(HWND owner);
    ~Player();

    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    void setListener(Listener listener);
    void setVideoWindow(HWND video);

    bool open(const std::wstring& path, bool autoPlay);
    void play();
    void pause();
    void toggle();
    void stop();
    void close();
    void seek(std::int64_t hundredNanoseconds);
    void setVolume(float volume);
    void setMuted(bool muted);
    bool setRate(float rate);
    void updateVideoLayout();
    void setVideoCrop(float left, float top, float right, float bottom);
    bool nativeVideoSize(int& width, int& height) const;

    // 释放 WM_PLAYER_NOTE 的 lParam。
    void pumpNote(void* note);

    PlayerState state() const;
    std::int64_t position();
    std::int64_t duration() const;
    bool hasVideo() const;
    float volume() const;
    bool muted() const;
    float rate() const;
    const std::wstring& path() const;
    const std::wstring& error() const;
    bool busy() const;

    static bool startup();
    static void shutdownPlatform();

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};
