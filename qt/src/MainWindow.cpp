#include "MainWindow.h"

#include "FrameZoom.h"
#include "Subtitles.h"

#include <QAction>
#include <QActionGroup>
#include <QAudioOutput>
#include <QCloseEvent>
#include <QComboBox>
#include <QColor>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QEvent>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPalette>
#include <QPen>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoSink>
#include <QVideoWidget>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

const double kRates[] = {0.5, 0.75, 1.0, 1.25, 1.5, 2.0};

QString formatMs(qint64 ms) {
    if (ms < 0)
        ms = 0;
    const qint64 total = ms / 1000;
    const qint64 h = total / 3600;
    const qint64 m = (total % 3600) / 60;
    const qint64 s = total % 60;
    if (h > 0)
        return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
}

QString suffixOf(const QString &path) {
    return QFileInfo(path).suffix().toLower();
}

bool isPlaylist(const QString &path) {
    const QString suffix = suffixOf(path);
    return suffix == "m3u" || suffix == "m3u8";
}

bool looksLikeVideo(const QString &path) {
    const QString suffix = suffixOf(path);
    return suffix == "mp4" || suffix == "m4v" || suffix == "mkv" || suffix == "webm"
        || suffix == "avi" || suffix == "mov" || suffix == "wmv" || suffix == "mpg"
        || suffix == "mpeg" || suffix == "ts" || suffix == "flv" || suffix == "ogv";
}

bool isMediaFile(const QString &path) {
    if (looksLikeVideo(path))
        return true;
    const QString suffix = suffixOf(path);
    return suffix == "mp3" || suffix == "wav" || suffix == "flac" || suffix == "ogg"
        || suffix == "oga" || suffix == "aac" || suffix == "m4a" || suffix == "wma"
        || suffix == "opus" || suffix == "aif" || suffix == "aiff";
}

void append16(QFile &file, quint16 value) {
    char bytes[2] = {char(value & 0xff), char((value >> 8) & 0xff)};
    file.write(bytes, 2);
}

void append32(QFile &file, quint32 value) {
    char bytes[4] = {char(value & 0xff), char((value >> 8) & 0xff),
                     char((value >> 16) & 0xff), char((value >> 24) & 0xff)};
    file.write(bytes, 4);
}

bool writeToneWav(const QString &path, int seconds) {
    const int rate = 44100;
    const int frames = rate * seconds;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const quint32 dataBytes = quint32(frames * 2);
    file.write("RIFF", 4);
    append32(file, 36 + dataBytes);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    append32(file, 16);
    append16(file, 1);
    append16(file, 1);
    append32(file, quint32(rate));
    append32(file, quint32(rate * 2));
    append16(file, 2);
    append16(file, 16);
    file.write("data", 4);
    append32(file, dataBytes);
    const double notes[] = {440.0, 523.25, 659.25, 880.0};
    for (int i = 0; i < frames; ++i) {
        const double t = double(i) / double(rate);
        const int note = qMin(3, int(t));
        const double local = t - note;
        const double env = qMax(0.0, qMin(qMin(local * 20.0, (1.0 - local) * 20.0), 1.0));
        const double sample = std::sin(2.0 * 3.141592653589793 * notes[note] * t) * 0.3 * env;
        const int pcm = int(std::clamp(sample, -1.0, 1.0) * 32767.0);
        append16(file, quint16(qint16(pcm)));
    }
    return true;
}

QString appStyle() {
    return QStringLiteral(
        "QMainWindow, QWidget#root, QWidget#header, QWidget#controls, QWidget#panel {"
        "  background:#12141a; color:#e7ebf3; }"
        "QLabel#title { color:#f4f6fb; font-size:16px; font-weight:600; }"
        "QLabel#status { color:#9aa3b5; }"
        "QLabel#time { color:#c5d2ff; }"
        "QListWidget { background:#1a1d27; border:none; color:#e7ebf3; outline:none; }"
        "QListWidget::item { padding:8px 12px; }"
        "QListWidget::item:selected { background:#2c3550; }"
        "QPushButton { background:#262b38; color:#e7ebf3; border:1px solid #343a4a;"
        "  border-radius:6px; padding:6px 12px; }"
        "QPushButton:hover { background:#32384a; }"
        "QPushButton:pressed { background:#3d4458; }"
        "QPushButton#play { background:#4d6bff; border:none; color:white; padding:6px 18px; }"
        "QPushButton#play:hover { background:#6280ff; }"
        "QSlider::groove:horizontal { height:6px; background:#2c3140; border-radius:3px; }"
        "QSlider::sub-page:horizontal { background:#7c9cff; border-radius:3px; }"
        "QSlider::handle:horizontal { background:#f4f6fb; width:14px; margin:-5px 0; border-radius:7px; }"
        "QMenuBar { background:#12141a; color:#e7ebf3; }"
        "QMenuBar::item:selected { background:#2c3550; }"
        "QMenu { background:#1c2030; color:#e7ebf3; border:1px solid #343a4a; }"
        "QMenu::item:selected { background:#3a4670; }"
        "QWidget#download { background:#171a22; border-top:1px solid #2c3142; }"
        "QLabel#downloadState { color:#9eb6ff; font-weight:600; }"
        "QProgressBar { background:#2c3140; border:none; border-radius:3px; }"
        "QProgressBar::chunk { background:#7c9cff; border-radius:3px; }"
        "QSplitter::handle { background:#232838; }");
}

QString DownloadAmount(qint64 bytes) {
    if (bytes < 0)
        bytes = 0;
    if (bytes < 1024)
        return QString::number(bytes) + " B";
    if (bytes < 1024 * 1024)
        return QString::number(bytes / 1024) + " KB";
    return QString::number(bytes / 1048576.0, 'f', 1) + " MB";
}

}  // namespace

class StageView : public QWidget {
public:
    explicit StageView(QWidget *parent = nullptr) : QWidget(parent) {}

    void setIdle(bool idle) {
        idle_ = idle;
        update();
    }
    void setCaption(const QString &title, const QString &artist) {
        title_ = title;
        artist_ = artist;
        update();
    }
    void setProgress(double progress) {
        progress_ = std::clamp(progress, 0.0, 1.0);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), QColor("#101218"));
        const int side = qBound(96, int(qMin(width(), height()) * 0.36), 240);
        const QRectF ring(width() / 2.0 - side / 2.0, height() / 2.0 - side / 2.0 - 20, side, side);
        QPen track(QColor("#2a3144"), 10);
        track.setCapStyle(Qt::RoundCap);
        painter.setPen(track);
        painter.drawEllipse(ring);
        if (!idle_ && progress_ > 0.0) {
            QPen accent(QColor("#7c9cff"), 10);
            accent.setCapStyle(Qt::RoundCap);
            painter.setPen(accent);
            painter.drawArc(ring, 90 * 16, int(-progress_ * 360 * 16));
        }
        painter.setPen(QColor("#f4f6fb"));
        QFont titleFont = font();
        titleFont.setPointSize(titleFont.pointSize() + 4);
        titleFont.setBold(true);
        painter.setFont(titleFont);
        const QRect titleRect(32, int(ring.bottom()) + 18, width() - 64, 34);
        painter.drawText(titleRect, Qt::AlignHCenter | Qt::AlignTop, title_.isEmpty() ? "Lumina" : title_);
        painter.setPen(QColor("#9aa3b5"));
        painter.setFont(font());
        painter.drawText(titleRect.adjusted(0, 32, 0, 48),
                         Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, artist_);
    }

private:
    bool idle_ = true;
    QString title_;
    QString artist_;
    double progress_ = 0;
};

class PauseZoomView : public QWidget {
public:
    explicit PauseZoomView(QWidget *parent = nullptr) : QWidget(parent) {
        setMouseTracking(true);
        setAutoFillBackground(true);
        QPalette palette = this->palette();
        palette.setColor(QPalette::Window, QColor("#101218"));
        setPalette(palette);
    }

    void setImage(const QImage &image) {
        image_ = image;
        update();
    }
    const QImage &image() const { return image_; }
    const FrameZoom &view() const { return view_; }
    void setView(const FrameZoom &view) {
        view_ = Normalized(view);
        setCursor(view_.active() ? Qt::OpenHandCursor : Qt::ArrowCursor);
        update();
    }

