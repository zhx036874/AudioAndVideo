#include "Util.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <propsys.h>
#include <propkey.h>
#include <propvarutil.h>
#include <mferror.h>

#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) {
        const int loose = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (loose <= 0) {
            return {};
        }
        std::wstring wide(static_cast<std::size_t>(loose), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), loose);
        return wide;
    }
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), wide.data(), count);
    return wide;
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int count = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0) {
        return {};
    }
    std::string utf8(static_cast<std::size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(), count, nullptr, nullptr);
    return utf8;
}

std::wstring FormatMediaTime(std::int64_t hundredNanoseconds) {
    if (hundredNanoseconds < 0) {
        hundredNanoseconds = 0;
    }
    const std::int64_t total = hundredNanoseconds / 10000000;
    const std::int64_t seconds = total % 60;
    const std::int64_t minutes = (total / 60) % 60;
    const std::int64_t hours = total / 3600;
    wchar_t buffer[32];
    if (hours > 0) {
        swprintf_s(buffer, L"%lld:%02lld:%02lld", static_cast<long long>(hours), static_cast<long long>(minutes),
                   static_cast<long long>(seconds));
    } else {
        swprintf_s(buffer, L"%02lld:%02lld", static_cast<long long>(minutes), static_cast<long long>(seconds));
    }
    return buffer;
}

std::wstring FileNameOf(const std::wstring& path) {
    return std::filesystem::path(path).filename().wstring();
}

std::wstring FileStemOf(const std::wstring& path) {
    const std::wstring stem = std::filesystem::path(path).stem().wstring();
    return stem.empty() ? FileNameOf(path) : stem;
}

std::wstring ExtensionOf(const std::wstring& path) {
    std::wstring ext = std::filesystem::path(path).extension().wstring();
    for (wchar_t& ch : ext) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return ext;
}

bool IsMediaFile(const std::wstring& path) {
    const std::wstring ext = ExtensionOf(path);
    static const wchar_t* kExtensions[] = {
        L".mp4", L".m4v", L".mov", L".wmv", L".asf", L".avi", L".mkv", L".webm",
        L".mpg", L".mpeg", L".mp3", L".wav", L".aac", L".m4a", L".wma", L".flac", L".ogg"};
    for (const wchar_t* candidate : kExtensions) {
        if (ext == candidate) {
            return true;
        }
    }
    return false;
}

bool IsPlaylistFile(const std::wstring& path) {
    const std::wstring ext = ExtensionOf(path);
    return ext == L".m3u" || ext == L".m3u8";
}

std::wstring DescribeHresult(HRESULT hr) {
    switch (hr) {
    case MF_E_INVALID_FILE_FORMAT:
        return L"文件格式无效或已损坏";
    case MF_E_UNSUPPORTED_BYTESTREAM_TYPE:
        return L"不支持的容器或文件类型";
    case MF_E_UNSUPPORTED_SCHEME:
        return L"不支持的路径类型";
    case MF_E_TOPO_CODEC_NOT_FOUND:
        return L"系统缺少对应解码器";
    case MF_E_INVALIDMEDIATYPE:
        return L"媒体类型不受支持";
    case MF_E_UNSUPPORTED_RATE:
    case MF_E_UNSUPPORTED_RATE_TRANSITION:
        return L"当前媒体不支持这个播放速度";
    case HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND):
    case HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND):
        return L"找不到文件";
    case HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED):
        return L"没有权限读取该文件";
    case HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION):
        return L"文件正被其他程序占用";
    default:
        break;
    }

    wchar_t* buffer = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD length = FormatMessageW(flags, nullptr, static_cast<DWORD>(hr), 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring message;
    if (length != 0 && buffer != nullptr) {
        message.assign(buffer, length);
        LocalFree(buffer);
        while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n' || message.back() == L' ')) {
            message.pop_back();
        }
    }
    wchar_t hex[32];
    swprintf_s(hex, L"0x%08X", static_cast<unsigned>(hr));
    if (message.empty()) {
        return hex;
    }
    return message + L"（" + hex + L"）";
}

