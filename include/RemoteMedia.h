#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

enum class RemoteKind { None, Stream, Ftp };

struct RemoteAddress {
    RemoteKind kind = RemoteKind::None;
    std::wstring raw;
    std::string host;
    int port = 21;
    std::string user;
    std::string password;
    std::string path;
    std::wstring name;
};

RemoteAddress ParseRemote(const std::wstring& text);
bool IsRemoteAddress(const std::wstring& text);
bool IsStreamAddress(const std::wstring& text);
bool IsFtpAddress(const std::wstring& text);
std::filesystem::path RemoteCachePath(const RemoteAddress& address);

// 取消时关闭正在进行的连接，下载循环会在下一次等待时停下来。
class FtpCancel {
public:
    void track(std::uintptr_t socket);
    void untrack(std::uintptr_t socket);
    void trip();
    void reset();
    bool tripped() const;

private:
    std::atomic<bool> flag_{false};
    mutable std::mutex mu_;
    std::vector<std::uintptr_t> sockets_;
};

struct FtpRequest {
    RemoteAddress address;
    std::filesystem::path destination;
    FtpCancel* cancel = nullptr;
    std::function<void(std::int64_t got, std::int64_t total)> progress;
};

struct FtpResult {
    bool ok = false;
    bool canceled = false;
    std::wstring error;
    std::filesystem::path path;
};

FtpResult DownloadFtp(const FtpRequest& request);