    std::function<void(const FrameZoom &)> onViewChanged;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#101218"));
        if (image_.isNull())
            return;
        const QRectF source(view_.left * image_.width(), view_.top * image_.height(),
                            view_.width() * image_.width(), view_.height() * image_.height());
        const PictureFit fit = FitContain(width(), height(), float(source.width()), float(source.height()));
        painter.drawImage(QRectF(fit.x, fit.y, fit.w, fit.h), image_, source);
    }

    void wheelEvent(QWheelEvent *event) override {
        if (image_.isNull())
            return;
        const int steps = event->angleDelta().y() / 120;
        if (steps == 0)
            return;
        float nx = 0.f;
        float ny = 0.f;
        const QPointF pos = event->position();
        if (!PictureCursor(width(), height(), image_.width(), image_.height(), float(pos.x()), float(pos.y()), nx, ny))
            return;
        setView(ZoomAt(view_, view_.zoom * std::pow(1.25f, float(steps)), nx, ny));
        if (onViewChanged)
            onViewChanged(view_);
        event->accept();
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && view_.active()) {
            dragging_ = true;
            dragPos_ = event->position();
            dragView_ = view_;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (!dragging_) {
            QWidget::mouseMoveEvent(event);
            return;
        }
        const PictureFit fit = FitContain(width(), height(), image_.width(), image_.height());
        if (fit.w <= 1.f || fit.h <= 1.f)
            return;
        const QPointF delta = event->position() - dragPos_;
        setView(PanBy(dragView_, float(-delta.x() / fit.w * dragView_.width()),
                      float(-delta.y() / fit.h * dragView_.height())));
        if (onViewChanged)
            onViewChanged(view_);
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (dragging_ && event->button() == Qt::LeftButton) {
            dragging_ = false;
            setCursor(view_.active() ? Qt::OpenHandCursor : Qt::ArrowCursor);
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

private:
    QImage image_;
    FrameZoom view_{};
    FrameZoom dragView_{};
    bool dragging_ = false;
    QPointF dragPos_;
};

class LoupeGlass : public QWidget {
public:
    explicit LoupeGlass(QWidget *parent = nullptr)
        : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowStaysOnTopHint) {
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFixedSize(168, 168);
    }

    void showSample(const QImage &image, const LensSample &sample, const QPoint &globalCenter) {
        if (!image.isNull())
            image_ = image;
        sample_ = sample;
        move(globalCenter.x() - width() / 2, globalCenter.y() - height() / 2);
        show();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF bounds = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#101218"));
        painter.drawEllipse(bounds);
        if (!image_.isNull()) {
            QPainterPath clip;
            clip.addEllipse(bounds.adjusted(3, 3, -3, -3));
            painter.setClipPath(clip);
            const float srcW = sample_.spanX * image_.width();
            const float srcH = sample_.spanY * image_.height();
            const float srcX = sample_.centerX * image_.width() - srcW / 2.f;
            const float srcY = sample_.centerY * image_.height() - srcH / 2.f;
            painter.drawImage(bounds.adjusted(3, 3, -3, -3), image_, QRectF(srcX, srcY, srcW, srcH));
            painter.setClipping(false);
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor("#d7e0ff"), 3));
        painter.drawEllipse(bounds);
    }

private:
    QImage image_;
    LensSample sample_{};
};

namespace {

QPushButton *makeButton(const QString &text, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    player_ = new QMediaPlayer(this);
    audio_ = new QAudioOutput(this);
    player_->setAudioOutput(audio_);
    audio_->setVolume(0.8f);
    buildUi();
    player_->setVideoOutput(video_);
    buildMenus();
    connectPlayer();
    loadSettings();
    loadSavedPlaylist();
    lastActivity_ = QDateTime::currentMSecsSinceEpoch();
    lastCursor_ = QCursor::pos();
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::onChromeTick);
    timer->start(200);
}

class SubtitleBanner : public QWidget {
public:
    explicit SubtitleBanner(QWidget *parent)
        : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowStaysOnTopHint) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_NoSystemBackground);
        hide();
    }

    void showOver(const QString &text, const QRect &video) {
        if (text.isEmpty() || video.width() < 40 || video.height() < 40) {
            text_.clear();
            placed_ = {};
            hide();
            return;
        }
        const bool textChanged = text != text_;
        text_ = text;
        const bool moved = !placed_.isValid() || qAbs(video.x() - placed_.x()) > 1 || qAbs(video.y() - placed_.y()) > 1
                           || qAbs(video.width() - placed_.width()) > 1 || qAbs(video.height() - placed_.height()) > 1;
        if (moved || !isVisible()) {
            placed_ = video;
            setGeometry(video);
            show();
            raise();
        }
        if (textChanged || moved)
            update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        if (text_.isEmpty())
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QFont font = painter.font();
        font.setPixelSize(22);
        font.setWeight(QFont::DemiBold);
        painter.setFont(font);
        const QRect bounds = rect().adjusted(16, 0, -16, -18);
        const int flags = Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWordWrap;
        painter.setPen(QColor(0, 0, 0, 220));
        for (int dx = -2; dx <= 2; dx += 2) {
            for (int dy = -2; dy <= 2; dy += 2) {
                if (dx != 0 || dy != 0)
                    painter.drawText(bounds.translated(dx, dy), flags, text_);
            }
        }
        painter.setPen(Qt::white);
        painter.drawText(bounds, flags, text_);
    }

private:
    QString text_;
    QRect placed_;
};

void MainWindow::buildUi() {
    setStyleSheet(appStyle());
    setWindowTitle("Lumina 播放器");
    setMinimumSize(860, 520);
    resize(1180, 740);
    setAcceptDrops(true);

    auto *root = new QWidget(this);
    root->setObjectName("root");
    auto *layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *accent = new QWidget(root);
    accent->setFixedHeight(3);
    accent->setStyleSheet("background:#7c9cff;");
    layout->addWidget(accent);

    header_ = new QWidget(root);
    header_->setObjectName("header");
    auto *headerLayout = new QVBoxLayout(header_);
    headerLayout->setContentsMargins(20, 14, 20, 10);
    titleLabel_ = new QLabel("Lumina", header_);
    titleLabel_->setObjectName("title");
    statusLabel_ = new QLabel(header_);
    statusLabel_->setObjectName("status");
    headerLayout->addWidget(titleLabel_);
    headerLayout->addWidget(statusLabel_);
    layout->addWidget(header_);

    auto *split = new QSplitter(Qt::Horizontal, root);
    split->setChildrenCollapsible(false);
    stack_ = new QStackedWidget(split);
    stack_->setMinimumWidth(360);
    video_ = new QVideoWidget(stack_);
    video_->setAspectRatioMode(Qt::KeepAspectRatio);
    QPalette videoPalette = video_->palette();
    videoPalette.setColor(QPalette::Window, QColor("#101218"));
    video_->setPalette(videoPalette);
    video_->setAutoFillBackground(true);
    stage_ = new StageView(stack_);
    zoomView_ = new PauseZoomView(stack_);
    zoomView_->onViewChanged = [this](const FrameZoom &view) {
        if (!view.active()) {
            resetPauseZoom();
            setStatus("已恢复原始画面");
            return;
        }
        if (zoomButton_ != nullptr)
            zoomButton_->setText(QString::number(view.zoom, 'f', 1) + "×");
        setStatus(QString("已放大 %1× · 拖动查看，播放后恢复").arg(double(view.zoom), 0, 'f', 1));
    };
    stack_->addWidget(video_);
    stack_->addWidget(stage_);
    stack_->addWidget(zoomView_);
    stack_->setCurrentWidget(stage_);
    subtitleBanner_ = new SubtitleBanner(this);

    listPanel_ = new QWidget(split);
    listPanel_->setObjectName("panel");
    listPanel_->setMinimumWidth(240);
    auto *listLayout = new QVBoxLayout(listPanel_);
    listLayout->setContentsMargins(0, 8, 0, 0);
    listLayout->setSpacing(0);
    auto *listTitle = new QLabel("播放列表", listPanel_);
    listTitle->setObjectName("status");
    listTitle->setContentsMargins(12, 4, 12, 8);
    list_ = new QListWidget(listPanel_);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    list_->setUniformItemSizes(true);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    listLayout->addWidget(listTitle);
    listLayout->addWidget(list_);
    split->addWidget(stack_);
    split->addWidget(listPanel_);
    split->setStretchFactor(0, 1);
    split->setSizes({820, 320});
    layout->addWidget(split, 1);

    downloadBar_ = new QWidget(root);
    downloadBar_->setObjectName("download");
    auto *downloadLayout = new QVBoxLayout(downloadBar_);
    downloadLayout->setContentsMargins(16, 8, 16, 8);
    downloadLayout->setSpacing(4);
    auto *downloadRow = new QHBoxLayout();
    downloadTitle_ = new QLabel("FTP 下载", downloadBar_);
    downloadTitle_->setObjectName("title");
    downloadState_ = new QLabel("正在连接…", downloadBar_);
    downloadState_->setObjectName("downloadState");
    downloadRow->addWidget(downloadTitle_, 1);
    downloadRow->addWidget(downloadState_);
    downloadDetail_ = new QLabel("正在连接服务器", downloadBar_);
    downloadDetail_->setObjectName("status");
    downloadProgress_ = new QProgressBar(downloadBar_);
    downloadProgress_->setRange(0, 1000);
    downloadProgress_->setValue(0);
    downloadProgress_->setTextVisible(false);
    downloadProgress_->setFixedHeight(6);
    downloadLayout->addLayout(downloadRow);
    downloadLayout->addWidget(downloadDetail_);
    downloadLayout->addWidget(downloadProgress_);
    downloadBar_->hide();
    layout->addWidget(downloadBar_);

    controls_ = new QWidget(root);
    controls_->setObjectName("controls");
    auto *controlsLayout = new QVBoxLayout(controls_);
    controlsLayout->setContentsMargins(16, 8, 16, 14);
    controlsLayout->setSpacing(8);
    auto *seekRow = new QHBoxLayout();
    positionLabel_ = new QLabel("00:00", controls_);
    durationLabel_ = new QLabel("00:00", controls_);
    positionLabel_->setObjectName("time");
    durationLabel_->setObjectName("time");
    seek_ = new QSlider(Qt::Horizontal, controls_);
    seek_->setRange(0, 10000);
    seek_->setFocusPolicy(Qt::NoFocus);
    seek_->setEnabled(false);
    seekRow->addWidget(positionLabel_);
    seekRow->addWidget(seek_, 1);
    seekRow->addWidget(durationLabel_);
    controlsLayout->addLayout(seekRow);

    auto *buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto *previousButton = makeButton("上一项", controls_);
    playButton_ = makeButton("播放", controls_);
    playButton_->setObjectName("play");
    auto *nextButton = makeButton("下一项", controls_);
    auto *stopButton = makeButton("停止", controls_);
    buttons->addWidget(previousButton);
    buttons->addWidget(playButton_);
    buttons->addWidget(nextButton);
    buttons->addWidget(stopButton);
    buttons->addSpacing(12);
    muteButton_ = makeButton("静音", controls_);
    buttons->addWidget(muteButton_);
    volume_ = new QSlider(Qt::Horizontal, controls_);
    volume_->setRange(0, 100);
    volume_->setValue(80);
    volume_->setFixedWidth(120);
    volume_->setFocusPolicy(Qt::NoFocus);
    buttons->addWidget(volume_);
    buttons->addSpacing(12);
    rateButton_ = makeButton("1.00x", controls_);
    loopButton_ = makeButton("循环关", controls_);
    buttons->addWidget(rateButton_);
    buttons->addWidget(loopButton_);
    zoomButton_ = makeButton("放大", controls_);
    loupeButton_ = makeButton("放大镜", controls_);
    buttons->addWidget(zoomButton_);
    buttons->addWidget(loupeButton_);
    buttons->addStretch(1);
    auto *fullButton = makeButton("全屏", controls_);
    buttons->addWidget(fullButton);
    controlsLayout->addLayout(buttons);
    layout->addWidget(controls_);

    setCentralWidget(root);

    connect(previousButton, &QPushButton::clicked, this, &MainWindow::playPrevious);
    connect(playButton_, &QPushButton::clicked, this, &MainWindow::togglePlay);
    connect(nextButton, &QPushButton::clicked, this, &MainWindow::playNext);
    connect(stopButton, &QPushButton::clicked, this, [this] {
        player_->stop();
        player_->setPosition(0);
        setStatus("已停止");
        updateClock();
    });
    connect(muteButton_, &QPushButton::clicked, this, &MainWindow::toggleMute);
    connect(rateButton_, &QPushButton::clicked, this, [this] { setRateIndex((rateIndex_ + 1) % 6); });
    connect(loopButton_, &QPushButton::clicked, this, [this] {
        if (repeat_ == Repeat::Off)
            setRepeat(Repeat::One);
        else if (repeat_ == Repeat::One)
            setRepeat(Repeat::All);
        else
            setRepeat(Repeat::Off);
    });
    connect(fullButton, &QPushButton::clicked, this, &MainWindow::toggleFullscreen);
    connect(zoomButton_, &QPushButton::clicked, this, &MainWindow::stepPauseZoom);
    connect(loupeButton_, &QPushButton::clicked, this, &MainWindow::toggleLoupe);
    loupe_ = new LoupeGlass(this);
    loupe_->hide();
    loupeTimer_ = new QTimer(this);
    connect(loupeTimer_, &QTimer::timeout, this, &MainWindow::updateLoupe);

    for (QWidget *widget : {static_cast<QWidget *>(stack_), static_cast<QWidget *>(video_),
                            static_cast<QWidget *>(zoomView_), static_cast<QWidget *>(stage_),
                            static_cast<QWidget *>(list_),
                            listPanel_, header_, controls_, root}) {
        widget->setAcceptDrops(true);
        widget->installEventFilter(this);
    }
    installEventFilter(this);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState) { placeSubtitle(); });

    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        playIndex(list_->row(item));
    });
    connect(list_, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (list_->itemAt(pos) == nullptr)
            return;
        QMenu menu(this);
        menu.addAction("播放", this, [this] { playIndex(list_->currentRow()); });
        menu.addAction("从列表移除", this, &MainWindow::removeSelected);
        menu.addAction("打开所在位置", this, &MainWindow::revealSelected);
        menu.exec(list_->viewport()->mapToGlobal(pos));
    });
    connect(seek_, &QSlider::sliderPressed, this, [this] { seeking_ = true; });
    connect(seek_, &QSlider::sliderReleased, this, [this] {
        seeking_ = false;
        const qint64 duration = player_->duration();
        if (duration > 0)
            player_->setPosition(qint64(seek_->value()) * duration / 10000);
    });
    connect(seek_, &QSlider::sliderMoved, this, [this](int value) {
        const qint64 duration = player_->duration();
        if (duration > 0)
            positionLabel_->setText(formatMs(qint64(value) * duration / 10000));
    });
    connect(volume_, &QSlider::valueChanged, this, [this](int value) {
        audio_->setVolume(value / 100.0f);
        if (value > 0 && audio_->isMuted())
            audio_->setMuted(false);
        refreshTransport();
    });
    connect(volume_, &QSlider::sliderReleased, this, [this] { saveSettings(); });
    showIdle();
}

