#include "RemoteMedia.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
constexpr SOCKET INVALID_SOCKET = -1;
constexpr int SOCKET_ERROR = -1;
inline int closesocket(SOCKET socket) { return close(socket); }
#endif

namespace {

std::wstring Trim(std::wstring text) {
    auto space = [](wchar_t ch) { return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n'; };
    while (!text.empty() && space(text.front())) {
        text.erase(text.begin());
    }
    while (!text.empty() && space(text.back())) {
        text.pop_back();
    }
    return text;
}

std::string ToUtf8(const std::wstring& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        char32_t cp = static_cast<char32_t>(text[i]);
#if defined(_WIN32)
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < text.size()) {
            const char32_t low = static_cast<char32_t>(text[i + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            }
        }
#endif
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

std::wstring FromUtf8(const std::string& text) {
    std::wstring out;
    for (std::size_t i = 0; i < text.size();) {
        const auto byte = static_cast<unsigned char>(text[i]);
        char32_t cp = 0;
        std::size_t need = 1;
        if (byte < 0x80) {
            cp = byte;
        } else if ((byte & 0xE0) == 0xC0 && i + 1 < text.size()) {
            cp = byte & 0x1F;
            need = 2;
        } else if ((byte & 0xF0) == 0xE0 && i + 2 < text.size()) {
            cp = byte & 0x0F;
            need = 3;
        } else if ((byte & 0xF8) == 0xF0 && i + 3 < text.size()) {
            cp = byte & 0x07;
            need = 4;
        } else {
            ++i;
            continue;
        }
        bool ok = true;
        for (std::size_t n = 1; n < need; ++n) {
            const auto next = static_cast<unsigned char>(text[i + n]);
            if ((next & 0xC0) != 0x80) {
                ok = false;
                break;
            }
            cp = (cp << 6) | (next & 0x3F);
        }
        if (!ok) {
            ++i;
            continue;
        }
        i += need;
#if defined(_WIN32)
        if (cp > 0xFFFF) {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 + ((cp >> 10) & 0x3FF)));
            out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        } else {
            out.push_back(static_cast<wchar_t>(cp));
        }
#else
        out.push_back(static_cast<wchar_t>(cp));
#endif
    }
    return out;
}

std::string Lower(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

int HexValue(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

std::string PercentDecode(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            const int high = HexValue(text[i + 1]);
            const int low = HexValue(text[i + 2]);
            if (high >= 0 && low >= 0) {
                out.push_back(static_cast<char>(high * 16 + low));
                i += 2;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

std::wstring FileNameFromPath(const std::string& path) {
    std::string clean = path;
    const auto query = clean.find('?');
    if (query != std::string::npos) {
        clean.resize(query);
    }
    while (!clean.empty() && clean.back() == '/') {
        clean.pop_back();
    }
    const auto slash = clean.find_last_of('/');
    const std::string name = slash == std::string::npos ? clean : clean.substr(slash + 1);
    return FromUtf8(PercentDecode(name));
}

bool HasNewLine(const std::wstring& text) {
    return text.find(L'\r') != std::wstring::npos || text.find(L'\n') != std::wstring::npos;
}

void StartupSockets() {
#if defined(_WIN32)
    static std::once_flag once;
    std::call_once(once, [] {
        WSADATA data{};
        WSAStartup(MAKEWORD(2, 2), &data);
    });
#endif
}

void SetBlocking(SOCKET socket, bool blocking) {
#if defined(_WIN32)
    u_long mode = blocking ? 0UL : 1UL;
    ioctlsocket(socket, FIONBIO, &mode);
#else
    int flags = fcntl(socket, F_GETFL, 0);
    if (flags < 0) {
        return;
    }
    if (blocking) {
        flags &= ~O_NONBLOCK;
    } else {
        flags |= O_NONBLOCK;
    }
    fcntl(socket, F_SETFL, flags);
#endif
}

int WaitSocket(SOCKET socket, bool write, FtpCancel* cancel) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (cancel == nullptr || !cancel->tripped()) {
        if (std::chrono::steady_clock::now() > deadline) {
            return -1;
        }
        fd_set set;
        FD_ZERO(&set);
        FD_SET(socket, &set);
        timeval wait{};
        wait.tv_sec = 0;
        wait.tv_usec = 200000;
        fd_set* readSet = write ? nullptr : &set;
        fd_set* writeSet = write ? &set : nullptr;
        const int ready = select(static_cast<int>(socket) + 1, readSet, writeSet, nullptr, &wait);
        if (ready > 0) {
            return 1;
        }
        if (ready < 0) {
            return -1;
        }
    }
    return 0;
}

class SocketGuard {
public:
    SocketGuard() = default;
    SocketGuard(SOCKET socket, FtpCancel* cancel) : socket_(socket), cancel_(cancel) {
        if (cancel_ != nullptr && socket_ != INVALID_SOCKET) {
            cancel_->track(static_cast<std::uintptr_t>(socket_));
        }
    }
    SocketGuard(const SocketGuard&) = delete;
    SocketGuard& operator=(const SocketGuard&) = delete;
    SocketGuard(SocketGuard&& other) noexcept : socket_(other.socket_), cancel_(other.cancel_) {
        other.socket_ = INVALID_SOCKET;
        other.cancel_ = nullptr;
    }
    SocketGuard& operator=(SocketGuard&& other) noexcept {
        if (this != &other) {
            reset();
            socket_ = other.socket_;
            cancel_ = other.cancel_;
            other.socket_ = INVALID_SOCKET;
            other.cancel_ = nullptr;
        }
        return *this;
    }
    ~SocketGuard() { reset(); }

    SOCKET get() const { return socket_; }
    explicit operator bool() const { return socket_ != INVALID_SOCKET; }

    void reset() {
        if (socket_ == INVALID_SOCKET) {
            return;
        }
        if (cancel_ != nullptr) {
            cancel_->untrack(static_cast<std::uintptr_t>(socket_));
        }
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }

private:
    SOCKET socket_ = INVALID_SOCKET;
    FtpCancel* cancel_ = nullptr;
};

SocketGuard ConnectTo(const std::string& host, int port, FtpCancel* cancel, std::wstring* error) {
    StartupSockets();
    if (cancel != nullptr && cancel->tripped()) {
        return {};
    }
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* listed = nullptr;
    const std::string portText = std::to_string(port);
    if (getaddrinfo(host.c_str(), portText.c_str(), &hints, &listed) != 0 || listed == nullptr) {
        *error = L"无法解析主机";
        return {};
    }
    SocketGuard connected;
    for (addrinfo* item = listed; item != nullptr; item = item->ai_next) {
        const SOCKET socket = ::socket(item->ai_family, item->ai_socktype, item->ai_protocol);
        if (socket == INVALID_SOCKET) {
            continue;
        }
        SocketGuard guard(socket, cancel);
        SetBlocking(socket, false);
        const int started = ::connect(socket, item->ai_addr, static_cast<int>(item->ai_addrlen));
#if defined(_WIN32)
        const int connectError = WSAGetLastError();
        const bool inProgress = started == 0 || connectError == WSAEWOULDBLOCK || connectError == WSAEINPROGRESS;
#else
        const bool inProgress = started == 0 || errno == EINPROGRESS || errno == EWOULDBLOCK;
#endif
        if (!inProgress) {
            continue;
        }
        const int waited = started == 0 ? 1 : WaitSocket(socket, true, cancel);
        if (waited == 0) {
            freeaddrinfo(listed);
            return {};
        }
        if (waited < 0) {
            continue;
        }
        int soError = 0;
        socklen_t length = sizeof(soError);
#if defined(_WIN32)
        getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &length);
#else
        getsockopt(socket, SOL_SOCKET, SO_ERROR, &soError, &length);
#endif
        if (soError != 0) {
            continue;
        }
        SetBlocking(socket, true);
        connected = std::move(guard);
        break;
    }
    freeaddrinfo(listed);
    if (!connected && (cancel == nullptr || !cancel->tripped())) {
        *error = L"无法连接 FTP 服务器";
    }
    return connected;
}

class Control {
public:
    explicit Control(SocketGuard socket) : socket_(std::move(socket)) {}

    bool sendLine(const std::string& line, FtpCancel* cancel) {
        const std::string data = line + "\r\n";
        std::size_t sent = 0;
        while (sent < data.size()) {
            if (cancel != nullptr && cancel->tripped()) {
                return false;
            }
            const int wrote = ::send(socket_.get(), data.data() + sent, static_cast<int>(data.size() - sent), 0);
            if (wrote <= 0) {
                return false;
            }
            sent += static_cast<std::size_t>(wrote);
        }
        return true;
    }

    int readReply(std::string* text, FtpCancel* cancel) {
        std::string line;
        if (!readLine(&line, cancel)) {
            return -1;
        }
        if (line.size() < 3 || !std::isdigit(static_cast<unsigned char>(line[0]))) {
            return -1;
        }
        const int code = std::atoi(line.c_str());
        *text = line;
        if (line.size() >= 4 && line[3] == '-') {
            const std::string end = line.substr(0, 3) + " ";
            for (;;) {
                if (!readLine(&line, cancel)) {
                    return -1;
                }
                *text += "\n";
                *text += line;
                if (line.rfind(end, 0) == 0) {
                    break;
                }
            }
        }
        return code;
    }

private:
    bool readLine(std::string* line, FtpCancel* cancel) {
        for (;;) {
            const auto pos = pending_.find('\n');
            if (pos != std::string::npos) {
                *line = pending_.substr(0, pos);
                if (!line->empty() && line->back() == '\r') {
                    line->pop_back();
                }
                pending_.erase(0, pos + 1);
                return true;
            }
            const int waited = WaitSocket(socket_.get(), false, cancel);
            if (waited <= 0) {
                return false;
            }
            char buffer[1024];
            const int got = ::recv(socket_.get(), buffer, sizeof(buffer), 0);
            if (got <= 0) {
                return false;
            }
            pending_.append(buffer, static_cast<std::size_t>(got));
        }
    }

    SocketGuard socket_;
    std::string pending_;
};

bool ParsePassive(const std::string& text, int* port) {
    const auto open = text.rfind('(');
    const auto close = text.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open) {
        return false;
    }
    int numbers[6] = {};
    std::size_t index = 0;
    int value = 0;
    bool any = false;
    for (std::size_t i = open + 1; i < close && index < 6; ++i) {
        const char ch = text[i];
        if (ch >= '0' && ch <= '9') {
            value = value * 10 + (ch - '0');
            any = true;
        } else if (ch == ',') {
            if (!any || index >= 6) {
                return false;
            }
            numbers[index++] = value;
            value = 0;
            any = false;
        }
    }
    if (!any || index != 5) {
        return false;
    }
    numbers[5] = value;
    *port = numbers[4] * 256 + numbers[5];
    return *port > 0 && *port < 65536;
}

}  // namespace

void FtpCancel::track(std::uintptr_t socket) {
    std::lock_guard<std::mutex> lock(mu_);
    sockets_.push_back(socket);
}

void FtpCancel::untrack(std::uintptr_t socket) {
    std::lock_guard<std::mutex> lock(mu_);
    sockets_.erase(std::remove(sockets_.begin(), sockets_.end(), socket), sockets_.end());
}

void FtpCancel::trip() {
    flag_.store(true);
    std::lock_guard<std::mutex> lock(mu_);
    for (const std::uintptr_t socket : sockets_) {
#if defined(_WIN32)
        shutdown(static_cast<SOCKET>(socket), SD_BOTH);
#else
        shutdown(static_cast<int>(socket), SHUT_RDWR);
#endif
    }
}

void FtpCancel::reset() {
    flag_.store(false);
}

bool FtpCancel::tripped() const {
    return flag_.load();
}

RemoteAddress ParseRemote(const std::wstring& text) {
    RemoteAddress address;
    const std::wstring trimmed = Trim(text);
    if (trimmed.size() < 6 || HasNewLine(trimmed)) {
        return address;
    }
    const std::string utf = ToUtf8(trimmed);
    const auto schemeEnd = utf.find("://");
    if (schemeEnd == std::string::npos || schemeEnd == 0) {
        return address;
    }
    const std::string scheme = Lower(utf.substr(0, schemeEnd));
    const bool stream = scheme == "http" || scheme == "https" || scheme == "rtsp" || scheme == "rtsps";
    const bool ftp = scheme == "ftp";
    if (!stream && !ftp) {
        return address;
    }
    address.kind = stream ? RemoteKind::Stream : RemoteKind::Ftp;
    address.raw = trimmed;
    std::string rest = utf.substr(schemeEnd + 3);
    const auto hash = rest.find('#');
    if (hash != std::string::npos) {
        rest.resize(hash);
    }
    std::string pathAndQuery;
    const auto slash = rest.find('/');
    std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    pathAndQuery = slash == std::string::npos ? "/" : rest.substr(slash);
    if (!stream) {
        const auto query = pathAndQuery.find('?');
        if (query != std::string::npos) {
            pathAndQuery.resize(query);
        }
    }
    std::string hostport = authority;
    const auto at = authority.rfind('@');
    if (at != std::string::npos) {
        const std::string userinfo = authority.substr(0, at);
        hostport = authority.substr(at + 1);
        const auto colon = userinfo.find(':');
        if (colon == std::string::npos) {
            address.user = PercentDecode(userinfo);
        } else {
            address.user = PercentDecode(userinfo.substr(0, colon));
            address.password = PercentDecode(userinfo.substr(colon + 1));
        }
    }
    int port = stream ? 0 : 21;
    std::string host;
    if (!hostport.empty() && hostport.front() == '[') {
        const auto end = hostport.find(']');
        if (end == std::string::npos) {
            address.kind = RemoteKind::None;
            return address;
        }
        host = hostport.substr(1, end - 1);
        if (end + 1 < hostport.size() && hostport[end + 1] == ':') {
            port = std::atoi(hostport.c_str() + end + 2);
        }
    } else {
        const auto colon = hostport.rfind(':');
        if (colon != std::string::npos && hostport.find(':') == colon) {
            host = hostport.substr(0, colon);
            port = std::atoi(hostport.c_str() + colon + 1);
        } else {
            host = hostport;
        }
    }
    if (host.empty() || port < 0 || port > 65535) {
        address.kind = RemoteKind::None;
        return address;
    }
    address.host = host;
    address.port = port == 0 && !stream ? 21 : port;
    address.path = PercentDecode(pathAndQuery);
    std::string named = pathAndQuery;
    if (!stream) {
        named = address.path;
    }
    address.name = FileNameFromPath(named);
    if (address.name.empty()) {
        address.name = FromUtf8(host);
    }
    if (ftp && address.user.empty()) {
        address.user = "anonymous";
        if (address.password.empty()) {
            address.password = "lumina@local";
        }
    }
    return address;
}

bool IsRemoteAddress(const std::wstring& text) {
    return ParseRemote(text).kind != RemoteKind::None;
}

bool IsStreamAddress(const std::wstring& text) {
    return ParseRemote(text).kind == RemoteKind::Stream;
}

bool IsFtpAddress(const std::wstring& text) {
    return ParseRemote(text).kind == RemoteKind::Ftp;
}

std::filesystem::path RemoteCachePath(const RemoteAddress& address) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : ToUtf8(address.raw)) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::string hex(16, '0');
    for (int i = 15; i >= 0; --i) {
        const int nibble = static_cast<int>(hash & 0xF);
        hex[static_cast<std::size_t>(i)] = static_cast<char>(nibble < 10 ? '0' + nibble : 'a' + nibble - 10);
        hash >>= 4;
    }
    std::string extension;
    const auto dot = address.path.find_last_of('.');
    const auto slash = address.path.find_last_of('/');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
        extension = address.path.substr(dot);
        if (extension.size() > 8) {
            extension.clear();
        }
        for (char ch : extension) {
            if (ch != '.' && !std::isalnum(static_cast<unsigned char>(ch))) {
                extension.clear();
                break;
            }
        }
    }
    if (extension.empty()) {
        extension = ".bin";
    }
    const auto dir = std::filesystem::temp_directory_path() / "Lumina" / "remote";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / (hex + extension);
}

