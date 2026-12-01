#include "Log.h"
#include "Messages.h"
#include "Player.h"
#include "Util.h"

#include <string>

namespace {

struct TestCtx {
    Player* player = nullptr;
    bool playing = false;
    bool paused = false;
    bool failed = false;
    bool pauseRequested = false;
    std::wstring error;
    DWORD start = 0;
    std::int64_t duration = 0;
};

void Console(const std::wstring& text) {
    Log::info(text);
    HANDLE console = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (console == INVALID_HANDLE_VALUE) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            console = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        }
    }
    if (console != INVALID_HANDLE_VALUE) {
        const std::wstring line = text + L"\r\n";
        DWORD written = 0;
        WriteConsoleW(console, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr);
        CloseHandle(console);
    }
}

LRESULT CALLBACK TestProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* ctx = reinterpret_cast<TestCtx*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_PLAYER_NOTE && ctx != nullptr && ctx->player != nullptr) {
        ctx->player->pumpNote(reinterpret_cast<void*>(lp));
        return 0;
    }
    if (msg == WM_TIMER && ctx != nullptr && ctx->player != nullptr) {
        if (!ctx->error.empty() || ctx->failed || ctx->player->state() == PlayerState::Error) {
            if (ctx->error.empty()) {
                ctx->error = ctx->player->error();
            }
            PostQuitMessage(1);
            return 0;
        }
        if (ctx->duration <= 0) {
            ctx->duration = ctx->player->duration();
        }
        if (!ctx->pauseRequested && ctx->playing && ctx->player->position() > 2000000) {
            ctx->player->pause();
            ctx->pauseRequested = true;
        }
        if (ctx->pauseRequested && (ctx->paused || ctx->player->state() == PlayerState::Paused)) {
            PostQuitMessage(0);
            return 0;
        }
        if (GetTickCount() - ctx->start > 12000) {
            PostQuitMessage(2);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int RunSelfTest(HINSTANCE instance) {
    Console(L"Lumina 自检：生成并播放一段测试音频");
    if (!Player::startup()) {
        Console(L"失败：Media Foundation 未能初始化");
        return 1;
    }

    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring wav = std::wstring(temp) + L"Lumina-selftest.wav";
    if (!WriteToneWav(wav, 4)) {
        Console(L"失败：无法写入测试 WAV");
        Player::shutdownPlatform();
        return 1;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = TestProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"LuminaSelfTest";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"LuminaSelfTest", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
    if (hwnd == nullptr) {
        Console(L"失败：无法创建自检窗口");
        Player::shutdownPlatform();
        return 1;
    }

    TestCtx ctx;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&ctx));
    Player player(hwnd);
    ctx.player = &player;
    ctx.start = GetTickCount();
    player.setListener([&ctx](const PlayerNotice& notice) {
        if (!notice.error.empty()) {
            ctx.error = notice.error;
        }
        if (notice.state == PlayerState::Playing) {
            ctx.playing = true;
        }
        if (notice.state == PlayerState::Paused) {
            ctx.paused = true;
        }
        if (notice.state == PlayerState::Error) {
            ctx.failed = true;
        }
    });
    SetTimer(hwnd, 1, 100, nullptr);

    int code = 1;
    if (!player.open(wav, true)) {
        Console(L"失败：无法打开测试音频");
        Console(player.error());
    } else {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        code = static_cast<int>(msg.wParam);
        if (code == 0) {
            if (ctx.duration > 0 && (ctx.duration < 3 * 10000000LL || ctx.duration > 6 * 10000000LL)) {
                Console(L"失败：读到的时长异常，" + FormatMediaTime(ctx.duration));
                code = 3;
            } else {
                Console(L"通过：已播放并暂停，时长 " + (ctx.duration > 0 ? FormatMediaTime(ctx.duration) : std::wstring(L"未知")));
            }
        } else if (code == 2) {
            Console(L"失败：等待播放超时。状态错误：" + player.error());
        } else {
            Console(L"失败：" + (ctx.error.empty() ? player.error() : ctx.error));
        }
    }

    player.setListener(nullptr);
    player.close();
    KillTimer(hwnd, 1);
    DestroyWindow(hwnd);
    Player::shutdownPlatform();
    return code;
}
