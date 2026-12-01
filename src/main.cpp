#include "MainWindow.h"
#include "Player.h"
#include "Util.h"
#include "Version.h"
#include "Log.h"

#include <commctrl.h>
#include <objidl.h>
#include <shellapi.h>

#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

#include <string>
#include <vector>

int RunSelfTest(HINSTANCE instance);

namespace {

void ShowHelp() {
    MessageBoxW(nullptr,
                L"用法\n\n"
                L"Lumina.exe\n"
                L"    打开播放器，并恢复上次的播放列表。\n\n"
                L"Lumina.exe 文件或网址 ...\n"
                L"    打开这些媒体并开始播放。文件夹会展开成列表。\n"
                L"    http、https、rtsp 直接播放，ftp 先下载再播放。\n\n"
                L"Lumina.exe --self-test\n"
                L"    生成一段测试音频并确认能够播放。\n",
                kAppName, MB_OK | MB_ICONINFORMATION);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    Log::init(AppDataDir() + L"\\lumina.log");
    Log::info(std::wstring(L"启动 Lumina ") + kVersion);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool selfTest = false;
    bool help = false;
    std::vector<std::wstring> files;
    for (int i = 1; argv != nullptr && i < argc; ++i) {
        if (lstrcmpiW(argv[i], L"--self-test") == 0) {
            selfTest = true;
        } else if (lstrcmpiW(argv[i], L"--help") == 0 || lstrcmpiW(argv[i], L"-h") == 0 || lstrcmpW(argv[i], L"/?") == 0) {
            help = true;
        } else {
            files.emplace_back(argv[i]);
        }
    }
    if (argv != nullptr) {
        LocalFree(argv);
    }

    int code = 0;
    if (help) {
        ShowHelp();
    } else if (selfTest) {
        code = RunSelfTest(instance);
    } else {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token = 0;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
            MessageBoxW(nullptr, L"无法初始化图形组件。", kAppName, MB_OK | MB_ICONERROR);
            code = 1;
        } else {
            INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
            InitCommonControlsEx(&controls);
            if (!Player::startup()) {
                MessageBoxW(nullptr, L"无法初始化 Media Foundation。请确认系统组件完整。", kAppName, MB_OK | MB_ICONERROR);
                code = 1;
            } else {
                {
                    MainWindow window(instance, showCommand, std::move(files));
                    if (!window.create()) {
                        MessageBoxW(nullptr, L"无法创建窗口。", kAppName, MB_OK | MB_ICONERROR);
                        code = 1;
                    } else {
                        code = window.run();
                    }
                }
                Player::shutdownPlatform();
            }
            Gdiplus::GdiplusShutdown(token);
        }
    }

    Log::info(L"退出，代码 " + std::to_wstring(code));
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return code;
}
