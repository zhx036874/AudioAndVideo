#include "MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFont>
#include <QGuiApplication>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QTextStream>

namespace {

QIcon makeIcon() {
    QIcon icon;
    for (int size : {16, 32, 48, 256}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal inset = size * 0.08;
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#4d6bff"));
        painter.drawRoundedRect(QRectF(inset, inset, size - inset * 2, size - inset * 2),
                                 size * 0.22, size * 0.22);
        QPolygonF triangle;
        triangle << QPointF(size * 0.40, size * 0.30)
                 << QPointF(size * 0.40, size * 0.70)
                 << QPointF(size * 0.74, size * 0.50);
        painter.setBrush(Qt::white);
        painter.drawPolygon(triangle);
        icon.addPixmap(pixmap);
    }
    return icon;
}

QString helpText() {
    return QStringLiteral(
        "Lumina Qt 版\n"
        "用法: LuminaQt [文件、文件夹或网址...]\n"
        "\n"
        "不带参数时恢复上次的播放列表，不会自动播放。\n"
        "带上文件、文件夹或 m3u 时，用它们新建列表并播放第一项。\n"
        "http、https、rtsp 直接播放。ftp 先下载到临时目录再播放。\n"
        "\n"
        "能播的格式取决于系统的 Qt Multimedia 后端（Linux 上通常是 GStreamer 或 FFmpeg）。\n");
}

}  // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QGuiApplication::setOrganizationName("Lumina");
    QGuiApplication::setApplicationName("LuminaQt");
    QGuiApplication::setApplicationDisplayName("Lumina 播放器");
    QGuiApplication::setApplicationVersion("1.1.0");
    QGuiApplication::setDesktopFileName("lumina-qt");
    QGuiApplication::setWindowIcon(makeIcon());

    QFont font = app.font();
    font.setFamilies({"Microsoft YaHei UI", "Noto Sans CJK SC", "Noto Sans SC",
                      "Source Han Sans SC", "WenQuanYi Micro Hei", "PingFang SC",
                      "Segoe UI", "Sans Serif"});
    app.setFont(font);

    const QStringList raw = app.arguments();
    for (int i = 1; i < raw.size(); ++i) {
        const QString &arg = raw.at(i);
        if (arg == "--help" || arg == "-h" || arg == "/?") {
            QTextStream(stdout) << helpText();
#if defined(Q_OS_WIN)
            QMessageBox::information(nullptr, "Lumina 播放器", helpText());
#endif
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            QTextStream(stdout) << "LuminaQt 1.1.0\n";
            return 0;
        }
    }

    QCommandLineParser parser;
    parser.addPositionalArgument("路径", "文件、文件夹或 m3u 播放列表", "[路径...]");
    parser.process(app);

    MainWindow window;
    window.show();
    const QStringList paths = parser.positionalArguments();
    if (!paths.isEmpty())
        window.openPaths(paths, true);
    return app.exec();
}