void MainWindow::buildMenus() {
    auto *fileMenu = menuBar()->addMenu("文件");
    auto *open = fileMenu->addAction("打开…");
    open->setShortcut(QKeySequence::Open);
    connect(open, &QAction::triggered, this, [this] {
        const QString filter =
            "媒体文件 (*.mp4 *.m4v *.mkv *.webm *.avi *.mov *.wmv *.mpg *.mpeg *.ts *.flv "
            "*.mp3 *.wav *.flac *.ogg *.oga *.aac *.m4a *.wma *.opus *.aif *.aiff *.m3u *.m3u8);;"
            "所有文件 (*.*)";
        QSettings settings;
        const QStringList files = QFileDialog::getOpenFileNames(
            this, "打开", settings.value("lastDir", QDir::homePath()).toString(), filter);
        if (files.isEmpty())
            return;
        settings.setValue("lastDir", QFileInfo(files.first()).absolutePath());
        openPaths(files, true);
    });
    auto *openDir = fileMenu->addAction("打开文件夹…");
    openDir->setShortcut(QKeySequence("Ctrl+Shift+O"));
    connect(openDir, &QAction::triggered, this, [this] {
        QSettings settings;
        const QString dir = QFileDialog::getExistingDirectory(
            this, "打开文件夹", settings.value("lastDir", QDir::homePath()).toString());
        if (dir.isEmpty())
            return;
        settings.setValue("lastDir", dir);
        openPaths({dir}, true);
    });
    auto *openUrl = fileMenu->addAction("打开网址…");
    openUrl->setShortcut(QKeySequence("Ctrl+U"));
    connect(openUrl, &QAction::triggered, this, &MainWindow::promptRemote);
    auto *add = fileMenu->addAction("添加到列表…");
    add->setShortcut(QKeySequence("Ctrl+Shift+A"));
    connect(add, &QAction::triggered, this, [this] {
        QSettings settings;
        const QString filter =
            "媒体文件 (*.mp4 *.m4v *.mkv *.webm *.avi *.mov *.wmv *.mpg *.mpeg *.ts *.flv "
            "*.mp3 *.wav *.flac *.ogg *.oga *.aac *.m4a *.wma *.opus *.aif *.aiff);;"
            "所有文件 (*.*)";
        const QStringList files = QFileDialog::getOpenFileNames(
            this, "添加到列表", settings.value("lastDir", QDir::homePath()).toString(), filter);
        if (files.isEmpty())
            return;
        settings.setValue("lastDir", QFileInfo(files.first()).absolutePath());
        openPaths(files, false);
    });
    fileMenu->addSeparator();
    auto *load = fileMenu->addAction("载入播放列表…");
    load->setShortcut(QKeySequence("Ctrl+Shift+L"));
    connect(load, &QAction::triggered, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, "载入播放列表", QDir::homePath(), "播放列表 (*.m3u *.m3u8)");
        if (!path.isEmpty())
            openPaths({path}, true);
    });
    auto *save = fileMenu->addAction("保存播放列表…");
    save->setShortcut(QKeySequence::Save);
    connect(save, &QAction::triggered, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, "保存播放列表", QDir::homePath() + "/playlist.m3u", "播放列表 (*.m3u)");
        if (path.isEmpty())
            return;
        if (!writeM3u(path))
            setStatus("无法保存播放列表", true);
        else
            setStatus("已保存播放列表");
    });
    auto *clear = fileMenu->addAction("清空列表");
    connect(clear, &QAction::triggered, this, &MainWindow::clearPlaylist);
    fileMenu->addSeparator();
    auto *quit = fileMenu->addAction("退出");
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QWidget::close);

    auto *playMenu = menuBar()->addMenu("播放");
    auto *toggle = playMenu->addAction("播放/暂停");
    toggle->setShortcuts({QKeySequence(Qt::Key_Space), QKeySequence(Qt::Key_MediaTogglePlayPause),
                          QKeySequence(Qt::Key_MediaPlay)});
    connect(toggle, &QAction::triggered, this, &MainWindow::togglePlay);
    addAction(toggle);
    auto *stop = playMenu->addAction("停止");
    stop->setShortcuts({QKeySequence(Qt::Key_MediaStop), QKeySequence("Ctrl+.")});
    connect(stop, &QAction::triggered, this, [this] {
        player_->stop();
        player_->setPosition(0);
        setStatus("已停止");
        updateClock();
    });
    addAction(stop);
    auto *previous = playMenu->addAction("上一项");
    previous->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Left), QKeySequence(Qt::Key_MediaPrevious)});
    connect(previous, &QAction::triggered, this, &MainWindow::playPrevious);
    addAction(previous);
    auto *next = playMenu->addAction("下一项");
    next->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Right), QKeySequence(Qt::Key_N),
                        QKeySequence(Qt::Key_MediaNext)});
    connect(next, &QAction::triggered, this, &MainWindow::playNext);
    addAction(next);
    playMenu->addSeparator();
    auto *back = playMenu->addAction("后退 5 秒");
    back->setShortcut(QKeySequence(Qt::Key_Left));
    connect(back, &QAction::triggered, this, [this] { seekBy(-5000); });
    addAction(back);
    auto *forward = playMenu->addAction("前进 5 秒");
    forward->setShortcut(QKeySequence(Qt::Key_Right));
    connect(forward, &QAction::triggered, this, [this] { seekBy(5000); });
    addAction(forward);
    auto *backLong = playMenu->addAction("后退 30 秒");
    backLong->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Left));
    connect(backLong, &QAction::triggered, this, [this] { seekBy(-30000); });
    addAction(backLong);
    auto *forwardLong = playMenu->addAction("前进 30 秒");
    forwardLong->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Right));
    connect(forwardLong, &QAction::triggered, this, [this] { seekBy(30000); });
    addAction(forwardLong);
    auto *mute = playMenu->addAction("静音");
    mute->setShortcut(QKeySequence(Qt::Key_M));
    connect(mute, &QAction::triggered, this, &MainWindow::toggleMute);
    addAction(mute);
    auto *volumeUp = playMenu->addAction("音量增加");
    volumeUp->setShortcut(QKeySequence(Qt::Key_Up));
    connect(volumeUp, &QAction::triggered, this, [this] { changeVolume(5); });
    addAction(volumeUp);
    auto *volumeDown = playMenu->addAction("音量减小");
    volumeDown->setShortcut(QKeySequence(Qt::Key_Down));
    connect(volumeDown, &QAction::triggered, this, [this] { changeVolume(-5); });
    addAction(volumeDown);
    auto *listUp = new QAction(this);
    listUp->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Up));
    connect(listUp, &QAction::triggered, this, [this] {
        if (list_->count() == 0)
            return;
        const int row = list_->currentRow();
        list_->setCurrentRow(row <= 0 ? 0 : row - 1);
    });
    addAction(listUp);
    auto *listDown = new QAction(this);
    listDown->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Down));
    connect(listDown, &QAction::triggered, this, [this] {
        if (list_->count() == 0)
            return;
        const int row = list_->currentRow();
        list_->setCurrentRow(row < 0 ? 0 : qMin(row + 1, list_->count() - 1));
    });
    addAction(listDown);
    auto *playRow = new QAction(this);
    playRow->setShortcuts({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    connect(playRow, &QAction::triggered, this, [this] {
        if (list_->hasFocus() && list_->currentRow() >= 0)
            playIndex(list_->currentRow());
    });
    addAction(playRow);

    auto *speedMenu = playMenu->addMenu("速度");
    rateGroup_ = new QActionGroup(this);
    for (int i = 0; i < 6; ++i) {
        auto *action = speedMenu->addAction(QString::number(kRates[i], 'f', 2) + "x");
        action->setCheckable(true);
        action->setData(i);
        rateGroup_->addAction(action);
        if (i == rateIndex_)
            action->setChecked(true);
        connect(action, &QAction::triggered, this, [this, i] { setRateIndex(i); });
    }
    auto *loopMenu = playMenu->addMenu("循环");
    auto *loopGroup = new QActionGroup(this);
    loopOff_ = loopMenu->addAction("不循环");
    loopOne_ = loopMenu->addAction("单曲循环");
    loopAll_ = loopMenu->addAction("列表循环");
    for (QAction *action : {loopOff_, loopOne_, loopAll_}) {
        action->setCheckable(true);
        loopGroup->addAction(action);
    }
    loopOff_->setChecked(true);
    connect(loopOff_, &QAction::triggered, this, [this] { setRepeat(Repeat::Off); });
    connect(loopOne_, &QAction::triggered, this, [this] { setRepeat(Repeat::One); });
    connect(loopAll_, &QAction::triggered, this, [this] { setRepeat(Repeat::All); });

    auto *remove = new QAction("移除选中", this);
    remove->setShortcut(QKeySequence::Delete);
    connect(remove, &QAction::triggered, this, &MainWindow::removeSelected);
    addAction(remove);
    playMenu->addSeparator();
    playMenu->addAction(remove);

    auto *viewMenu = menuBar()->addMenu("视图");
    listAction_ = viewMenu->addAction("播放列表");
    listAction_->setCheckable(true);
    listAction_->setChecked(true);
    listAction_->setShortcut(QKeySequence("Ctrl+L"));
    connect(listAction_, &QAction::toggled, this, [this](bool on) {
        listWanted_ = on;
        if (!chromeHidden_)
            listPanel_->setVisible(on);
        saveSettings();
    });
    auto *full = viewMenu->addAction("全屏");
    full->setShortcuts({QKeySequence(Qt::Key_F11), QKeySequence(Qt::Key_F)});
    connect(full, &QAction::triggered, this, &MainWindow::toggleFullscreen);
    addAction(full);
    auto *zoom = viewMenu->addAction("放大画面");
    connect(zoom, &QAction::triggered, this, &MainWindow::stepPauseZoom);
    auto *loupe = viewMenu->addAction("放大镜");
    connect(loupe, &QAction::triggered, this, &MainWindow::toggleLoupe);
    viewMenu->addSeparator();
    auto *loadSubtitle = viewMenu->addAction("加载字幕…");
    connect(loadSubtitle, &QAction::triggered, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, "加载字幕", QString(),
                                                          "字幕 (*.srt *.vtt *.ass *.ssa);;所有文件 (*.*)");
        if (!path.isEmpty())
            loadSubtitleFile(path, true);
    });
    subtitleAction_ = viewMenu->addAction("显示字幕");
    subtitleAction_->setCheckable(true);
    subtitleAction_->setChecked(true);
    connect(subtitleAction_, &QAction::toggled, this, [this](bool on) {
        subtitlesOn_ = on;
        placeSubtitle();
        setStatus(on ? "字幕已显示" : "字幕已关闭");
    });
    auto *leave = new QAction(this);
    leave->setShortcut(QKeySequence(Qt::Key_Escape));
    connect(leave, &QAction::triggered, this, [this] {
        if (isFullScreen())
            toggleFullscreen();
    });
    addAction(leave);

    auto *helpMenu = menuBar()->addMenu("帮助");
    auto *keys = helpMenu->addAction("快捷键");
    keys->setShortcut(QKeySequence(Qt::Key_F1));
    connect(keys, &QAction::triggered, this, &MainWindow::showShortcuts);
    addAction(keys);
    helpMenu->addAction("播放测试音", this, &MainWindow::playTestTone);
    helpMenu->addAction("关于", this, [this] {
        QMessageBox::about(this, "关于 Lumina",
                           "Lumina Qt 版 1.1.0\n\n"
                           "用 Qt Multimedia 播放本地音频和视频，同一份源码可以在 Linux 上编译。\n"
                           "实际能播的编码取决于系统的 GStreamer 或 FFmpeg 插件。\n\n"
                           "Windows 上的 Media Foundation 版本仍然是 Lumina.exe，两套程序互不替换。");
    });
}