MediaTags ReadMediaTags(const std::wstring& path) {
    MediaTags tags;
    tags.title = FileStemOf(path);

    Microsoft::WRL::ComPtr<IPropertyStore> store;
    HRESULT hr = SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT, IID_PPV_ARGS(&store));
    if (FAILED(hr) || !store) {
        return tags;
    }

    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(PKEY_Title, &value)) && value.vt == VT_LPWSTR && value.pwszVal != nullptr && value.pwszVal[0] != L'\0') {
        tags.title = value.pwszVal;
    }
    PropVariantClear(&value);

    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(PKEY_Music_Artist, &value)) && value.vt == VT_LPWSTR && value.pwszVal != nullptr) {
        tags.artist = value.pwszVal;
    }
    PropVariantClear(&value);

    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(PKEY_Media_Duration, &value))) {
        ULONGLONG duration = 0;
        if (SUCCEEDED(PropVariantToUInt64(value, &duration))) {
            tags.durationHns = static_cast<std::int64_t>(duration);
        }
    }
    PropVariantClear(&value);
    return tags;
}

std::wstring AppDataDir() {
    std::wstring base;
    PWSTR known = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &known)) && known != nullptr) {
        base = known;
        CoTaskMemFree(known);
    } else {
        wchar_t temp[MAX_PATH];
        const DWORD n = GetTempPathW(MAX_PATH, temp);
        base = n > 0 ? std::wstring(temp, n) : L".";
    }
    const std::wstring dir = base + L"\\Lumina";
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dir), ec);
    return dir;
}

bool WriteToneWav(const std::wstring& path, int seconds) {
    if (seconds < 1) {
        seconds = 1;
    }
    constexpr int kSampleRate = 44100;
    const int count = kSampleRate * seconds;
    std::vector<std::int16_t> samples(static_cast<std::size_t>(count));
    constexpr double kPi = 3.141592653589793;
    constexpr double kNotes[] = {440.0, 523.25, 659.25, 880.0};
    for (int i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / kSampleRate;
        const double freq = kNotes[(static_cast<int>(t / 0.5)) % 4];
        double local = std::fmod(t, 0.5);
        double env = 1.0;
        if (local < 0.02) {
            env = local / 0.02;
        } else if (local > 0.42) {
            env = std::max(0.0, (0.5 - local) / 0.08);
        }
        double edge = 1.0;
        if (t < 0.02) {
            edge = t / 0.02;
        } else if (t > seconds - 0.05) {
            edge = std::max(0.0, (seconds - t) / 0.05);
        }
        const double sample = (std::sin(2.0 * kPi * freq * t) * 0.55 + std::sin(4.0 * kPi * freq * t) * 0.12) * env * edge;
        int value = static_cast<int>(std::lround(sample * 32767.0));
        value = std::clamp(value, -32768, 32767);
        samples[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(value);
    }

    const std::uint32_t dataBytes = static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));
    const std::uint32_t riffSize = 36 + dataBytes;
    std::ofstream out(std::filesystem::path(path), std::ios::binary);
    if (!out) {
        return false;
    }
    auto write = [&out](const void* data, std::size_t size) { out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size)); };
    auto u16 = [&write](std::uint16_t v) { write(&v, 2); };
    auto u32 = [&write](std::uint32_t v) { write(&v, 4); };
    write("RIFF", 4);
    u32(riffSize);
    write("WAVE", 4);
    write("fmt ", 4);
    u32(16);
    u16(1);
    u16(1);
    u32(kSampleRate);
    u32(kSampleRate * 2);
    u16(2);
    u16(16);
    write("data", 4);
    u32(dataBytes);
    write(samples.data(), dataBytes);
    return static_cast<bool>(out);
}

std::vector<std::wstring> ListMediaInFolder(const std::wstring& folder, std::size_t cap, bool* truncated) {
    if (truncated != nullptr) {
        *truncated = false;
    }
    std::vector<std::wstring> files;
    std::error_code ec;
    std::filesystem::recursive_directory_iterator it(std::filesystem::path(folder),
                                                     std::filesystem::directory_options::skip_permission_denied, ec);
    const std::filesystem::recursive_directory_iterator end;
    if (ec) {
        return files;
    }
    for (; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        std::error_code fileEc;
        if (!it->is_regular_file(fileEc)) {
            continue;
        }
        std::wstring path = it->path().wstring();
        if (!IsMediaFile(path)) {
            continue;
        }
        files.push_back(std::move(path));
        if (files.size() >= cap) {
            if (truncated != nullptr) {
                *truncated = true;
            }
            break;
        }
    }
    std::sort(files.begin(), files.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    return files;
}
