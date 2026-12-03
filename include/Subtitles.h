#pragma once

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

struct SubtitleCue {
    std::int64_t startMs = 0;
    std::int64_t endMs = 0;
    std::wstring text;
};

struct SubtitleFile {
    std::vector<SubtitleCue> cues;

    std::wstring textAt(std::int64_t ms) const {
        if (cues.empty()) {
            return {};
        }
        const auto it = std::upper_bound(cues.begin(), cues.end(), ms, [](std::int64_t value, const SubtitleCue& cue) {
            return value < cue.startMs;
        });
        if (it == cues.begin()) {
            return {};
        }
        const SubtitleCue& cue = *std::prev(it);
        if (cue.startMs <= ms && ms < cue.endMs) {
            return cue.text;
        }
        return {};
    }
};

inline std::wstring TrimSubtitle(std::wstring text) {
    auto space = [](wchar_t ch) { return ch == L' ' || ch == L'\t' || ch == L'\r'; };
    while (!text.empty() && space(text.front())) {
        text.erase(text.begin());
    }
    while (!text.empty() && space(text.back())) {
        text.pop_back();
    }
    return text;
}

inline bool IsStrictUtf8(const std::string& bytes) {
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    std::size_t index = 0;
    while (index < bytes.size()) {
        const unsigned char lead = data[index];
        std::size_t extra = 0;
        if (lead <= 0x7F) {
            ++index;
            continue;
        }
        if ((lead & 0xE0) == 0xC0 && lead >= 0xC2) {
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0 && lead <= 0xF4) {
            extra = 3;
        } else {
            return false;
        }
        if (index + extra >= bytes.size()) {
            return false;
        }
        for (std::size_t step = 1; step <= extra; ++step) {
            if ((data[index + step] & 0xC0) != 0x80) {
                return false;
            }
        }
        index += extra + 1;
    }
    return true;
}

inline std::wstring SubtitleUtf8ToWide(const std::string& bytes) {
    if (bytes.empty()) {
        return {};
    }
#if defined(_WIN32)
    const int count = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (count <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), wide.data(), count);
    return wide;
#else
    std::wstring wide;
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    for (std::size_t i = 0; i < bytes.size();) {
        const unsigned char lead = data[i];
        char32_t code = lead;
        std::size_t extra = 0;
        if (lead <= 0x7F) {
            extra = 0;
        } else if ((lead & 0xE0) == 0xC0) {
            code = lead & 0x1F;
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            code = lead & 0x0F;
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            code = lead & 0x07;
            extra = 3;
        } else {
            ++i;
            continue;
        }
        if (i + extra >= bytes.size()) {
            break;
        }
        for (std::size_t step = 1; step <= extra; ++step) {
            code = (code << 6) | (data[i + step] & 0x3F);
        }
        i += extra + 1;
        if (code <= 0xFFFF) {
            wide.push_back(static_cast<wchar_t>(code));
        } else {
            code -= 0x10000;
            wide.push_back(static_cast<wchar_t>(0xD800 + ((code >> 10) & 0x3FF)));
            wide.push_back(static_cast<wchar_t>(0xDC00 + (code & 0x3FF)));
        }
    }
    return wide;
#endif
}

inline std::wstring DecodeSubtitleBytes(std::string bytes) {
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE) {
        bytes.erase(0, 2);
        if (bytes.size() % 2 != 0) {
            bytes.pop_back();
        }
        std::wstring wide(bytes.size() / 2, L'\0');
        for (std::size_t i = 0; i < wide.size(); ++i) {
            wide[i] = static_cast<wchar_t>(static_cast<unsigned char>(bytes[i * 2]) |
                                           (static_cast<unsigned char>(bytes[i * 2 + 1]) << 8));
        }
        return wide;
    }
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    }
    if (IsStrictUtf8(bytes)) {
        return SubtitleUtf8ToWide(bytes);
    }