void MainWindow::connectPlayer() {
    connect(player_, &QMediaPlayer::positionChanged, this, [this](qint64) { updateClock(); });
    connect(player_, &QMediaPlayer::durationChanged, this, [this](qint64) { updateClock(); });
    connect(player_, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) {
        refreshTransport();
        if (state == QMediaPlayer::PlayingState) {
            resetPauseZoom();
            setStatus("正在播放");
        } else if (state == QMediaPlayer::StoppedState) {
            resetPauseZoom();
        } else if (state == QMediaPlayer::PausedState) {
            setStatus(player_->hasVideo() ? "已暂停 · 滚轮或「放大」可以放大这一帧" : "已暂停");
        }
    });
    connect(player_, &QMediaPlayer::positionChanged, this, [this](qint64) {
        if (zoomView_ == nullptr || stack_->currentWidget() != zoomView_)
            return;
        if (player_->playbackState() == QMediaPlayer::PlayingState)
            return;
        const QImage image = grabPausedFrame();
        if (!image.isNull())
            zoomView_->setImage(image);
    });
    connect(player_, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
            player_->setPlaybackRate(currentRate());
            applyMetadata();
        } else if (status == QMediaPlayer::EndOfMedia) {
            const int token = token_;
            QTimer::singleShot(0, this, [this, token] {
                if (token != token_)
                    return;
                handleEnded();
            });
        } else if (status == QMediaPlayer::InvalidMedia) {
            const QString text = player_->errorString();
            setStatus(text.isEmpty() ? "无法播放该文件" : text, true);
        }
    });
    connect(player_, &QMediaPlayer::metaDataChanged, this, [this] { applyMetadata(); });
    connect(player_, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &text) {
        setStatus(text.isEmpty() ? "无法播放该文件" : text, true);
    });
}

void MainWindow::loadSettings() {
    QSettings settings;
    volume_->setValue(qBound(0, settings.value("volume", 80).toInt(), 100));
    audio_->setMuted(settings.value("muted", false).toBool());
    const int repeat = settings.value("repeat", 0).toInt();
    if (repeat == int(Repeat::One))
        repeat_ = Repeat::One;
    else if (repeat == int(Repeat::All))
        repeat_ = Repeat::All;
    else
        repeat_ = Repeat::Off;
    rateIndex_ = qBound(0, settings.value("rate", 2).toInt(), 5);
    listWanted_ = settings.value("playlist", true).toBool();
    restoreGeometry(settings.value("geometry").toByteArray());
    if (width() < 860 || height() < 520)
        resize(1180, 740);
    listAction_->setChecked(listWanted_);
    listPanel_->setVisible(listWanted_);
    loopOff_->setChecked(repeat_ == Repeat::Off);
    loopOne_->setChecked(repeat_ == Repeat::One);
    loopAll_->setChecked(repeat_ == Repeat::All);
    if (rateGroup_ != nullptr && rateIndex_ < rateGroup_->actions().size())
        rateGroup_->actions().at(rateIndex_)->setChecked(true);
    player_->setPlaybackRate(currentRate());
    refreshTransport();
}

void MainWindow::saveSettings() {
    QSettings settings;
    settings.setValue("volume", volume_->value());
    settings.setValue("muted", audio_->isMuted());
    settings.setValue("repeat", int(repeat_));
    settings.setValue("rate", rateIndex_);
    settings.setValue("playlist", listWanted_);
    settings.setValue("geometry", saveGeometry());
}

