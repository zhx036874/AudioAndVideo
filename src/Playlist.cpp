#include "Playlist.h"

#include "RemoteMedia.h"
#include "Util.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

std::wstring StripLine(std::wstring line) {
    if (!line.empty() && line.back() == L'\r') {
        line.pop_back();
    }
    return line;
}

std::wstring CleanTitle(std::wstring title) {
    for (wchar_t& ch : title) {
        if (ch == L'\r' || ch == L'\n') {
            ch = L' ';
        }
    }
    return title;
}

}  // namespace

int Playlist::add(PlaylistItem item) {
    items_.push_back(std::move(item));
    return static_cast<int>(items_.size()) - 1;
}

void Playlist::remove(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) {
        return;
    }
    items_.erase(items_.begin() + index);
    if (items_.empty()) {
        current_ = -1;
        return;
    }
    if (current_ > index) {
        --current_;
    } else if (current_ == index && current_ >= static_cast<int>(items_.size())) {
        current_ = static_cast<int>(items_.size()) - 1;
    }
}

void Playlist::clear() {
    items_.clear();
    current_ = -1;
}

int Playlist::size() const {
    return static_cast<int>(items_.size());
}

bool Playlist::empty() const {
    return items_.empty();
}

PlaylistItem& Playlist::at(int index) {
    return items_.at(static_cast<std::size_t>(index));
}

const PlaylistItem& Playlist::at(int index) const {
    return items_.at(static_cast<std::size_t>(index));
}

PlaylistItem* Playlist::item(int index) {
    if (index < 0 || index >= size()) {
        return nullptr;
    }
    return &items_[static_cast<std::size_t>(index)];
}

const PlaylistItem* Playlist::item(int index) const {
    if (index < 0 || index >= size()) {
        return nullptr;
    }
    return &items_[static_cast<std::size_t>(index)];
}

int Playlist::current() const {
    return current_;
}

void Playlist::setCurrent(int index) {
    if (index < -1 || index >= size()) {
        current_ = -1;
        return;
    }
    current_ = index;
}

const PlaylistItem* Playlist::currentItem() const {
    return item(current_);
}

bool Playlist::next(RepeatMode mode) {
    if (items_.empty()) {
        return false;
    }
    if (current_ < 0) {
        current_ = 0;
        return true;
    }
    if (mode == RepeatMode::One) {
        return true;
    }
    if (current_ + 1 < size()) {
        ++current_;
        return true;
    }
    if (mode == RepeatMode::All) {
        current_ = 0;
        return true;
    }
    return false;
}

bool Playlist::previous(RepeatMode mode) {
    if (items_.empty()) {
        return false;
    }
    if (current_ <= 0) {
        if (mode == RepeatMode::All && size() > 0) {
            current_ = size() - 1;
            return true;
        }
        current_ = 0;
        return true;
    }
    --current_;
    return true;
}

bool Playlist::loadM3u(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) {
        return false;
    }
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    }
    const std::wstring text = Utf8ToWide(bytes);
    std::wstringstream stream(text);
    std::wstring line;
    std::wstring pendingTitle;
    bool haveTitle = false;
    std::vector<PlaylistItem> loaded;
    const std::filesystem::path base = std::filesystem::path(path).parent_path();
    while (std::getline(stream, line)) {
        line = StripLine(std::move(line));
        if (line.empty()) {
            continue;
        }
        if (line.rfind(L"#EXTINF:", 0) == 0) {
            const auto comma = line.find(L',');
            pendingTitle = comma == std::wstring::npos ? L"" : line.substr(comma + 1);
            haveTitle = true;
            continue;
        }
        if (line[0] == L'#') {
            continue;
        }
        PlaylistItem item;
        if (IsRemoteAddress(line)) {
            const RemoteAddress remote = ParseRemote(line);
            item.path = remote.raw;
            item.title = haveTitle && !pendingTitle.empty() ? CleanTitle(pendingTitle) : remote.name;
            item.tagsLoaded = true;
            haveTitle = false;
            pendingTitle.clear();
            loaded.push_back(std::move(item));
            continue;
        }
        std::filesystem::path file(line);
        if (file.is_relative()) {
            file = base / file;
        }
        item.path = file.wstring();
        item.title = haveTitle && !pendingTitle.empty() ? CleanTitle(pendingTitle) : FileStemOf(item.path);
        haveTitle = false;
        pendingTitle.clear();
        loaded.push_back(std::move(item));
    }
    items_ = std::move(loaded);
    current_ = items_.empty() ? -1 : 0;
    return true;
}

bool Playlist::saveM3u(const std::wstring& path) const {
    std::string out = "\xEF\xBB\xBF#EXTM3U\n";
    for (const PlaylistItem& item : items_) {
        const int seconds = item.durationHns > 0 ? static_cast<int>(item.durationHns / 10000000) : -1;
        std::wstring title = item.artist.empty() ? item.title : item.artist + L" - " + item.title;
        title = CleanTitle(std::move(title));
        out += "#EXTINF:" + std::to_string(seconds) + "," + WideToUtf8(title) + "\n";
        out += WideToUtf8(item.path) + "\n";
    }
    std::ofstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) {
        return false;
    }
    file.write(out.data(), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(file);
}
