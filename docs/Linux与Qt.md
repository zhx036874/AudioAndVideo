# Linux 与 Qt

`LuminaQt` 是给 Linux 用的播放器，源码在 `qt/`。它用 Qt 6 的 Widgets 做窗口，用 Qt Multimedia 播放本地音频和视频。Windows 版 `Lumina.exe` 还在，两边互不覆盖。

这台开发机是 Windows，而且没有安装 Qt，所以这里只能保证 Windows 工程仍然能配置。Linux 上的运行需要在 Linux 里编译后确认。

## 依赖

需要 Qt 6.2 或更高，组件是 Widgets、Multimedia、MultimediaWidgets。解码不在程序里，而在 Qt 选用的后端里：发行版包常见是 GStreamer，Qt 官方预编译包常见是 FFmpeg。声音还要有正在运行的 PipeWire 或 PulseAudio。

Debian / Ubuntu：

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad \
  gstreamer1.0-libav
```

Fedora：

```bash
sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtmultimedia-devel \
  gstreamer1-plugins-base gstreamer1-plugins-good gstreamer1-plugins-bad-free \
  gstreamer1-plugin-libav
```

Arch Linux：

```bash
sudo pacman -S cmake gcc qt6-base qt6-multimedia \
  gst-plugins-base gst-plugins-good gst-plugins-bad gst-libav
