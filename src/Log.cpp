#include "Log.h"

#include "Util.h"

#include <filesystem>
#include <mutex>

namespace {

std::mutex gMutex;
std::wstring gPath;
bool gReady = false;

std::wstring Timestamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buffer[64];
    swprintf_s(buffer, L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return buffer;
}

}  // namespace

void Log::init(const std::wstring& path) {
    std::lock_guard<std::mutex> lock(gMutex);
    gPath = path;
    gReady = true;
    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    const auto size = std::filesystem::file_size(std::filesystem::path(path), ec);
    if (!ec && size > 1024 * 1024) {
        std::filesystem::rename(std::filesystem::path(path), std::filesystem::path(path + L".old"), ec);
    }
}

void Log::info(const std::wstring& message) {
    write(L"信息", message);
}

void Log::error(const std::wstring& message) {
    write(L"错误", message);
}

void Log::write(const wchar_t* level, const std::wstring& message) {
    const std::wstring line = Timestamp() + L" [" + level + L"] " + message;
    OutputDebugStringW(line.c_str());
    OutputDebugStringW(L"\n");

    std::lock_guard<std::mutex> lock(gMutex);
    if (!gReady) {
        gPath = AppDataDir() + L"\\lumina.log";
        gReady = true;
    }
    std::error_code ec;
    const bool exists = std::filesystem::exists(std::filesystem::path(gPath), ec);
    FILE* file = nullptr;
    if (_wfopen_s(&file, gPath.c_str(), exists ? L"ab" : L"wb") != 0 || file == nullptr) {
        return;
    }
    if (!exists) {
        const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
        fwrite(bom, 1, 3, file);
    }
    const std::string utf8 = WideToUtf8(line + L"\r\n");
    fwrite(utf8.data(), 1, utf8.size(), file);
    fclose(file);
}