void MainWindow::loadSavedPlaylist() {
    const QString path = dataDir() + "/playlist.m3u";
    if (!QFileInfo::exists(path)) {
        showIdle();
        return;
    }
    collectPath(path, nullptr);
    rebuildList();
    if (items_.isEmpty())
        showIdle();
    else
        setStatus(QString("已恢复 %1 项").arg(items_.size()));
}

void MainWindow::savePlaylist() {
    QDir().mkpath(dataDir());
    writeM3u(dataDir() + "/playlist.m3u");
}

bool MainWindow::writeM3u(const QString &path) const {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QString body = "#EXTM3U\n";
    for (const Item &item : items_) {
        const qint64 seconds = item.durationMs > 0 ? item.durationMs / 1000 : -1;
        body += QString("#EXTINF:%1,%2\n").arg(seconds).arg(displayName(item));
        body += item.path + "\n";
    }
    file.write("\xEF\xBB\xBF");
    file.write(body.toUtf8());
    return true;
}

void MainWindow::openPaths(const QStringList &paths, bool replace) {
    if (paths.isEmpty())
        return;
    if (replace) {
        ++token_;
        remoteToken_ = token_;
        stopRemote();
        player_->stop();
        player_->setSource(QUrl());
        items_.clear();
        current_ = -1;
    }
    const int firstNew = items_.size();
    bool truncated = false;
    for (const QString &path : paths)
        collectPath(path, &truncated);
    rebuildList();
    if (truncated)
        setStatus("文件夹里的媒体超过 2000 个，只加入了前 2000 个");
    else if (firstNew == items_.size())
        setStatus("没有可播放的文件", true);
    const bool playing = player_->playbackState() == QMediaPlayer::PlayingState;
    if (firstNew < items_.size() && (replace || !playing))
        playIndex(firstNew);
    else if (items_.isEmpty())
        showIdle();
    savePlaylist();
}

void MainWindow::collectPath(const QString &raw, bool *truncated) {
    if (IsRemoteAddress(raw.toStdWString())) {
        addItem(raw.trimmed());
        rememberRemote(raw.trimmed());
        return;
    }
    const QFileInfo info(raw);
    if (!info.exists()) {
        setStatus("找不到：" + raw, true);
        return;
    }
    if (info.isDir()) {
        QStringList found;
        QDirIterator it(info.absoluteFilePath(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            if (!isMediaFile(file))
                continue;
            if (found.size() >= 2000) {
                if (truncated != nullptr)
                    *truncated = true;
                break;
            }
            found << QFileInfo(file).absoluteFilePath();
        }
        found.sort(Qt::CaseInsensitive);
        for (const QString &file : found)
            addItem(file);
        return;
    }
    if (isPlaylist(info.filePath())) {
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            setStatus("无法读取播放列表", true);
            return;
        }
        QString text = QString::fromUtf8(file.readAll());
        if (text.startsWith(QChar(0xFEFF)))
            text.remove(0, 1);
        text.replace("\r\n", "\n");
        text.replace('\r', '\n');
        const QDir base = info.absoluteDir();
        QString pendingTitle;
        const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
        for (QString line : lines) {
            line = line.trimmed();
            if (line.startsWith("#EXTINF:", Qt::CaseInsensitive)) {
                pendingTitle = line.section(',', 1).trimmed();
                continue;
            }
            if (line.startsWith('#'))
                continue;
            QString media = line;
            if (IsRemoteAddress(media.toStdWString())) {
                addItem(media, pendingTitle);
                pendingTitle.clear();
                continue;
            }
            if (QFileInfo(media).isRelative())
                media = base.filePath(media);
            addItem(QFileInfo(media).absoluteFilePath(), pendingTitle);
            pendingTitle.clear();
        }
        return;
    }
    addItem(info.absoluteFilePath());
}

void MainWindow::addItem(const QString &path, const QString &title) {
    Item item;
    const RemoteAddress remote = ParseRemote(path.toStdWString());
    if (remote.kind != RemoteKind::None) {
        item.path = QString::fromStdWString(remote.raw);
        item.title = title.isEmpty() ? QString::fromStdWString(remote.name) : title;
    } else {
        item.path = QFileInfo(path).absoluteFilePath();
        item.title = title.isEmpty() ? QFileInfo(path).completeBaseName() : title;
    }
    items_.push_back(item);
}

void MainWindow::rebuildList() {
    list_->clear();
    for (const Item &item : items_) {
        auto *row = new QListWidgetItem(rowText(item));
        row->setToolTip(item.path);
        list_->addItem(row);
    }
    markRows();
    if (current_ >= 0 && current_ < list_->count())
        list_->setCurrentRow(current_);
}

void MainWindow::markRows() {
    for (int i = 0; i < list_->count(); ++i) {
        QListWidgetItem *item = list_->item(i);
        QFont rowFont = list_->font();
        rowFont.setBold(i == current_);
        item->setFont(rowFont);
        item->setForeground(i == current_ ? QColor("#c5d2ff") : QColor("#e7ebf3"));
    }
}

void MainWindow::playIndex(int index) {
    if (index < 0 || index >= items_.size())
        return;
    resetPauseZoom();
    ++token_;
    remoteToken_ = token_;
    stopRemote();
    current_ = index;
    const Item &item = items_.at(index);
    titleLabel_->setText(displayName(item));
    setWindowTitle(displayName(item) + " — Lumina");
    setStatus("正在打开…");
    stage_->setIdle(false);
    stage_->setCaption(item.title, item.artist);
    stage_->setProgress(0);
    updatePicture();
    markRows();
    list_->setCurrentRow(index);
    for (int i = 0; i < items_.size(); ++i) {
        if (items_.at(i).downloadGot >= 0)
            clearDownload(i);
    }
    hideDownloadBar();
    clearSubtitles();
    if (IsFtpAddress(item.path.toStdWString())) {
        setStatus("正在从 FTP 下载…");
        startFtp(index);
        return;
    }
    if (!IsRemoteAddress(item.path.toStdWString()))
        attachSidecar(item.path);
    player_->setSource(sourceFor(item.path));
    player_->setPlaybackRate(currentRate());
    player_->play();
}

void MainWindow::togglePlay() {
    if (player_->playbackState() == QMediaPlayer::PlayingState) {
        player_->pause();
        return;
    }
    resetPauseZoom();
    if (player_->playbackState() == QMediaPlayer::PausedState) {
        player_->play();
        return;
    }
    if (current_ >= 0 && current_ < items_.size()) {
        if (player_->duration() > 0 && player_->position() + 500 >= player_->duration())
            player_->setPosition(0);
        player_->play();
        return;
    }
    if (!items_.isEmpty())
        playIndex(list_->currentRow() >= 0 ? list_->currentRow() : 0);
}

void MainWindow::playPrevious() {
    if (items_.isEmpty())
        return;
    if (current_ < 0) {
        playIndex(0);
        return;
    }
    if (player_->position() > 3000) {
        player_->setPosition(0);
        if (player_->playbackState() != QMediaPlayer::PlayingState)
            player_->play();
        return;
    }
    if (current_ == 0) {
        if (repeat_ == Repeat::All)
            playIndex(items_.size() - 1);
        else
            player_->setPosition(0);
        return;
    }
    playIndex(current_ - 1);
}

void MainWindow::playNext() {
    if (items_.isEmpty())
        return;
    if (current_ < 0 || current_ + 1 >= items_.size()) {
        if (repeat_ == Repeat::All || current_ < 0)
            playIndex(0);
        return;
    }
    playIndex(current_ + 1);
}

void MainWindow::handleEnded() {
    if (current_ < 0 || items_.isEmpty())
        return;
    if (player_->duration() <= 0 || player_->position() + 800 < player_->duration())
        return;
    if (repeat_ == Repeat::One) {
        player_->setPosition(0);
        player_->play();
        return;
    }
    if (current_ + 1 < items_.size() || repeat_ == Repeat::All) {
        playNext();
        return;
    }
    setStatus("播放结束");
}

void MainWindow::seekBy(qint64 deltaMs) {
    const qint64 duration = player_->duration();
    if (duration <= 0)
        return;
    const qint64 next = std::clamp(player_->position() + deltaMs, qint64(0), duration);
    player_->setPosition(next);
}

void MainWindow::setRateIndex(int index) {
    if (index < 0 || index > 5 || index == rateIndex_) {
        refreshTransport();
        return;
    }
    rateIndex_ = index;
    player_->setPlaybackRate(currentRate());
    if (rateGroup_ != nullptr && index < rateGroup_->actions().size()) {
        QSignalBlocker blocker(rateGroup_);
        rateGroup_->actions().at(index)->setChecked(true);
    }
    refreshTransport();
    saveSettings();
}

void MainWindow::setRepeat(Repeat mode) {
    if (mode == repeat_) {
        refreshTransport();
        return;
    }
    repeat_ = mode;
    QSignalBlocker blockOff(loopOff_);
    QSignalBlocker blockOne(loopOne_);
    QSignalBlocker blockAll(loopAll_);
    loopOff_->setChecked(mode == Repeat::Off);
    loopOne_->setChecked(mode == Repeat::One);
    loopAll_->setChecked(mode == Repeat::All);
    refreshTransport();
    saveSettings();
}

void MainWindow::toggleMute() {
    audio_->setMuted(!audio_->isMuted());
    refreshTransport();
    saveSettings();
}

void MainWindow::changeVolume(int delta) {
    const int value = qBound(0, volume_->value() + delta, 100);
    volume_->setValue(value);
    saveSettings();
}

