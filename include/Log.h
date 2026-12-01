#pragma once

#include <string>

// 追加写入 %AppData%\Lumina\lumina.log，同时输出到调试器。
class Log {
public:
    static void init(const std::wstring& path);
    static void info(const std::wstring& message);
    static void error(const std::wstring& message);

private:
    static void write(const wchar_t* level, const std::wstring& message);
};