#if defined(_WIN32)
    if (bytes.empty()) {
        return {};
    }
    const int count = MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (count <= 0) {
        return SubtitleUtf8ToWide(bytes);
    }
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), wide.data(), count);
    return wide;
#else
    return SubtitleUtf8ToWide(bytes);
#endif
}

inline std::vector<std::wstring> SubtitleLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    std::wstring line;
    for (wchar_t ch : text) {
        if (ch == L'\n') {
            if (!line.empty() && line.back() == L'\r') {
                line.pop_back();
            }
            lines.push_back(line);
            line.clear();
        } else {
            line.push_back(ch);
        }
    }
    if (!line.empty() && line.back() == L'\r') {
        line.pop_back();
    }
    lines.push_back(line);
    return lines;
}

inline bool ParseSubtitleClock(std::wstring token, std::int64_t* ms) {
    token = TrimSubtitle(token);
    const auto space = token.find(L' ');
    if (space != std::wstring::npos) {
        token.resize(space);
    }
    for (wchar_t& ch : token) {
        if (ch == L',') {
            ch = L'.';
        }
    }
    if (token.empty()) {
        return false;
    }
    std::vector<std::wstring> parts;
    std::wstring part;
    for (wchar_t ch : token) {
        if (ch == L':') {
            parts.push_back(part);
            part.clear();
        } else {
            part.push_back(ch);
        }
    }
    parts.push_back(part);
    if (parts.size() < 2 || parts.size() > 3) {
        return false;
    }
    try {
        const int secondsPart = parts.size() == 3 ? 2 : 1;
        const int minutes = std::stoi(parts[secondsPart - 1]);
        const int hours = parts.size() == 3 ? std::stoi(parts[0]) : 0;
        const auto dot = parts[secondsPart].find(L'.');
        const int whole = std::stoi(dot == std::wstring::npos ? parts[secondsPart] : parts[secondsPart].substr(0, dot));
        int fraction = 0;
        if (dot != std::wstring::npos) {
            std::wstring frac = parts[secondsPart].substr(dot + 1);
            if (frac.size() > 3) {
                frac.resize(3);
            }
            fraction = frac.empty() ? 0 : std::stoi(frac);
            while (frac.size() < 3) {
                fraction *= 10;
                frac.push_back(L'0');
            }
        }
        *ms = ((static_cast<std::int64_t>(hours) * 60 + minutes) * 60 + whole) * 1000 + fraction;
        return true;
    } catch (...) {
        return false;
    }
}

inline std::wstring StripSubtitleTags(std::wstring text) {
    std::wstring clean;
    bool skip = false;
    for (wchar_t ch : text) {
        if (ch == L'{' || ch == L'<') {
            skip = true;
            continue;
        }
        if (ch == L'}' || ch == L'>') {
            skip = false;
            continue;
        }
        if (!skip) {
            clean.push_back(ch);
        }
    }
    std::wstring flat;
    for (std::size_t i = 0; i < clean.size(); ++i) {
        if (clean[i] == L'\\' && i + 1 < clean.size() && (clean[i + 1] == L'N' || clean[i + 1] == L'n')) {
            flat.push_back(L'\n');
            ++i;
            continue;
        }
        if (clean[i] == L'\\' && i + 1 < clean.size() && clean[i + 1] == L'h') {
            flat.push_back(L' ');
            ++i;
            continue;
        }
        flat.push_back(clean[i]);
    }
    return TrimSubtitle(flat);
}

inline void AddSubtitleCue(SubtitleFile* file, std::int64_t start, std::int64_t end, std::wstring text) {
    text = StripSubtitleTags(std::move(text));
    if (text.empty() || end <= start) {
        return;
    }
    file->cues.push_back(SubtitleCue{start, end, std::move(text)});
}

inline bool ParseTimedCue(const std::wstring& line, std::int64_t* start, std::int64_t* end) {
    const auto arrow = line.find(L"-->");
    if (arrow == std::wstring::npos) {
        return false;
    }
    return ParseSubtitleClock(line.substr(0, arrow), start) && ParseSubtitleClock(line.substr(arrow + 3), end);
}