void MainWindow::removeSelected() {
    const int row = list_->currentRow();
    if (row < 0 || row >= items_.size())
        return;
    const bool removingCurrent = row == current_;
    items_.removeAt(row);
    if (current_ > row)
        --current_;
    else if (removingCurrent)
        current_ = -1;
    rebuildList();
    if (removingCurrent) {
        if (items_.isEmpty()) {
            ++token_;
            player_->stop();
            player_->setSource(QUrl());
            showIdle();
        } else {
            playIndex(qMin(row, items_.size() - 1));
        }
    } else if (current_ >= 0) {
        markRows();
        list_->setCurrentRow(current_);
    }
    savePlaylist();
}

void MainWindow::clearPlaylist() {
    ++token_;
    player_->stop();
    player_->setSource(QUrl());
    items_.clear();
    current_ = -1;
    rebuildList();
    showIdle();
    savePlaylist();
}

void MainWindow::revealSelected() {
    const int row = list_->currentRow();
    if (row < 0 || row >= items_.size())
        return;
    const QString path = items_.at(row).path;
    if (IsRemoteAddress(path.toStdWString())) {
        setStatus("这是网络地址，没有本地文件夹", true);
        return;
    }
#if defined(Q_OS_WIN)
    QProcess::startDetached("explorer.exe", {QString("/select,\"%1\"").arg(QDir::toNativeSeparators(path))});
#elif defined(Q_OS_MACOS)
    QProcess::startDetached("open", {"-R", path});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

bool MainWindow::canPauseZoom() const {
    if (player_ == nullptr || !player_->hasVideo())
        return false;
    if (player_->playbackState() == QMediaPlayer::PausedState)
        return true;
    return player_->mediaStatus() == QMediaPlayer::EndOfMedia
        && player_->playbackState() != QMediaPlayer::PlayingState;
}

QImage MainWindow::grabPausedFrame() const {
    QVideoSink *sink = player_ == nullptr ? nullptr : player_->videoSink();
    if (sink == nullptr)
        return {};
    const QVideoFrame frame = sink->videoFrame();
    if (!frame.isValid())
        return {};
    return frame.toImage();
}

void MainWindow::resetPauseZoom() {
    if (zoomView_ == nullptr)
        return;
    const bool showing = stack_->currentWidget() == zoomView_;
    zoomView_->setView({});
    zoomView_->setImage(QImage());
    if (zoomButton_ != nullptr)
        zoomButton_->setText("放大");
    if (!showing)
        return;
    stack_->setCurrentWidget(stage_);
    updatePicture();
}

void MainWindow::setPauseZoom(const FrameZoom &view, int attempt) {
    if (!canPauseZoom()) {
        if (attempt == 0)
            setStatus("先暂停，再放大这一帧");
        return;
    }
    const FrameZoom next = Normalized(view);
    if (!next.active()) {
        resetPauseZoom();
        setStatus("已恢复原始画面");
        return;
    }
    if (zoomView_->image().isNull()) {
        const QImage image = grabPausedFrame();
        if (image.isNull()) {
            if (attempt < 4) {
                QTimer::singleShot(40, this, [this, view, attempt] { setPauseZoom(view, attempt + 1); });
                return;
            }
            setStatus("这一帧取不出来，没法放大", true);
            return;
        }
        zoomView_->setImage(image);
    }
    zoomView_->setView(next);
    stack_->setCurrentWidget(zoomView_);
    if (zoomButton_ != nullptr)
        zoomButton_->setText(QString::number(next.zoom, 'f', 1) + "×");
    setStatus(QString("已放大 %1× · 拖动查看，播放后恢复").arg(double(next.zoom), 0, 'f', 1));
}

void MainWindow::toggleLoupe() {
    const bool picture = player_ != nullptr && player_->hasVideo();
    if (!loupeOn_ && !picture) {
        setStatus("先打开一段视频，再使用放大镜");
        return;
    }
    loupeOn_ = !loupeOn_;
    if (loupeButton_ != nullptr)
        loupeButton_->setText(loupeOn_ ? QString::number(loupeZoom_, 'f', 0) + "×镜" : "放大镜");
    if (!loupeOn_) {
        if (loupe_ != nullptr)
            loupe_->hide();
        if (loupeTimer_ != nullptr)
            loupeTimer_->stop();
        setStatus("已关闭放大镜");
        return;
    }
    if (loupeTimer_ != nullptr)
        loupeTimer_->start(40);
    setStatus(QString("放大镜 %1×，在画面上移动，滚轮改倍数").arg(loupeZoom_, 0, 'f', 0));
    updateLoupe();
}

void MainWindow::setLoupeZoom(float zoom) {
    loupeZoom_ = NextLoupeZoom(zoom, 0);
    if (loupeButton_ != nullptr && loupeOn_)
        loupeButton_->setText(QString::number(loupeZoom_, 'f', 0) + "×镜");
    setStatus(QString("放大镜 %1×").arg(loupeZoom_, 0, 'f', 0));
    updateLoupe();
}

void MainWindow::updateLoupe() {
    if (!loupeOn_ || loupe_ == nullptr || player_ == nullptr) {
        if (loupe_ != nullptr)
            loupe_->hide();
        return;
    }
    QWidget *surface = nullptr;
    QImage image;
    FrameZoom view;
    if (stack_->currentWidget() == zoomView_ && !zoomView_->image().isNull()) {
        surface = zoomView_;
        image = zoomView_->image();
        view = zoomView_->view();
    } else if (stack_->currentWidget() == video_ && player_->hasVideo()) {
        surface = video_;
        image = grabPausedFrame();
    } else {
        loupe_->hide();
        return;
    }
    if (image.isNull() || view.width() <= 0.f) {
        loupe_->hide();
        return;
    }
    const QPoint global = QCursor::pos();
    const QPointF local = surface->mapFromGlobal(global);
    float nx = 0.f;
    float ny = 0.f;
    if (!PictureCursor(surface->width(), surface->height(), float(image.width()), float(image.height()),
                       float(local.x()), float(local.y()), nx, ny)) {
        loupe_->hide();
        return;
    }
    const float fullX = view.left + nx * view.width();
    const float fullY = view.top + ny * view.height();
    const PictureFit fit = FitContain(surface->width(), surface->height(), float(image.width()), float(image.height()));
    const LensSample sample = LensAt(fullX, fullY, float(loupe_->width()), loupeZoom_, fit.w / view.width(), fit.h / view.height());
    loupe_->showSample(image, sample, global);
}

void MainWindow::stepPauseZoom() {
    if (!canPauseZoom()) {
        setStatus("先暂停，再放大这一帧");
        return;
    }
    const FrameZoom current = stack_->currentWidget() == zoomView_ ? zoomView_->view() : FrameZoom{};
    float target = 2.f;
    if (current.zoom >= 7.f)
        target = 1.f;
    else if (current.zoom >= 3.5f)
        target = 8.f;
    else if (current.zoom >= 1.5f)
        target = 4.f;
    setPauseZoom(ZoomAt(current, target, 0.5f, 0.5f));
}

void MainWindow::toggleFullscreen() {
    if (isFullScreen()) {
        showNormal();
        chromeHidden_ = false;
        setChromeVisible(true);
    } else {
        showFullScreen();
        noteActivity();
    }
}

void MainWindow::setChromeVisible(bool visible) {
    header_->setVisible(visible);
    controls_->setVisible(visible);
    menuBar()->setVisible(visible);
    listPanel_->setVisible(visible && listWanted_);
    chromeHidden_ = isFullScreen() && !visible;
    if (!isFullScreen() || visible)
        unsetCursor();
    else
        setCursor(Qt::BlankCursor);
}

void MainWindow::noteActivity() {
    lastActivity_ = QDateTime::currentMSecsSinceEpoch();
    if (chromeHidden_)
        setChromeVisible(true);
}

void MainWindow::onChromeTick() {
    if (!isFullScreen())
        return;
    const QPoint cursor = QCursor::pos();
    if (cursor != lastCursor_) {
        lastCursor_ = cursor;
        noteActivity();
    }
    const bool playing = player_->playbackState() == QMediaPlayer::PlayingState;
    const bool idle = QDateTime::currentMSecsSinceEpoch() - lastActivity_ > 2200;
    const bool hide = playing && idle && !seeking_;
    if (hide != chromeHidden_)
        setChromeVisible(!hide);
}

void MainWindow::applyMetadata() {
    if (current_ < 0 || current_ >= items_.size())
        return;
    Item &item = items_[current_];
    const QMediaMetaData meta = player_->metaData();
    const QString title = meta.value(QMediaMetaData::Title).toString();
    QString artist = meta.value(QMediaMetaData::AlbumArtist).toString();
    if (artist.isEmpty())
        artist = meta.value(QMediaMetaData::Author).toString();
    if (artist.isEmpty()) {
        const QVariant contributors = meta.value(QMediaMetaData::ContributingArtist);
        artist = contributors.toString();
        if (artist.isEmpty())
            artist = contributors.toStringList().join(", ");
    }
    if (!title.isEmpty())
        item.title = title;
    if (!artist.isEmpty())
        item.artist = artist;
    if (player_->duration() > 0)
        item.durationMs = player_->duration();
    titleLabel_->setText(displayName(item));
    setWindowTitle(displayName(item) + " — Lumina");
    stage_->setCaption(item.title, item.artist);
    if (QListWidgetItem *row = list_->item(current_))
        row->setText(rowText(item));
    updatePicture();
}

void MainWindow::updatePicture() {
    if (zoomView_ != nullptr && stack_->currentWidget() == zoomView_)
        return;
    bool video = current_ >= 0 && current_ < items_.size() && looksLikeVideo(items_.at(current_).path);
    const QSize resolution = player_->metaData().value(QMediaMetaData::Resolution).toSize();
    if (resolution.width() > 0 && resolution.height() > 0)
        video = true;
    stack_->setCurrentWidget(video ? static_cast<QWidget *>(video_) : static_cast<QWidget *>(stage_));
}

void MainWindow::updateClock() {
    const qint64 duration = player_->duration();
    const qint64 position = player_->position();
    durationLabel_->setText(formatMs(duration));
    if (!seeking_) {
        positionLabel_->setText(formatMs(position));
        seek_->setValue(duration > 0 ? int(position * 10000 / duration) : 0);
    }
    seek_->setEnabled(duration > 0);
    if (stack_->currentWidget() == stage_)
        stage_->setProgress(duration > 0 ? double(position) / double(duration) : 0);
    if (current_ >= 0 && current_ < items_.size() && duration > 0 && items_[current_].durationMs != duration) {
        items_[current_].durationMs = duration;
        if (QListWidgetItem *row = list_->item(current_))
            row->setText(rowText(items_[current_]));
    }
    placeSubtitle();
}

void MainWindow::clearSubtitles() {
    subtitles_ = {};
    if (subtitleBanner_ != nullptr)
        static_cast<SubtitleBanner *>(subtitleBanner_)->showOver(QString(), QRect());
}

void MainWindow::loadSubtitleFile(const QString &path, bool announce) {
    SubtitleFile file;
    std::wstring error;
    if (!LoadSubtitles(path.toStdWString(), &file, &error)) {
        setStatus(QString::fromStdWString(error.empty() ? L"无法读取字幕" : error), true);
        return;
    }
    subtitles_ = std::move(file);
    subtitlesOn_ = true;
    if (subtitleAction_ != nullptr && !subtitleAction_->isChecked()) {
        QSignalBlocker block(subtitleAction_);
        subtitleAction_->setChecked(true);
    }
    placeSubtitle();
    if (announce)
        setStatus(QString("已加载 %1 条字幕").arg(subtitles_.cues.size()));
}

void MainWindow::attachSidecar(const QString &mediaPath) {
    const std::wstring path = FindSidecarSubtitle(mediaPath.toStdWString());
    if (!path.empty())
        loadSubtitleFile(QString::fromStdWString(path), true);
}

void MainWindow::placeSubtitle() {
    auto *banner = static_cast<SubtitleBanner *>(subtitleBanner_);
    if (banner == nullptr || stack_ == nullptr)
        return;
    const bool show = subtitlesOn_ && !subtitles_.cues.empty() && player_ != nullptr && stack_->isVisible()
                      && !isMinimized() && QGuiApplication::applicationState() == Qt::ApplicationActive;
    const QString text = show ? QString::fromStdWString(subtitles_.textAt(player_->position())) : QString();
    banner->showOver(text, QRect(stack_->mapToGlobal(QPoint(0, 0)), stack_->size()));
}

void MainWindow::showIdle() {
    clearSubtitles();
    resetPauseZoom();
    if (loupeOn_) {
        loupeOn_ = false;
        if (loupe_ != nullptr)
            loupe_->hide();
        if (loupeTimer_ != nullptr)
            loupeTimer_->stop();
        if (loupeButton_ != nullptr)
            loupeButton_->setText("放大镜");
    }
    setWindowTitle("Lumina 播放器");
    titleLabel_->setText("Lumina");
    setStatus("把音视频拖进来，或按 Ctrl+O 打开");
    stage_->setIdle(true);
    stage_->setCaption("尚未播放", "支持本地音频和视频");
    stage_->setProgress(0);
    stack_->setCurrentWidget(stage_);
    positionLabel_->setText("00:00");
    durationLabel_->setText("00:00");
    seek_->setValue(0);
    seek_->setEnabled(false);
    if (playButton_ != nullptr)
        playButton_->setText("播放");
}

void MainWindow::setStatus(const QString &text, bool error) {
    statusLabel_->setText(text);
    statusLabel_->setStyleSheet(error ? "color:#ff8d8d;" : "color:#9aa3b5;");
}

void MainWindow::playTestTone() {
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                             .filePath("LuminaQt-tone.wav");
    if (!writeToneWav(path, 4)) {
        setStatus("写不出测试音", true);
        return;
    }
    ++token_;
    player_->stop();
    items_.clear();
    current_ = -1;
    addItem(path, "测试音");
    items_.last().artist = "Lumina";
    items_.last().durationMs = 4000;
    rebuildList();
    playIndex(0);
    savePlaylist();
}

void MainWindow::showShortcuts() {
    QMessageBox::information(this, "快捷键",
                             "Space    播放或暂停\n"
                             "Ctrl+Left / Ctrl+Right    上一项 / 下一项\n"
                             "N    下一项\n"
                             "Left / Right    后退或前进 5 秒\n"
                             "Shift+Left / Shift+Right    30 秒\n"
                             "Up / Down    音量\n"
                             "M    静音\n"
                             "F 或 F11    全屏\n"
                             "Esc    退出全屏\n"
                             "暂停后滚轮    放大当前画面，滚回去可还原\n"
                             "放大后拖动    查看画面其他位置\n"
                             "放大按钮      2×、4×、8× 后回到原始大小\n"
                             "放大镜        只放大光标下的一块，滚轮改倍数\n"
                             "Ctrl+O    打开\n"
                             "Ctrl+U    打开网址\n"
                             "Ctrl+Shift+O    打开文件夹\n"
                             "Ctrl+Shift+A    添加到列表\n"
                             "Ctrl+S    保存列表\n"
                             "Ctrl+L    显示或隐藏列表\n"
                             "Ctrl+Up / Ctrl+Down    移动列表选中项\n"
                             "Enter    播放列表里选中的项\n"
                             "Delete    移除选中项\n"
                             "Ctrl+.    停止\n"
                             "双击画面或音频区域也可以全屏。有的视频画面会吃掉鼠标点击，那时用 F11。");
}

QString MainWindow::displayName(const Item &item) const {
    if (!item.artist.isEmpty())
        return item.artist + " — " + item.title;
    return item.title;
}

QString MainWindow::rowText(const Item &item) const {
    QString text = displayName(item);
    if (item.downloadGot >= 0) {
        if (item.downloadTotal > 0) {
            qint64 percent = item.downloadGot * 100 / item.downloadTotal;
            if (percent > 100)
                percent = 100;
            text += QString("    %1%").arg(percent);
        } else {
            text += QString("    %1 KB").arg(item.downloadGot / 1024);
        }
    } else if (item.durationMs > 0) {
        text += "    " + formatMs(item.durationMs);
    }
    return text;
}

QString MainWindow::dataDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

double MainWindow::currentRate() const {
    return kRates[qBound(0, rateIndex_, 5)];
}

void MainWindow::refreshTransport() {
    rateButton_->setText(QString::number(currentRate(), 'f', 2) + "x");
    if (repeat_ == Repeat::One)
        loopButton_->setText("单曲循环");
    else if (repeat_ == Repeat::All)
        loopButton_->setText("列表循环");
    else
        loopButton_->setText("循环关");
    muteButton_->setText(audio_->isMuted() ? "取消静音" : "静音");
    playButton_->setText(player_->playbackState() == QMediaPlayer::PlayingState ? "暂停" : "播放");
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveSettings();
    savePlaylist();
    ++token_;
    remoteAlive_->store(false);
    stopRemote();
    player_->stop();
    QMainWindow::closeEvent(event);
}

MainWindow::~MainWindow() {
    remoteAlive_->store(false);
    stopRemote();
}

QStringList MainWindow::urlHistory() const {
    QSettings settings;
    QStringList items = settings.value("urlHistory").toStringList();
    auto pushUnique = [&items](const QString &url) {
        const QString text = url.trimmed();
        if (text.isEmpty() || !IsRemoteAddress(text.toStdWString()))
            return;
        for (const QString &item : items) {
            if (item.compare(text, Qt::CaseInsensitive) == 0)
                return;
        }
        if (items.size() < 12)
            items.push_back(text);
    };
    const QStringList saved = items;
    items.clear();
    for (const QString &item : saved)
        pushUnique(item);
    for (const Item &item : items_)
        pushUnique(item.path);
    return items;
}

void MainWindow::rememberRemote(const QString &text) {
    const RemoteAddress remote = ParseRemote(text.trimmed().toStdWString());
    if (remote.kind == RemoteKind::None)
        return;
    const QString url = QString::fromStdWString(remote.raw);
    QStringList history = urlHistory();
    for (int i = history.size() - 1; i >= 0; --i) {
        if (history.at(i).compare(url, Qt::CaseInsensitive) == 0)
            history.removeAt(i);
    }
    history.prepend(url);
    while (history.size() > 12)
        history.removeLast();
    QSettings settings;
    settings.setValue("urlHistory", history);
}

void MainWindow::promptRemote() {
    QDialog dialog(this);
    dialog.setWindowTitle("打开网址");
    dialog.setMinimumWidth(520);
    auto *layout = new QVBoxLayout(&dialog);
    auto *hint = new QLabel("http、https、rtsp 直接播放。ftp 先下载到临时目录再播放。最近 12 条地址会留在这里。示例不会写进输入框。", &dialog);
    hint->setWordWrap(true);
    auto *edit = new QComboBox(&dialog);
    edit->setEditable(true);
    edit->setInsertPolicy(QComboBox::NoInsert);
    edit->setCompleter(nullptr);
    edit->addItems(urlHistory());
    edit->setCurrentText(edit->count() > 0 ? edit->itemText(0) : QString());
    edit->lineEdit()->setPlaceholderText("粘贴完整地址");
    auto *buttons = new QHBoxLayout;
    auto *play = new QPushButton("打开并播放", &dialog);
    auto *add = new QPushButton("加入列表", &dialog);
    auto *cancel = new QPushButton("取消", &dialog);
    buttons->addWidget(play);
    buttons->addWidget(add);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    layout->addWidget(hint);
    layout->addWidget(edit);
    layout->addLayout(buttons);
    int action = 0;
    connect(play, &QPushButton::clicked, &dialog, [&] { action = 1; dialog.accept(); });
    connect(add, &QPushButton::clicked, &dialog, [&] { action = 2; dialog.accept(); });
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    edit->setFocus();
    if (dialog.exec() != QDialog::Accepted || action == 0)
        return;
    openRemote(edit->currentText(), action == 1);
}

void MainWindow::openRemote(const QString &text, bool replace) {
    QString cleaned = text.trimmed();
    const QString sampleHead = QStringLiteral("https://example.com/video.");
    if (cleaned.startsWith(sampleHead) && cleaned.endsWith(QStringLiteral("mp4")))
        cleaned = cleaned.mid(sampleHead.size(), cleaned.size() - sampleHead.size() - 3).trimmed();
    const RemoteAddress remote = ParseRemote(cleaned.toStdWString());
    if (remote.kind == RemoteKind::None) {
        setStatus("只支持 http、https、rtsp 和 ftp 地址", true);
        return;
    }
    if (remote.kind == RemoteKind::Ftp && (remote.path.empty() || remote.path == "/")) {
        setStatus("FTP 地址需要包含文件路径", true);
        return;
    }
    rememberRemote(QString::fromStdWString(remote.raw));
    if (replace) {
        ++token_;
        remoteToken_ = token_;
        stopRemote();
        player_->stop();
        player_->setSource(QUrl());
        items_.clear();
        current_ = -1;
    }
    const bool playing = player_->playbackState() == QMediaPlayer::PlayingState;
    const int index = items_.size();
    addItem(QString::fromStdWString(remote.raw));
    rebuildList();
    if (replace || !playing)
        playIndex(index);
    else
        setStatus("已加入列表");
    savePlaylist();
}

void MainWindow::stopRemote() {
    remoteCancel_.trip();
    if (remoteThread_.joinable())
        remoteThread_.join();
}

void MainWindow::noteDownload(int index, qint64 got, qint64 total) {
    if (index < 0 || index >= items_.size())
        return;
    items_[index].downloadGot = got;
    items_[index].downloadTotal = total;
    if (QListWidgetItem *row = list_->item(index))
        row->setText(rowText(items_.at(index)));
}

void MainWindow::clearDownload(int index) {
    if (index < 0 || index >= items_.size() || items_.at(index).downloadGot < 0)
        return;
    items_[index].downloadGot = -1;
    items_[index].downloadTotal = -1;
    if (QListWidgetItem *row = list_->item(index))
        row->setText(rowText(items_.at(index)));
}

void MainWindow::showDownloadBar(const QString &name) {
    ++downloadSerial_;
    downloadTitle_->setText(name.isEmpty() ? "FTP 下载" : name);
    downloadState_->setText("正在连接…");
    downloadState_->setStyleSheet("color:#9eb6ff;");
    downloadDetail_->setText("正在连接服务器");
    downloadDetail_->setStyleSheet("color:#9aa3b5;");
    downloadProgress_->setValue(0);
    downloadBar_->show();
}

void MainWindow::updateDownloadBar(qint64 got, qint64 total) {
    if (downloadBar_ == nullptr || !downloadBar_->isVisible())
        showDownloadBar(downloadTitle_->text());
    QString detail;
    if (total > 0) {
        int percent = static_cast<int>(got * 100 / total);
        if (percent > 100)
            percent = 100;
        downloadState_->setText(QString("%1%").arg(percent));
        downloadProgress_->setValue(percent * 10);
        detail = DownloadAmount(got) + " / " + DownloadAmount(total);
    } else {
        downloadState_->setText("下载中");
        downloadProgress_->setValue(0);
        detail = "已下载 " + DownloadAmount(got);
    }
    downloadState_->setStyleSheet("color:#9eb6ff;");
    downloadDetail_->setText(detail);
    downloadDetail_->setStyleSheet("color:#9aa3b5;");
}

void MainWindow::finishDownloadBar(bool ok, const QString &message) {
    const int serial = ++downloadSerial_;
    downloadBar_->show();
    if (ok) {
        downloadState_->setText("下载成功");
        downloadState_->setStyleSheet("color:#8ee0a8;");
        downloadDetail_->setText(message.isEmpty() ? "文件已保存，正在打开" : message);
        downloadDetail_->setStyleSheet("color:#9aa3b5;");
        downloadProgress_->setValue(1000);
    } else {
        downloadState_->setText("下载失败");
        downloadState_->setStyleSheet("color:#ff8d8d;");
        downloadDetail_->setText(message.isEmpty() ? "FTP 下载失败" : message);
        downloadDetail_->setStyleSheet("color:#ff8d8d;");
    }
    QTimer::singleShot(ok ? 5000 : 8000, this, [this, serial] {
        if (serial == downloadSerial_)
            downloadBar_->hide();
    });
}

void MainWindow::hideDownloadBar() {
    ++downloadSerial_;
    if (downloadBar_ != nullptr)
        downloadBar_->hide();
}

void MainWindow::startFtp(int index) {
    if (index < 0 || index >= items_.size())
        return;
    const int token = remoteToken_;
    const auto alive = remoteAlive_;
    const RemoteAddress address = ParseRemote(items_.at(index).path.toStdWString());
    remoteCancel_.reset();
    noteDownload(index, 0, -1);
    showDownloadBar(items_.at(index).title);
    remoteThread_ = std::thread([this, alive, token, index, address] {
        FtpRequest request;
        request.address = address;
        request.destination = RemoteCachePath(address);
        request.cancel = &remoteCancel_;
        request.progress = [this, alive, token, index](std::int64_t got, std::int64_t total) {
            QMetaObject::invokeMethod(this, [this, alive, token, index, got, total] {
                if (!alive->load() || token != remoteToken_)
                    return;
                noteDownload(index, got, total);
                updateDownloadBar(got, total);
                QString text = QString("正在下载 %1 KB").arg(got / 1024);
                if (total > 0)
                    text += QString(" / %1 KB").arg(total / 1024);
                setStatus(text);
            }, Qt::QueuedConnection);
        };
        const FtpResult result = DownloadFtp(request);
        const QString local = QString::fromStdWString(result.path.wstring());
        const QString error = QString::fromStdWString(result.error);
        const bool ok = result.ok;
        const bool canceled = result.canceled;
        QMetaObject::invokeMethod(this, [this, alive, token, index, ok, canceled, local, error] {
            if (!alive->load() || token != remoteToken_)
                return;
            clearDownload(index);
            if (canceled) {
                hideDownloadBar();
                return;
            }
            if (!ok) {
                const QString message = error.isEmpty() ? "FTP 下载失败" : error;
                finishDownloadBar(false, message);
                setStatus(message, true);
                return;
            }
            finishDownloadBar(true, "文件已保存，正在打开");
            if (index != current_ || index >= items_.size()) {
                setStatus("下载成功");
                return;
            }
            setStatus("下载成功，正在打开…");
            player_->setSource(QUrl::fromLocalFile(local));
            player_->setPlaybackRate(currentRate());
            player_->play();
        }, Qt::QueuedConnection);
    });
}

QUrl MainWindow::sourceFor(const QString &path) const {
    if (IsStreamAddress(path.toStdWString()))
        return QUrl(path);
    return QUrl::fromLocalFile(path);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if ((watched == stack_ && event->type() == QEvent::Resize)
        || (watched == this && (event->type() == QEvent::Move || event->type() == QEvent::Resize
                                || event->type() == QEvent::WindowStateChange)))
        placeSubtitle();
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
        auto *drag = static_cast<QDropEvent *>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            return true;
        }
    }
    if (event->type() == QEvent::Drop) {
        auto *drop = static_cast<QDropEvent *>(event);
        QStringList paths;
        for (const QUrl &url : drop->mimeData()->urls()) {
            if (url.isLocalFile())
                paths << url.toLocalFile();
        }
        if (!paths.isEmpty()) {
            drop->acceptProposedAction();
            openPaths(paths, false);
            return true;
        }
    }
    if (loupeOn_ && event->type() == QEvent::Wheel && (watched == video_ || watched == zoomView_)) {
        const int steps = static_cast<QWheelEvent *>(event)->angleDelta().y() / 120;
        if (steps != 0)
            setLoupeZoom(NextLoupeZoom(loupeZoom_, steps > 0 ? 1 : -1));
        return true;
    }
    if (event->type() == QEvent::Wheel && watched == video_ && canPauseZoom()) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        const int steps = wheel->angleDelta().y() / 120;
        if (steps != 0) {
            QSize resolution = player_->metaData().value(QMediaMetaData::Resolution).toSize();
            float srcW = resolution.width();
            float srcH = resolution.height();
            if (srcW <= 0.f || srcH <= 0.f) {
                srcW = video_->width();
                srcH = video_->height();
            }
            float nx = 0.f;
            float ny = 0.f;
            const QPointF pos = wheel->position();
            if (PictureCursor(video_->width(), video_->height(), srcW, srcH, float(pos.x()), float(pos.y()), nx, ny)) {
                const FrameZoom base = stack_->currentWidget() == zoomView_ ? zoomView_->view() : FrameZoom{};
                setPauseZoom(ZoomAt(base, base.zoom * std::pow(1.25f, float(steps)), nx, ny));
            }
        }
        return true;
    }
    if (event->type() == QEvent::MouseButtonDblClick &&
        (watched == video_ || watched == stage_ || watched == zoomView_)) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            toggleFullscreen();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}
