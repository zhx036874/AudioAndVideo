#pragma once

#include <string>
#include <map>

// 一行一个 key=value 的 UTF-8 配置。数值始终用小数点，不随系统区域变化。
class Settings {
public:
    bool load(const std::wstring& path);
    bool save(const std::wstring& path) const;

    bool has(const std::wstring& key) const;

    int getInt(const std::wstring& key, int fallback) const;
    void setInt(const std::wstring& key, int value);

    double getDouble(const std::wstring& key, double fallback) const;
    void setDouble(const std::wstring& key, double value);

    bool getBool(const std::wstring& key, bool fallback) const;
    void setBool(const std::wstring& key, bool value);

    std::wstring getString(const std::wstring& key, const std::wstring& fallback) const;
    void setString(const std::wstring& key, const std::wstring& value);

private:
    std::map<std::wstring, std::wstring> values_;
};
