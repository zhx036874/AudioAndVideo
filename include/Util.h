#pragma once

#include "Win.h"

#include <cstdint>
#include <string>
#include <vector>

std::wstring Utf8ToWide(const std::string& text);
std::string WideToUtf8(const std::wstring& text);

// 100 纳秒单位。不足 1 小时显示 mm:ss，否则 h:mm:ss。
std::wstring FormatMediaTime(std::int64_t hundredNanoseconds);

std::wstring FileNameOf(const std::wstring& path);
std::wstring FileStemOf(const std::wstring& path);
std::wstring ExtensionOf(const std::wstring& path);
bool IsMediaFile(const std::wstring& path);
bool IsPlaylistFile(const std::wstring& path);

std::wstring DescribeHresult(HRESULT hr);

struct MediaTags {
    std::wstring title;
    std::wstring artist;
    std::int64_t durationHns = 0;
};

// 读取 Shell 属性。失败时 title 退回文件名（不含扩展名）。
MediaTags ReadMediaTags(const std::wstring& path);

std::wstring AppDataDir();

// 生成一段单声道 16-bit PCM 旋律，供自检和“播放测试音”使用。
bool WriteToneWav(const std::wstring& path, int seconds);

// 递归枚举媒体文件，最多 cap 个。truncated 在达到上限时置为 true。
std::vector<std::wstring> ListMediaInFolder(const std::wstring& folder, std::size_t cap, bool* truncated);
