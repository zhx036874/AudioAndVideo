#pragma once

#include "FrameZoom.h"
#include "RemoteMedia.h"
#include "Subtitles.h"

#include <QImage>
#include <QMainWindow>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <atomic>
#include <memory>
#include <thread>

class QAction;
class QActionGroup;

class QAudioOutput;
class QLabel;
class QListWidget;
class QMediaPlayer;
class QProgressBar;
class QPushButton;
class QTimer;
class QSlider;
class QStackedWidget;
class QVideoWidget;
class QWidget;
class PauseZoomView;
class LoupeGlass;
class StageView;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    void openPaths(const QStringList &paths, bool replace);

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Repeat { Off, One, All };

    struct Item {
        QString path;
        QString title;
        QString artist;
        qint64 durationMs = 0;
        qint64 downloadGot = -1;
        qint64 downloadTotal = -1;
    };

    void promptRemote();
    void openRemote(const QString &text, bool replace);
    void rememberRemote(const QString &text);
    QStringList urlHistory() const;
    void stopRemote();
    void startFtp(int index);
    void noteDownload(int index, qint64 got, qint64 total);
    void clearDownload(int index);
    void clearSubtitles();
    void loadSubtitleFile(const QString &path, bool announce);
    void attachSidecar(const QString &mediaPath);
    void placeSubtitle();
    void showDownloadBar(const QString &name);
    void updateDownloadBar(qint64 got, qint64 total);
    void finishDownloadBar(bool ok, const QString &message);
    void hideDownloadBar();
    QUrl sourceFor(const QString &path) const;
    void buildUi();
    void buildMenus();
    void connectPlayer();
    void loadSettings();
    void saveSettings();
    void loadSavedPlaylist();
    void savePlaylist();
    bool writeM3u(const QString &path) const;
    void collectPath(const QString &raw, bool *truncated);
    void addItem(const QString &path, const QString &title = QString());
    void rebuildList();
    void markRows();
    void playIndex(int index);
    void togglePlay();
    void playPrevious();
    void playNext();
    void handleEnded();
    void seekBy(qint64 deltaMs);
    void setRateIndex(int index);
    void setRepeat(Repeat mode);
    void toggleMute();
    void changeVolume(int delta);
    void removeSelected();
    void clearPlaylist();
    void revealSelected();
    void toggleFullscreen();
    bool canPauseZoom() const;
    void resetPauseZoom();
    void setPauseZoom(const FrameZoom &view, int attempt = 0);
    void stepPauseZoom();
    void toggleLoupe();
    void setLoupeZoom(float zoom);
    void updateLoupe();
    QImage grabPausedFrame() const;
    void setChromeVisible(bool visible);
    void noteActivity();
    void onChromeTick();
    void applyMetadata();
    void updatePicture();
    void updateClock();
    void showIdle();
    void setStatus(const QString &text, bool error = false);
    void playTestTone();
    void showShortcuts();
    void refreshTransport();
    QString displayName(const Item &item) const;
    QString rowText(const Item &item) const;
    QString dataDir() const;
    double currentRate() const;

    QMediaPlayer *player_ = nullptr;
    QAudioOutput *audio_ = nullptr;
    QVideoWidget *video_ = nullptr;
    PauseZoomView *zoomView_ = nullptr;
    StageView *stage_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    QWidget *header_ = nullptr;
    QWidget *controls_ = nullptr;
    QWidget *listPanel_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QWidget *downloadBar_ = nullptr;
    QLabel *downloadTitle_ = nullptr;
    QLabel *downloadState_ = nullptr;
    QLabel *downloadDetail_ = nullptr;
    QProgressBar *downloadProgress_ = nullptr;
    int downloadSerial_ = 0;
    QLabel *positionLabel_ = nullptr;
    QLabel *durationLabel_ = nullptr;
    QListWidget *list_ = nullptr;
    QSlider *seek_ = nullptr;
    QSlider *volume_ = nullptr;
    QPushButton *playButton_ = nullptr;
    QPushButton *muteButton_ = nullptr;
    QPushButton *rateButton_ = nullptr;
    QPushButton *loopButton_ = nullptr;
    QPushButton *zoomButton_ = nullptr;
    QPushButton *loupeButton_ = nullptr;
    QWidget *subtitleBanner_ = nullptr;
    SubtitleFile subtitles_;
    bool subtitlesOn_ = true;
    LoupeGlass *loupe_ = nullptr;
    QTimer *loupeTimer_ = nullptr;
    bool loupeOn_ = false;
    float loupeZoom_ = 3.f;
    QAction *loopOff_ = nullptr;
    QAction *loopOne_ = nullptr;
    QAction *loopAll_ = nullptr;
    QAction *listAction_ = nullptr;
    QAction *subtitleAction_ = nullptr;
    QActionGroup *rateGroup_ = nullptr;

    QVector<Item> items_;
    int current_ = -1;
    int token_ = 0;
    int rateIndex_ = 2;
    Repeat repeat_ = Repeat::Off;
    bool seeking_ = false;
    bool listWanted_ = true;
    bool chromeHidden_ = false;
    qint64 lastActivity_ = 0;
    QPoint lastCursor_;

    FtpCancel remoteCancel_;
    std::thread remoteThread_;
    std::shared_ptr<std::atomic<bool>> remoteAlive_ = std::make_shared<std::atomic<bool>>(true);
    int remoteToken_ = 0;
};