inline void ParseSrtOrVtt(const std::wstring& text, SubtitleFile* file) {
    const auto lines = SubtitleLines(text);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::int64_t start = 0;
        std::int64_t end = 0;
        if (!ParseTimedCue(lines[i], &start, &end)) {
            continue;
        }
        std::wstring body;
        ++i;
        for (; i < lines.size() && !TrimSubtitle(lines[i]).empty(); ++i) {
            if (!body.empty()) {
                body.push_back(L'\n');
            }
            body += lines[i];
        }
        AddSubtitleCue(file, start, end, body);
    }
}

inline void ParseAss(const std::wstring& text, SubtitleFile* file) {
    for (const std::wstring& raw : SubtitleLines(text)) {
        const std::wstring line = TrimSubtitle(raw);
        if (line.size() < 10) {
            continue;
        }
        const std::wstring prefix = line.substr(0, 9);
        bool dialogue = true;
        const wchar_t* expect = L"Dialogue:";
        for (int i = 0; i < 9; ++i) {
            wchar_t ch = prefix[static_cast<std::size_t>(i)];
            if (ch >= L'A' && ch <= L'Z') {
                ch = static_cast<wchar_t>(ch - L'A' + L'a');
            }
            wchar_t want = expect[i];
            if (want >= L'A' && want <= L'Z') {
                want = static_cast<wchar_t>(want - L'A' + L'a');
            }
            if (ch != want) {
                dialogue = false;
                break;
            }
        }
        if (!dialogue) {
            continue;
        }
        std::vector<std::wstring> fields;
        std::size_t fieldStart = 9;
        int commas = 0;
        for (std::size_t i = 9; i < line.size() && commas < 9; ++i) {
            if (line[i] == L',') {
                fields.push_back(line.substr(fieldStart, i - fieldStart));
                fieldStart = i + 1;
                ++commas;
            }
        }
        if (commas < 9 || fields.size() < 3) {
            continue;
        }
        std::int64_t start = 0;
        std::int64_t end = 0;
        if (!ParseSubtitleClock(fields[1], &start) || !ParseSubtitleClock(fields[2], &end)) {
            continue;
        }
        AddSubtitleCue(file, start, end, line.substr(fieldStart));
    }
}

inline bool ParseSubtitles(const std::wstring& text, SubtitleFile* file) {
    file->cues.clear();
    const std::wstring trimmed = TrimSubtitle(text);
    if (trimmed.rfind(L"WEBVTT", 0) == 0 || text.find(L"-->") != std::wstring::npos) {
        ParseSrtOrVtt(text, file);
    } else {
        ParseAss(text, file);
    }
    std::sort(file->cues.begin(), file->cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) { return a.startMs < b.startMs; });
    return !file->cues.empty();
}

inline bool LoadSubtitles(const std::wstring& path, SubtitleFile* file, std::wstring* error) {
    std::ifstream input(std::filesystem::path(path), std::ios::binary);
    if (!input) {
        if (error != nullptr) {
            *error = L"无法读取字幕文件";
        }
        return false;
    }
    const std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (!ParseSubtitles(DecodeSubtitleBytes(bytes), file)) {
        if (error != nullptr) {
            *error = L"这份字幕里没有可用的时间轴";
        }
        return false;
    }
    return true;
}

inline std::wstring FindSidecarSubtitle(const std::wstring& mediaPath) {
    std::filesystem::path media(mediaPath);
    std::error_code ec;
    if (media.empty() || !std::filesystem::is_regular_file(media, ec)) {
        return {};
    }
    const wchar_t* extensions[] = {L".srt", L".vtt", L".ass", L".ssa"};
    for (const wchar_t* extension : extensions) {
        std::filesystem::path candidate = media;
        candidate.replace_extension(extension);
        if (std::filesystem::is_regular_file(candidate, ec)) {
            return candidate.wstring();
        }
    }
    return {};
}
