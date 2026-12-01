# Lumina 播放器

这个目录里有三个播放器，都用来播音频和视频。后加的不会替换前面的。

- **Windows 版** `Lumina.exe`：C++ 和 Win32，调用系统的 Media Foundation。
- **Qt 版** `LuminaQt`：同一份源码可以在 Linux 上编译，播放交给 Qt Multimedia（系统的 GStreamer 或 FFmpeg）。
- **浏览器版** `web/`：用页面播放本地文件，也可以播放 http、https 地址。

Qt 版见 [Linux 与 Qt](docs/Linux与Qt.md)。浏览器版见 [Web 播放](docs/Web播放.md)。

## 功能

- 打开音频和视频，或一次加入整个文件夹
- 播放、暂停、停止、上一项、下一项
- 拖动进度，键盘按 5 秒或 30 秒跳转
- 音量、静音、播放速度（0.5x 到 2.0x）
- 顺序播放、单曲循环、列表循环
- 播放列表的载入、保存、拖放和右键菜单
- 全屏，播放时鼠标不动会暂时隐藏控制条
- 记住音量、循环方式、窗口位置和上次的列表
- 没有文件时，可以用「帮助 → 播放测试音」听一段生成的旋律

## 系统要求

下面是 Windows 版 `Lumina.exe`。Qt 版的依赖在 [Linux 与 Qt](docs/Linux与Qt.md)。

- Windows 10 或更高版本，64 位
- 系统里已经有对应格式的解码器

编译还需要 Visual Studio 2019 的 C++ 桌面开发组件，以及 Windows 10 SDK。

## 快速开始

已经编译好的程序在：

```text
build\Release\Lumina.exe
```

自己编译：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

脚本会生成图标、编译 Release、运行核心测试，再做一次真实的播放自检。

常用启动方式：

```text
Lumina.exe
Lumina.exe D:\Video\demo.mp4
Lumina.exe D:\Music
Lumina.exe --self-test
Lumina.exe --help
```

不带参数时，会恢复上次的播放列表，但不会自动播放。带上文件或文件夹时，会清空当前列表并开始播放第一项。

打包成可拷贝目录和 zip：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

## 能播哪些格式

取决于 Windows 当前安装的解码器，不是程序里另外捆绑了一套解码器。

| 通常可以直接播 | 说明 |
| --- | --- |
| MP4、M4V、MOV、WMV、ASF、AVI、MPEG | 视频容器。编码必须是系统能解的，常见是 H.264 |
| MP3、WAV、AAC、M4A、WMA | 常见音频 |
| MKV、WebM、FLAC、OGG | 只有安装了相应解码器才能播 |

打不开时，窗口里会写出原因。缺解码器时会提示「系统缺少对应解码器」。

## 文档

- [用户手册](docs/用户手册.md)：Windows 版怎么用、快捷键、设置放在哪、常见问题
- [Linux 与 Qt](docs/Linux与Qt.md)：Qt 版的依赖、编译、格式和快捷键
- [Web 播放](docs/Web播放.md)：浏览器版怎么打开、网址播放、格式限制
- [架构设计](docs/架构设计.md)：模块、播放管线、线程和状态
- [构建与开发](docs/构建与开发.md)：环境、目录、测试和改代码时要守的约定
- [更新记录](CHANGELOG.md)

## 目录

```text
include/          Windows 版头文件
src/              Windows 版播放器、窗口和自检
qt/               Linux / Qt 版源码
web/              浏览器版页面
resources/        Windows 版图标、清单、版本信息
tests/            不依赖播放设备的核心测试
docs/             使用和设计文档
scripts/          编译、打包、生成图标
samples/          示例音频和视频
```

设置和日志在 `%AppData%\Lumina\`。

## 许可

[MIT License](LICENSE)。