FtpResult DownloadFtp(const FtpRequest& request) {
    FtpResult result;
    result.path = request.destination.empty() ? RemoteCachePath(request.address) : request.destination;
    if (request.address.kind != RemoteKind::Ftp || request.address.host.empty()) {
        result.error = L"不是有效的 FTP 地址";
        return result;
    }
    if (request.address.path.empty() || request.address.path == "/") {
        result.error = L"FTP 地址需要包含文件路径";
        return result;
    }
    if (request.cancel != nullptr && request.cancel->tripped()) {
        result.canceled = true;
        return result;
    }
    std::wstring error;
    SocketGuard controlSocket = ConnectTo(request.address.host, request.address.port, request.cancel, &error);
    if (!controlSocket) {
        result.canceled = request.cancel != nullptr && request.cancel->tripped();
        result.error = result.canceled ? L"" : (error.empty() ? L"无法连接 FTP 服务器" : error);
        return result;
    }
    Control control(std::move(controlSocket));
    std::string reply;
    int code = control.readReply(&reply, request.cancel);
    if (code != 220) {
        result.canceled = request.cancel != nullptr && request.cancel->tripped();
        result.error = result.canceled ? L"" : L"FTP 服务器没有接受连接";
        return result;
    }
    if (!control.sendLine("USER " + request.address.user, request.cancel)) {
        result.canceled = true;
        return result;
    }
    code = control.readReply(&reply, request.cancel);
    if (code == 331) {
        if (!control.sendLine("PASS " + request.address.password, request.cancel)) {
            result.canceled = true;
            return result;
        }
        code = control.readReply(&reply, request.cancel);
    }
    if (code != 230) {
        result.error = L"FTP 登录失败";
        return result;
    }
    control.sendLine("OPTS UTF8 ON", request.cancel);
    control.readReply(&reply, request.cancel);
    if (!control.sendLine("TYPE I", request.cancel) || control.readReply(&reply, request.cancel) / 100 != 2) {
        result.error = L"FTP 服务器不能按二进制传输";
        return result;
    }
    std::int64_t remoteSize = -1;
    if (control.sendLine("SIZE " + request.address.path, request.cancel)) {
        code = control.readReply(&reply, request.cancel);
        if (code == 213) {
            const auto space = reply.find(' ');
            if (space != std::string::npos) {
                remoteSize = std::atoll(reply.c_str() + space + 1);
            }
        }
    }
    std::error_code ec;
    const auto partial = std::filesystem::path(result.path.wstring() + L".part");
    const bool hasFinal = std::filesystem::is_regular_file(result.path, ec);
    const auto finalSize = hasFinal ? std::filesystem::file_size(result.path, ec) : 0;
    ec.clear();
    const bool hasPart = std::filesystem::is_regular_file(partial, ec);
    const auto partSize = hasPart ? std::filesystem::file_size(partial, ec) : 0;
    const FtpResume plan = PlanFtpResume(remoteSize, finalSize, hasFinal, partSize, hasPart);
    if (plan.useExisting) {
        result.ok = true;
        if (request.progress) {
            request.progress(remoteSize, remoteSize);
        }
        return result;
    }
    if (plan.renamePart) {
        std::filesystem::rename(partial, result.path, ec);
        if (ec) {
            result.error = L"无法保存下载的文件";
            return result;
        }
        result.ok = true;
        if (request.progress) {
            request.progress(remoteSize, remoteSize);
        }
        return result;
    }
    std::int64_t offset = plan.offset;
    if (offset == 0 && hasPart) {
        std::filesystem::remove(partial, ec);
    }

    auto openData = [&](SocketGuard* data) -> bool {
        if (offset > 0) {
            if (!control.sendLine("REST " + std::to_string(offset), request.cancel)) {
                result.canceled = true;
                return false;
            }
            const int rest = control.readReply(&reply, request.cancel);
            if (rest != 350) {
                offset = 0;
                std::filesystem::remove(partial, ec);
            }
        }
        if (!control.sendLine("PASV", request.cancel)) {
            result.canceled = true;
            return false;
        }
        code = control.readReply(&reply, request.cancel);
        int dataPort = 0;
        if (code != 227 || !ParsePassive(reply, &dataPort)) {
            result.error = L"FTP 服务器没有打开被动模式";
            return false;
        }
        // 数据连接连回原来的主机，只用 PASV 给的端口。服务器在 NAT 后常会报内网地址。
        *data = ConnectTo(request.address.host, dataPort, request.cancel, &error);
        if (!*data) {
            result.canceled = request.cancel != nullptr && request.cancel->tripped();
            result.error = result.canceled ? L"" : L"无法建立 FTP 数据连接";
            return false;
        }
        return true;
    };

    SocketGuard data;
    if (!openData(&data)) {
        return result;
    }
    std::string retrPath = request.address.path;
    auto retr = [&]() -> bool {
        if (!control.sendLine("RETR " + retrPath, request.cancel)) {
            result.canceled = true;
            return false;
        }
        code = control.readReply(&reply, request.cancel);
        return true;
    };
    if (!retr()) {
        return result;
    }
    if (code == 550 && !retrPath.empty() && retrPath.front() == '/') {
        retrPath.erase(retrPath.begin());
        data.reset();
        if (!openData(&data) || !retr()) {
            return result;
        }
    }
    if (code != 150 && code != 125) {
        result.error = code == 550 ? L"FTP 上找不到这个文件" : L"FTP 拒绝传输这个文件";
        return result;
    }
    std::filesystem::create_directories(result.path.parent_path(), ec);
    std::ofstream output(partial, std::ios::binary | (offset > 0 ? std::ios::app : std::ios::trunc));
    if (!output) {
        result.error = L"无法写入临时文件";
        return result;
    }
    std::int64_t got = offset;
    auto lastNote = std::chrono::steady_clock::now();
    if (request.progress && offset > 0) {
        request.progress(got, remoteSize);
    }
    char buffer[16 * 1024];
    for (;;) {
        const int waited = WaitSocket(data.get(), false, request.cancel);
        if (waited == 0) {
            output.close();
            result.canceled = true;
            return result;
        }
        if (waited < 0) {
            break;
        }
        const int bytes = ::recv(data.get(), buffer, sizeof(buffer), 0);
        if (bytes == 0) {
            break;
        }
        if (bytes < 0) {
            output.close();
            result.canceled = request.cancel != nullptr && request.cancel->tripped();
            result.error = result.canceled ? L"" : L"FTP 传输中断";
            return result;
        }
        output.write(buffer, bytes);
        if (!output) {
            output.close();
            result.error = L"写入临时文件失败";
            return result;
        }
        got += bytes;
        const auto now = std::chrono::steady_clock::now();
        if (request.progress && now - lastNote >= std::chrono::milliseconds(200)) {
            output.flush();
            request.progress(got, remoteSize);
            lastNote = now;
        }
    }
    output.close();
    data.reset();
    code = control.readReply(&reply, request.cancel);
    if (code / 100 != 2 || (remoteSize > 0 && got != remoteSize)) {
        if (remoteSize > 0 && got > remoteSize) {
            std::filesystem::remove(partial, ec);
        }
        result.error = L"FTP 没有完成传输";
        return result;
    }
    std::filesystem::remove(result.path, ec);
    std::filesystem::rename(partial, result.path, ec);
    if (ec) {
        result.error = L"无法保存下载的文件";
        return result;
    }
    if (request.progress) {
        request.progress(got, remoteSize > 0 ? remoteSize : got);
    }
    result.ok = true;
    return result;
}
