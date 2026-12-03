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

// 完整文件直接复用。半截的 .part 用 offset 续传；比服务器更大的半截则从头再下。
struct FtpResume {
    bool useExisting = false;
    bool renamePart = false;
    std::int64_t offset = 0;
};

inline FtpResume PlanFtpResume(std::int64_t remoteSize, std::uintmax_t finalSize, bool hasFinal, std::uintmax_t partSize, bool hasPart) {
    FtpResume plan;
    if (remoteSize > 0 && hasFinal && finalSize == static_cast<std::uintmax_t>(remoteSize)) {
        plan.useExisting = true;
        return plan;
    }
    if (remoteSize > 0 && hasPart && partSize == static_cast<std::uintmax_t>(remoteSize)) {
        plan.renamePart = true;
        return plan;
    }
    if (hasPart && partSize > 0 && partSize <= static_cast<std::uintmax_t>(INT64_MAX) &&
        (remoteSize <= 0 || partSize < static_cast<std::uintmax_t>(remoteSize))) {
        plan.offset = static_cast<std::int64_t>(partSize);
    }
    return plan;
}