```

如果 Qt 装在自己的目录，配置时加上前缀，例如：

```bash
bash scripts/build-qt.sh -DCMAKE_PREFIX_PATH="$HOME/Qt/6.8.0/gcc_64"
```

## 编译和运行

在仓库根目录：

```bash
bash scripts/build-qt.sh
./build-qt/LuminaQt
./build-qt/LuminaQt samples/tone.wav
./build-qt/LuminaQt /path/to/video.mp4
./build-qt/LuminaQt --help
```

多配置生成器（例如 Ninja Multi-Config 或 Visual Studio）会把程序放在 `build-qt/Release/LuminaQt`。只编 Qt 版、不走仓库根目录时，也可以：

```bash
cmake -S qt -B build-qt -DCMAKE_BUILD_TYPE=Release
cmake --build build-qt --parallel
```

装到当前用户：

```bash
cmake --install build-qt --prefix "$HOME/.local"
```

这会放入 `bin/LuminaQt` 和 `share/applications/lumina-qt.desktop`。

Windows 上如果另外安装了 Qt 6，同一条 CMake 会多生成 `LuminaQt`，原来的 `Lumina.exe` 照旧。没装 Qt 时配置日志写「已跳过」，不是失败。

## 用法

不带参数启动时，恢复上次的播放列表，不自动播放。命令行带上文件、文件夹、`.m3u` 或网址，会换成新列表并播放第一项。文件夹最多加入 2000 个媒体文件。

「文件 → 打开网址」或 `Ctrl+U` 可以输入地址，最近 12 条会留在输入框的下拉里。`http`、`https`、`rtsp` 直接交给 Qt Multimedia。`ftp` 先用被动模式把文件下载到临时目录，再当本地文件播放。下到一半的临时文件会接着传；服务器上的文件大小没变时会复用已经下完的文件。下载进度写在对应的列表项上，控制栏上方还有一条下载条，结束时会标明下载成功或下载失败。地址写在播放列表里，临时文件不写进去。能否播下网络流，取决于系统的 GStreamer 或 FFmpeg 插件。浏览器版不能连 FTP。

窗口可以拖放文件。正在播放时，拖放只追加，不打断当前这项。视频画面如果被系统的视频窗口盖住，拖放和双击可能落不上去，这时用菜单、播放列表区域或 F11。

播放列表里双击一项开始播放，右键可以播放、移除或打开所在文件夹。在 Linux 上「打开所在位置」会打开文件所在的目录。

帮助菜单里的「播放测试音」会在临时目录写一段 4 秒的 WAV 并播放。听得到声音，就说明设备、会话服务和 Qt 音频后端是通的。

## 快捷键

| 按键 | 作用 |
| --- | --- |
| Space | 播放或暂停 |
| Ctrl+Left / Ctrl+Right | 上一项 / 下一项 |
| N | 下一项 |
| Left / Right | 后退或前进 5 秒 |
| Shift+Left / Shift+Right | 后退或前进 30 秒 |
| Up / Down | 音量加减 |
| M | 静音 |
| F 或 F11 | 全屏 |
| 滚轮 | 暂停时在画面上放大或缩小 |
| Esc | 退出全屏 |
| Ctrl+O | 打开文件 |
| Ctrl+U | 打开网址 |
| Ctrl+Shift+O | 打开文件夹 |
| Ctrl+Shift+A | 添加到当前列表 |
| Ctrl+S | 把列表另存为 m3u |
| Ctrl+L | 显示或隐藏播放列表 |
| Ctrl+Up / Ctrl+Down | 移动列表里的选中项 |
| Enter | 播放列表里选中的项 |
| Delete | 移除选中项 |
| Ctrl+. | 停止 |

上一项在播放超过 3 秒时先回到开头。单曲循环只在自然播放到结尾时生效；用「下一项」会进入列表里的后一首。列表播完后，循环关着就停住，列表循环则回到第一项。

全屏并且正在播放时，鼠标大约 2.2 秒不动，菜单和控制条会藏起来。移动鼠标就回来。

视频暂停或停在最后一帧时，可以放大这一帧。在画面上滚动滚轮，或按「放大」、菜单「视图 → 放大画面」。按钮按 2×、4×、8× 循环，滚轮最多放到 8 倍。放大后拖动画面查看其余部分。再次播放后恢复原始大小。取不出当前帧时会提示，不能放大。

「放大镜」只放大光标下的一块，播放和暂停时都可以开。圆镜跟着光标，滚轮在 2×、3×、4×、6× 之间改变倍数。再按一次就关掉。取不出画面时圆镜不会出现。

字幕支持 srt、vtt、ass。本地文件旁边如果有同名字幕，打开时会自动挂上。视图菜单里也可以另外加载，或关掉显示。

## 格式

程序按扩展名把常见音视频放进文件夹扫描，也允许在打开对话框里选「所有文件」交给 Qt 试播。能不能解开，取决于后端插件，不是程序内置了一套解码器。

| 常见情况 | 说明 |
| --- | --- |
| MP4、MKV、WebM、AVI、MOV、MP3、WAV、FLAC、OGG、AAC、M4A、Opus | 装了上面的 good / bad / libav 插件时，多数机器可以播 |
| 只有基础插件 | 可能只能播 WAV 和部分 MP4 |
| 提示无法播放 | 先看状态栏原文。多半是缺插件，或这个文件的编码后端不支持 |

速度可以在 0.5x 到 2.0x 之间选。个别后端会忽略变速，按钮上的数字仍然会记住你的选择。

## 设置放在哪

Qt 版不写 Windows 版那个 `%AppData%\Lumina`。

- Linux：配置在 `~/.config/Lumina/LuminaQt.conf`，列表在 `~/.local/share/Lumina/LuminaQt/playlist.m3u`
- 同样的 Qt 程序若编在 Windows 上：列表在 `%AppData%\Lumina\LuminaQt\playlist.m3u`，其余设置走 Qt 的注册表位置

记住的内容有音量、静音、循环、速度、列表是否展开，以及窗口位置。

## 和 Windows 版的差别

Windows 版自己建 Media Foundation 拓扑，时间单位是 100 纳秒，界面是 GDI+ 自绘。Qt 版把这些都交给 Qt：时间是毫秒，界面是 Widgets，全屏是窗口全屏。两边的列表文件可以都是 M3U，但目录分开，不会互相改对方的设置。
