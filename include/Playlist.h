#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct PlaylistItem {
    std::wstring path;
    std::wstring title;
    std::wstring artist;
    std::int64_t durationHns = 0;
    bool tagsLoaded = false;
};

enum class RepeatMode {
    Off = 0,
    One = 1,
    All = 2
};

class Playlist {
public:
    int add(PlaylistItem item);
    void remove(int index);
    void clear();

    int size() const;
    bool empty() const;
    PlaylistItem& at(int index);
    const PlaylistItem& at(int index) const;
    PlaylistItem* item(int index);
    const PlaylistItem* item(int index) const;

    int current() const;
    void setCurrent(int index);
    const PlaylistItem* currentItem() const;

    // 按循环模式移动当前项。无法继续时返回 false，当前项保持不变。
    bool next(RepeatMode mode);
    bool previous(RepeatMode mode);

    bool loadM3u(const std::wstring& path);
    bool saveM3u(const std::wstring& path) const;

private:
    std::vector<PlaylistItem> items_;
    int current_ = -1;
};
