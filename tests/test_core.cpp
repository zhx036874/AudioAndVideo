#include "Playlist.h"
#include "RemoteMedia.h"
#include "Settings.h"
#include "Util.h"

#include <cstdlib>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int gFailures = 0;

void Expect(bool condition, const char* text, int line) {
    if (!condition) {
        std::cerr << "失败 " << line << ": " << text << "\n";
        ++gFailures;
    }
}

#define CHECK(cond) Expect((cond), #cond, __LINE__)

void TestTime() {
    CHECK(FormatMediaTime(0) == L"00:00");
    CHECK(FormatMediaTime(-5) == L"00:00");
    CHECK(FormatMediaTime(10000000LL) == L"00:01");
    CHECK(FormatMediaTime(61 * 10000000LL) == L"01:01");
    CHECK(FormatMediaTime(3600 * 10000000LL) == L"1:00:00");
    CHECK(FormatMediaTime((3600 + 61) * 10000000LL) == L"1:01:01");
}

void TestFiles() {
    CHECK(IsMediaFile(L"C:\\Music\\Song.MP3"));
    CHECK(IsMediaFile(L"video.mp4"));
    CHECK(!IsMediaFile(L"notes.txt"));
    CHECK(IsPlaylistFile(L"list.M3U8"));
    CHECK(FileStemOf(L"C:\\a\\你好.wav") == L"你好");
}

void TestPlaylist() {
    Playlist playlist;
    CHECK(playlist.empty());
    playlist.add({L"a.mp3", L"甲", L"作者", 10000000LL, true});
    playlist.add({L"b.mp3", L"乙", L"", 0, false});
    playlist.add({L"c.mp3", L"丙", L"", 0, false});
    playlist.setCurrent(0);
    CHECK(playlist.next(RepeatMode::Off));
    CHECK(playlist.current() == 1);
    CHECK(playlist.next(RepeatMode::Off));
    CHECK(playlist.current() == 2);
    CHECK(!playlist.next(RepeatMode::Off));
    CHECK(playlist.current() == 2);
    CHECK(playlist.next(RepeatMode::All));
    CHECK(playlist.current() == 0);
    playlist.setCurrent(0);
    CHECK(playlist.next(RepeatMode::One));
    CHECK(playlist.current() == 0);
    CHECK(playlist.previous(RepeatMode::All));
    CHECK(playlist.current() == 2);

    playlist.setCurrent(1);
    playlist.remove(1);
    CHECK(playlist.size() == 2);
    CHECK(playlist.current() == 1);
    CHECK(playlist.at(1).title == L"丙");

    const auto path = std::filesystem::temp_directory_path() / L"lumina-playlist-test.m3u";
    CHECK(playlist.saveM3u(path.wstring()));
    Playlist loaded;
    CHECK(loaded.loadM3u(path.wstring()));
    CHECK(loaded.size() == 2);
    CHECK(loaded.at(0).title == L"作者 - 甲" || loaded.at(0).title == L"甲");
    std::filesystem::remove(path);
}

void TestSettings() {
    Settings settings;
    settings.setInt(L"window.x", -20);
    settings.setDouble(L"volume", 0.25);
    settings.setBool(L"muted", true);
    settings.setString(L"name", L"你好");
    const auto path = std::filesystem::temp_directory_path() / L"lumina-settings-test.ini";
    CHECK(settings.save(path.wstring()));
    Settings loaded;
    CHECK(loaded.load(path.wstring()));
    CHECK(loaded.getInt(L"window.x", 0) == -20);
    CHECK(std::fabs(loaded.getDouble(L"volume", 0.0) - 0.25) < 0.0001);
    CHECK(loaded.getBool(L"muted", false));
    CHECK(loaded.getString(L"name", L"") == L"你好");
    CHECK(!loaded.has(L"missing"));
    std::filesystem::remove(path);
}

void TestRemote() {
    const RemoteAddress http = ParseRemote(L" https://cdn.example.com/a/b.mp4?x=1 ");
    CHECK(http.kind == RemoteKind::Stream);
    CHECK(http.name == L"b.mp4");
    CHECK(http.raw == L"https://cdn.example.com/a/b.mp4?x=1");

    const RemoteAddress ftp = ParseRemote(L"ftp://user:p%40ss@127.0.0.1:2121/dir/song.mp3");
    CHECK(ftp.kind == RemoteKind::Ftp);
    CHECK(ftp.user == "user");
    CHECK(ftp.password == "p@ss");
    CHECK(ftp.host == "127.0.0.1");
    CHECK(ftp.port == 2121);
    CHECK(ftp.path == "/dir/song.mp3");
    CHECK(ftp.name == L"song.mp3");

    const RemoteAddress anon = ParseRemote(L"ftp://files.example/tone.wav");
    CHECK(anon.user == "anonymous");
    CHECK(anon.port == 21);
    CHECK(anon.path == "/tone.wav");
    CHECK(ParseRemote(L"C:\\a.mp3").kind == RemoteKind::None);
    CHECK(ParseRemote(L"ftps://host/a.mp3").kind == RemoteKind::None);
    CHECK(ParseRemote(L"rtsp://cam.local/live").kind == RemoteKind::Stream);

#if defined(_WIN32)
    char* rootValue = nullptr;
    std::size_t rootLength = 0;
    if (_dupenv_s(&rootValue, &rootLength, "LUMINA_FTP_ROOT") != 0 || rootValue == nullptr || rootValue[0] == '\0') {
        std::free(rootValue);
        return;
    }
    const std::string rootText(rootValue);
    std::free(rootValue);
#else
    const char* rootValue = std::getenv("LUMINA_FTP_ROOT");
    if (rootValue == nullptr || rootValue[0] == '\0') {
        return;
    }
    const std::string rootText(rootValue);
#endif
    const auto source = std::filesystem::path(rootText) / "tone.wav";
    const RemoteAddress live = ParseRemote(L"ftp://lumina:lumina@127.0.0.1:2121/tone.wav");
    FtpRequest request;
    request.address = live;
    request.destination = RemoteCachePath(live);
    std::filesystem::remove(request.destination);
    const FtpResult result = DownloadFtp(request);
    CHECK(result.ok);
    CHECK(std::filesystem::file_size(result.path) == std::filesystem::file_size(source));
}

void TestWav() {
    const auto path = std::filesystem::temp_directory_path() / L"lumina-tone-test.wav";
    CHECK(WriteToneWav(path.wstring(), 1));
    std::ifstream in(path, std::ios::binary);
    char header[12]{};
    in.read(header, 12);
    CHECK(std::string(header, 4) == "RIFF");
    CHECK(std::string(header + 8, 4) == "WAVE");
    in.close();
    std::filesystem::remove(path);
}

}  // namespace

int main() {
    TestTime();
    TestFiles();
    TestPlaylist();
    TestSettings();
    TestRemote();
    TestWav();
    if (gFailures != 0) {
        std::cerr << gFailures << " 项失败\n";
        return 1;
    }
    std::cout << "核心测试通过\n";
    return 0;
}
