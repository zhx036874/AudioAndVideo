#include "Settings.h"

#include "Util.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::wstring Trim(std::wstring text) {
    while (!text.empty() && (text.front() == L' ' || text.front() == L'\t')) {
        text.erase(text.begin());
    }
    while (!text.empty() && (text.back() == L' ' || text.back() == L'\t' || text.back() == L'\r')) {
        text.pop_back();
    }
    return text;
}

double ParseDouble(const std::wstring& text, double fallback) {
    const wchar_t* p = text.c_str();
    if (*p == L'+') {
        ++p;
    }
    bool neg = false;
    if (*p == L'-') {
        neg = true;
        ++p;
    }
    bool any = false;
    double value = 0.0;
    while (*p >= L'0' && *p <= L'9') {
        any = true;
        value = value * 10.0 + static_cast<double>(*p - L'0');
        ++p;
    }
    if (*p == L'.') {
        ++p;
        double place = 0.1;
        while (*p >= L'0' && *p <= L'9') {
            any = true;
            value += static_cast<double>(*p - L'0') * place;
            place *= 0.1;
            ++p;
        }
    }
    if (!any) {
        return fallback;
    }
    return neg ? -value : value;
}

}  // namespace

bool Settings::load(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) {
        return false;
    }
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    }
    std::wstringstream stream(Utf8ToWide(bytes));
    std::wstring line;
    std::map<std::wstring, std::wstring> loaded;
    while (std::getline(stream, line)) {
        line = Trim(std::move(line));
        if (line.empty() || line[0] == L'#' || line[0] == L';') {
            continue;
        }
        const auto pos = line.find(L'=');
        if (pos == std::wstring::npos || pos == 0) {
            continue;
        }
        loaded[Trim(line.substr(0, pos))] = Trim(line.substr(pos + 1));
    }
    values_ = std::move(loaded);
    return true;
}

bool Settings::save(const std::wstring& path) const {
    std::string out = "\xEF\xBB\xBF# Lumina 播放器设置\n";
    for (const auto& [key, value] : values_) {
        out += WideToUtf8(key) + "=" + WideToUtf8(value) + "\n";
    }
    const auto parent = std::filesystem::path(path).parent_path();
    std::error_code ec;
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    std::ofstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) {
        return false;
    }
    file.write(out.data(), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(file);
}

bool Settings::has(const std::wstring& key) const {
    return values_.find(key) != values_.end();
}

int Settings::getInt(const std::wstring& key, int fallback) const {
    const auto it = values_.find(key);
    if (it == values_.end() || it->second.empty()) {
        return fallback;
    }
    wchar_t* end = nullptr;
    const long value = std::wcstol(it->second.c_str(), &end, 10);
    if (end == it->second.c_str()) {
        return fallback;
    }
    return static_cast<int>(value);
}

void Settings::setInt(const std::wstring& key, int value) {
    values_[key] = std::to_wstring(value);
}

double Settings::getDouble(const std::wstring& key, double fallback) const {
    const auto it = values_.find(key);
    if (it == values_.end()) {
        return fallback;
    }
    return ParseDouble(it->second, fallback);
}

void Settings::setDouble(const std::wstring& key, double value) {
    wchar_t buffer[64];
    swprintf_s(buffer, L"%.4f", value);
    values_[key] = buffer;
}

bool Settings::getBool(const std::wstring& key, bool fallback) const {
    const auto it = values_.find(key);
    if (it == values_.end()) {
        return fallback;
    }
    if (it->second == L"1" || it->second == L"true" || it->second == L"yes") {
        return true;
    }
    if (it->second == L"0" || it->second == L"false" || it->second == L"no") {
        return false;
    }
    return fallback;
}

void Settings::setBool(const std::wstring& key, bool value) {
    values_[key] = value ? L"1" : L"0";
}

std::wstring Settings::getString(const std::wstring& key, const std::wstring& fallback) const {
    const auto it = values_.find(key);
    if (it == values_.end()) {
        return fallback;
    }
    return it->second;
}

void Settings::setString(const std::wstring& key, const std::wstring& value) {
    std::wstring clean = value;
    for (wchar_t& ch : clean) {
        if (ch == L'\n' || ch == L'\r') {
            ch = L' ';
        }
    }
    values_[key] = std::move(clean);
}
