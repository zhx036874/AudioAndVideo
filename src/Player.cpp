#include "Player.h"

#include "Log.h"
#include "Messages.h"
#include "Util.h"

#include <evr.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <propvarutil.h>

#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

struct Note {
    int generation = 0;
    MediaEventType type = MEUnknown;
    HRESULT status = S_OK;
    UINT32 extra = 0;
};

namespace {

const wchar_t* EventName(MediaEventType type) {
    switch (type) {
    case MESessionTopologySet:
        return L"TopologySet";
    case MESessionTopologyStatus:
        return L"TopologyStatus";
    case MESessionStarted:
        return L"Started";
    case MESessionPaused:
        return L"Paused";
    case MESessionStopped:
        return L"Stopped";
    case MESessionEnded:
        return L"Ended";
    case MESessionClosed:
        return L"Closed";
    case MEError:
        return L"Error";
    default:
        return L"Event";
    }
}

HRESULT AddSourceNode(IMFTopology* topology, IMFMediaSource* source, IMFPresentationDescriptor* descriptor, IMFStreamDescriptor* stream,
                      IMFTopologyNode** node) {
    ComPtr<IMFTopologyNode> created;
    HRESULT hr = MFCreateTopologyNode(MF_TOPOLOGY_SOURCESTREAM_NODE, created.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    hr = created->SetUnknown(MF_TOPONODE_SOURCE, source);
    if (FAILED(hr)) {
        return hr;
    }
    hr = created->SetUnknown(MF_TOPONODE_PRESENTATION_DESCRIPTOR, descriptor);
    if (FAILED(hr)) {
        return hr;
    }
    hr = created->SetUnknown(MF_TOPONODE_STREAM_DESCRIPTOR, stream);
    if (FAILED(hr)) {
        return hr;
    }
    hr = topology->AddNode(created.Get());
    if (FAILED(hr)) {
        return hr;
    }
    *node = created.Detach();
    return S_OK;
}

HRESULT AddOutputNode(IMFTopology* topology, IMFActivate* activate, IMFTopologyNode** node) {
    ComPtr<IMFTopologyNode> created;
    HRESULT hr = MFCreateTopologyNode(MF_TOPOLOGY_OUTPUT_NODE, created.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    hr = created->SetObject(activate);
    if (FAILED(hr)) {
        return hr;
    }
    hr = created->SetUINT32(MF_TOPONODE_STREAMID, 0);
    if (FAILED(hr)) {
        return hr;
    }
    hr = created->SetUINT32(MF_TOPONODE_NOSHUTDOWN_ON_REMOVE, FALSE);
    if (FAILED(hr)) {
        return hr;
    }
    hr = topology->AddNode(created.Get());
    if (FAILED(hr)) {
        return hr;
    }
    *node = created.Detach();
    return S_OK;
}

HRESULT ConnectBranch(IMFTopology* topology, IMFMediaSource* source, IMFPresentationDescriptor* descriptor, IMFStreamDescriptor* stream,
                      IMFActivate* activate) {
    ComPtr<IMFTopologyNode> input;
    ComPtr<IMFTopologyNode> output;
    HRESULT hr = AddSourceNode(topology, source, descriptor, stream, input.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    hr = AddOutputNode(topology, activate, output.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    return input->ConnectOutput(0, output.Get(), 0);
}

bool MajorType(IMFStreamDescriptor* stream, GUID* major) {
    ComPtr<IMFMediaTypeHandler> handler;
    if (FAILED(stream->GetMediaTypeHandler(handler.GetAddressOf())) || !handler) {
        return false;
    }
    return SUCCEEDED(handler->GetMajorType(major));
}

HRESULT BuildTopology(IMFMediaSource* source, IMFPresentationDescriptor* descriptor, HWND videoWindow, bool* hasVideo, IMFTopology** topology,
                      const wchar_t** problem) {
    *hasVideo = false;
    *problem = nullptr;
    DWORD count = 0;
    HRESULT hr = descriptor->GetStreamDescriptorCount(&count);
    if (FAILED(hr)) {
        return hr;
    }

    bool sawAudio = false;
    bool sawVideo = false;
    bool selectedAudio = false;
    bool selectedVideo = false;
    DWORD firstAudio = 0;
    DWORD firstVideo = 0;
    for (DWORD i = 0; i < count; ++i) {
        BOOL selected = FALSE;
        ComPtr<IMFStreamDescriptor> stream;
        if (FAILED(descriptor->GetStreamDescriptorByIndex(i, &selected, stream.GetAddressOf())) || !stream) {
            continue;
        }
        GUID major{};
        if (!MajorType(stream.Get(), &major)) {
            continue;
        }
        if (major == MFMediaType_Audio) {
            if (!sawAudio) {
                firstAudio = i;
            }
            sawAudio = true;
            selectedAudio = selectedAudio || selected;
        } else if (major == MFMediaType_Video) {
            if (!sawVideo) {
                firstVideo = i;
            }
            sawVideo = true;
            selectedVideo = selectedVideo || selected;
        }
    }
    if (sawAudio && !selectedAudio) {
        descriptor->SelectStream(firstAudio);
    }
    if (sawVideo && !selectedVideo) {
        descriptor->SelectStream(firstVideo);
    }

    ComPtr<IMFTopology> created;
    hr = MFCreateTopology(created.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }

    bool addedAudio = false;
    bool addedVideo = false;
    for (DWORD i = 0; i < count; ++i) {
        BOOL selected = FALSE;
        ComPtr<IMFStreamDescriptor> stream;
        if (FAILED(descriptor->GetStreamDescriptorByIndex(i, &selected, stream.GetAddressOf())) || !stream || !selected) {
            continue;
        }
        GUID major{};
        if (!MajorType(stream.Get(), &major)) {
            continue;
        }
        if (major == MFMediaType_Audio && !addedAudio) {
            ComPtr<IMFActivate> activate;
            hr = MFCreateAudioRendererActivate(activate.GetAddressOf());
            if (FAILED(hr)) {
                return hr;
            }
            hr = ConnectBranch(created.Get(), source, descriptor, stream.Get(), activate.Get());
            if (FAILED(hr)) {
                return hr;
            }
            addedAudio = true;
        } else if (major == MFMediaType_Video && !addedVideo) {
            if (videoWindow == nullptr) {
                *problem = L"没有可用的视频窗口";
                return E_FAIL;
            }
            ComPtr<IMFActivate> activate;
            hr = MFCreateVideoRendererActivate(videoWindow, activate.GetAddressOf());
            if (FAILED(hr)) {
                return hr;
            }
            hr = ConnectBranch(created.Get(), source, descriptor, stream.Get(), activate.Get());
            if (FAILED(hr)) {
                return hr;
            }
            addedVideo = true;
            *hasVideo = true;
        }
    }
    if (!addedAudio && !addedVideo) {
        *problem = L"这个文件里没有可播放的音视频流";
        return MF_E_UNSUPPORTED_BYTESTREAM_TYPE;
    }
    *topology = created.Detach();
    return S_OK;
}

}  // namespace

struct Player::Impl {
    HWND owner = nullptr;
    HWND videoHwnd = nullptr;
    Listener listener;
    PlayerState state = PlayerState::Closed;
    std::wstring path;
    std::wstring error;
    bool hasVideo = false;
    bool autoPlay = false;
    bool muted = false;
    bool pauseAfterStart = false;
    bool releasing = false;
    bool pendingSeek = false;
    bool readyHandled = false;
    float volume = 0.8f;
    float rate = 1.f;
    std::int64_t duration = 0;
    std::int64_t shownPos = 0;
    std::int64_t holdPos = 0;
    std::int64_t pendingPos = 0;
    DWORD holdUntil = 0;
    int generation = 1;
    std::atomic<int> closedGeneration{-1};
    std::atomic<bool> stop{false};
    std::thread eventThread;
    std::vector<MSG> deferred;
    ComPtr<IMFMediaSession> session;
    ComPtr<IMFMediaSource> source;
    ComPtr<IMFVideoDisplayControl> video;
    MFVideoNormalizedRect crop{0.f, 0.f, 1.f, 1.f};
    ComPtr<IMFSimpleAudioVolume> audio;
    ComPtr<IMFRateControl> rateControl;

    void notify(bool ended) {
        if (!listener) {
            return;
        }
        PlayerNotice notice;
        notice.state = state;
        notice.hasVideo = hasVideo;
        notice.ended = ended;
        notice.error = error;
        listener(notice);
    }

    void fail(HRESULT hr, const wchar_t* what) {
        error = std::wstring(what) + L"： " + DescribeHresult(hr);
        Log::error(error + (path.empty() ? L"" : L" | " + path));
        state = PlayerState::Error;
        notify(false);
    }

    void failText(const std::wstring& message) {
        error = message;
        Log::error(error + (path.empty() ? L"" : L" | " + path));
        state = PlayerState::Error;
        notify(false);
    }

    void repostDeferred() {
        for (const MSG& msg : deferred) {
            PostMessageW(msg.hwnd, msg.message, msg.wParam, msg.lParam);
        }
        deferred.clear();
    }

    bool waitForClose(int gen) {
        const DWORD start = GetTickCount();
        while (closedGeneration.load() != gen) {
            if (GetTickCount() - start > 4000) {
                return false;
            }
            const DWORD result = MsgWaitForMultipleObjects(0, nullptr, FALSE, 40, QS_ALLINPUT);
            if (result == WAIT_TIMEOUT) {
                continue;
            }
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    PostQuitMessage(static_cast<int>(msg.wParam));
                    continue;
                }
                if (msg.message == WM_PLAYER_NOTE) {
                    std::unique_ptr<Note> note(reinterpret_cast<Note*>(msg.lParam));
                    if (note) {
                        onNote(*note);
                    }
                    continue;
                }
                const bool defer = msg.message == WM_COMMAND || msg.message == WM_PLAY_ENDED || msg.message == WM_CLOSE ||
                                   msg.message == WM_DROPFILES || (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) ||
                                   (msg.message >= WM_MOUSEFIRST && msg.message <= WM_MOUSELAST);
                if (defer) {
                    deferred.push_back(msg);
                    continue;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        return true;
    }

    void releaseSession() {
        if (releasing) {
            return;
        }
        if (!session && !source && !eventThread.joinable()) {
            return;
        }
        releasing = true;
        const int gen = generation;
        bool shut = false;
        if (session && eventThread.joinable()) {
            const HRESULT hr = session->Close();
            if (FAILED(hr) || !waitForClose(gen)) {
                if (FAILED(hr)) {
                    Log::error(L"关闭会话失败： " + DescribeHresult(hr));
                } else {
                    Log::error(L"等待会话关闭超时");
                }
                stop.store(true);
                session->Shutdown();
                shut = true;
            }
            if (eventThread.joinable()) {
                eventThread.join();
            }
        } else if (eventThread.joinable()) {
            stop.store(true);
            if (session) {
                session->Shutdown();
                shut = true;
            }
            eventThread.join();
        }
        if (session) {
            if (!shut) {
                session->Shutdown();
            }
            session.Reset();
        }
        if (source) {
            source->Shutdown();
            source.Reset();
        }
        video.Reset();
        audio.Reset();
        rateControl.Reset();
        hasVideo = false;
        pauseAfterStart = false;
        pendingSeek = false;
        readyHandled = false;
        ++generation;
        releasing = false;
        repostDeferred();
    }

    void eventLoop(ComPtr<IMFMediaSession> mediaSession, int gen) {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool uninit = SUCCEEDED(co);
        while (!stop.load()) {
            ComPtr<IMFMediaEvent> ev;
            const HRESULT hr = mediaSession->GetEvent(0, ev.GetAddressOf());
            if (FAILED(hr) || !ev) {
                break;
            }
            MediaEventType type = MEUnknown;
            ev->GetType(&type);
            HRESULT status = S_OK;
            ev->GetStatus(&status);
            UINT32 extra = 0;
            if (type == MESessionTopologyStatus) {
                PROPVARIANT value;
                PropVariantInit(&value);
                if (SUCCEEDED(ev->GetValue(&value)) && value.vt == VT_UI4) {
                    extra = value.ulVal;
                }
                PropVariantClear(&value);
            }
            if (type == MESessionClosed) {
                closedGeneration.store(gen);
            }
            auto* note = new Note{gen, type, status, extra};
            if (owner == nullptr || PostMessageW(owner, WM_PLAYER_NOTE, 0, reinterpret_cast<LPARAM>(note)) == FALSE) {
                delete note;
            }
            if (type == MESessionClosed) {
                break;
            }
        }
        if (uninit) {
            CoUninitialize();
        }
    }

    void updateVideo() {
        if (!video || videoHwnd == nullptr) {
            return;
        }
        RECT rc{};
        GetClientRect(videoHwnd, &rc);
        const bool full = crop.left <= 0.001f && crop.top <= 0.001f && crop.right >= 0.999f && crop.bottom >= 0.999f;
        video->SetVideoPosition(full ? nullptr : &crop, &rc);
        video->RepaintVideo();
    }

    void acquireControls() {
        if (!session) {
            return;
        }
        if (!audio) {
            IMFSimpleAudioVolume* raw = nullptr;
            if (SUCCEEDED(MFGetService(session.Get(), MR_POLICY_VOLUME_SERVICE, IID_PPV_ARGS(&raw)))) {
                audio.Attach(raw);
            }
        }
        if (!rateControl) {
            IMFRateControl* raw = nullptr;
            if (SUCCEEDED(MFGetService(session.Get(), MF_RATE_CONTROL_SERVICE, IID_PPV_ARGS(&raw)))) {
                rateControl.Attach(raw);
            }
        }
        if (hasVideo && videoHwnd != nullptr && !video) {
            IMFVideoDisplayControl* raw = nullptr;
            if (SUCCEEDED(MFGetService(session.Get(), MR_VIDEO_RENDER_SERVICE, IID_PPV_ARGS(&raw)))) {
                video.Attach(raw);
                video->SetVideoWindow(videoHwnd);
                video->SetAspectRatioMode(MFVideoARMode_PreservePicture);
                updateVideo();
            } else {
                Log::error(L"没有拿到视频显示接口");
            }
        }
    }

    void applyVolume() {
        if (!audio) {
            return;
        }
        audio->SetMasterVolume(std::clamp(volume, 0.f, 1.f));
        audio->SetMute(muted ? TRUE : FALSE);
    }

    bool applyRate() {
        if (!rateControl) {
            return true;
        }
        const HRESULT hr = rateControl->SetRate(FALSE, rate);
        if (FAILED(hr)) {
            error = L"无法设置播放速度： " + DescribeHresult(hr);
            Log::error(error);
            notify(false);
            return false;
        }
        return true;
    }

    void start(bool usePosition, std::int64_t pos) {
        if (!session) {
            return;
        }
        PROPVARIANT var;
        PropVariantInit(&var);
        if (usePosition) {
            InitPropVariantFromInt64(pos, &var);
            shownPos = pos;
            holdPos = pos;
            holdUntil = GetTickCount() + 700;
        } else {
            var.vt = VT_EMPTY;
        }
        const HRESULT hr = session->Start(nullptr, &var);
        PropVariantClear(&var);
        if (FAILED(hr)) {
            fail(hr, L"无法开始播放");
        }
    }

    void onReady() {
        readyHandled = true;
        UINT64 dur = 0;
        ComPtr<IMFPresentationDescriptor> descriptor;
        if (source && SUCCEEDED(source->CreatePresentationDescriptor(descriptor.GetAddressOf())) && descriptor &&
            SUCCEEDED(descriptor->GetUINT64(MF_PD_DURATION, &dur))) {
            duration = static_cast<std::int64_t>(dur);
        }
        state = PlayerState::Stopped;
        acquireControls();
        applyVolume();
        applyRate();
        updateVideo();
        Log::info(L"准备完成，时长 " + FormatMediaTime(duration) + (hasVideo ? L"，含视频" : L"，音频"));
        notify(false);
        if (autoPlay) {
            play();
        }
    }

    void onNote(const Note& note) {
        if (note.generation != generation) {
            return;
        }
        if (note.type == MEError || FAILED(note.status)) {
            Log::error(std::wstring(EventName(note.type)) + L" " + DescribeHresult(note.status));
        }
        switch (note.type) {
        case MESessionTopologyStatus:
            if (FAILED(note.status)) {
                fail(note.status, L"播放拓扑失败");
                break;
            }
            if (note.extra == MF_TOPOSTATUS_READY && !readyHandled) {
                onReady();
            }
            break;
        case MESessionStarted:
            state = PlayerState::Playing;
            acquireControls();
            applyVolume();
            applyRate();
            if (pauseAfterStart) {
                pauseAfterStart = false;
                if (session) {
                    session->Pause();
                }
            } else {
                notify(false);
            }
            break;
        case MESessionPaused:
            state = PlayerState::Paused;
            notify(false);
            break;
        case MESessionStopped:
            state = PlayerState::Stopped;
            shownPos = 0;
            holdUntil = 0;
            notify(false);
            break;
        case MESessionEnded:
            state = PlayerState::Ended;
            if (duration > 0) {
                shownPos = duration;
            }
            notify(true);
            break;
        case MEError:
            fail(note.status == S_OK ? E_FAIL : note.status, L"播放出错");
            break;
        case MESessionClosed:
            break;
        default:
            break;
        }
    }

    void play() {
        if (!session || state == PlayerState::Opening || state == PlayerState::Closed || state == PlayerState::Error) {
            return;
        }
        crop = {0.f, 0.f, 1.f, 1.f};
        updateVideo();
        if (state == PlayerState::Playing) {
            return;
        }
        if (state == PlayerState::Paused) {
            start(false, 0);
            return;
        }
        if (pendingSeek) {
            const std::int64_t pos = pendingPos;
            pendingSeek = false;
            start(true, pos);
            return;
        }
        if (state == PlayerState::Ended) {
            start(true, 0);
            return;
        }
        start(false, 0);
    }

    void pause() {
        if (session && state == PlayerState::Playing) {
            const HRESULT hr = session->Pause();
            if (FAILED(hr)) {
                fail(hr, L"无法暂停");
            }
        }
    }

    void stopPlayback() {
        pendingSeek = false;
        crop = {0.f, 0.f, 1.f, 1.f};
        updateVideo();
        if (session && (state == PlayerState::Playing || state == PlayerState::Paused || state == PlayerState::Ended)) {
            const HRESULT hr = session->Stop();
            if (FAILED(hr)) {
                fail(hr, L"无法停止");
            }
        }
    }

    void seek(std::int64_t hns) {
        if (hns < 0) {
            hns = 0;
        }
        if (duration > 0 && hns > duration) {
            hns = duration;
        }
        shownPos = hns;
        holdPos = hns;
        holdUntil = GetTickCount() + 700;
        if (!session || state == PlayerState::Closed || state == PlayerState::Opening || state == PlayerState::Error) {
            pendingSeek = true;
            pendingPos = hns;
            return;
        }
        if (state == PlayerState::Stopped) {
            pendingSeek = true;
            pendingPos = hns;
            notify(false);
            return;
        }
        pauseAfterStart = state == PlayerState::Paused;
        start(true, hns);
    }

    bool open(const std::wstring& file, bool playNow) {
        releaseSession();
        path = file;
        error.clear();
        autoPlay = playNow;
        duration = 0;
        shownPos = 0;
        holdUntil = 0;
        pendingSeek = false;
        hasVideo = false;
        readyHandled = false;
        crop = {0.f, 0.f, 1.f, 1.f};
        state = PlayerState::Opening;
        notify(false);

        ComPtr<IMFSourceResolver> resolver;
        HRESULT hr = MFCreateSourceResolver(resolver.GetAddressOf());
        if (FAILED(hr)) {
            fail(hr, L"无法创建媒体源解析器");
            return false;
        }
        MF_OBJECT_TYPE objectType = MF_OBJECT_INVALID;
        ComPtr<IUnknown> object;
        hr = resolver->CreateObjectFromURL(file.c_str(),
                                           MF_RESOLUTION_MEDIASOURCE | MF_RESOLUTION_CONTENT_DOES_NOT_HAVE_TO_MATCH_EXTENSION_OR_MIME_TYPE,
                                           nullptr, &objectType, object.GetAddressOf());
        if (FAILED(hr)) {
            const bool remote = file.find(L"://") != std::wstring::npos;
            fail(hr, remote ? L"无法打开该网络地址" : L"无法打开该文件");
            return false;
        }
        hr = object.As(&source);
        if (FAILED(hr)) {
            fail(hr, L"媒体源无效");
            return false;
        }
        ComPtr<IMFPresentationDescriptor> descriptor;
        hr = source->CreatePresentationDescriptor(descriptor.GetAddressOf());
        if (FAILED(hr)) {
            fail(hr, L"无法读取媒体信息");
            releaseSession();
            state = PlayerState::Error;
            return false;
        }
        UINT64 dur = 0;
        if (SUCCEEDED(descriptor->GetUINT64(MF_PD_DURATION, &dur))) {
            duration = static_cast<std::int64_t>(dur);
        }
        hr = MFCreateMediaSession(nullptr, session.GetAddressOf());
        if (FAILED(hr)) {
            fail(hr, L"无法创建播放会话");
            releaseSession();
            state = PlayerState::Error;
            return false;
        }
        ComPtr<IMFTopology> topology;
        bool containsVideo = false;
        const wchar_t* problem = nullptr;
        hr = BuildTopology(source.Get(), descriptor.Get(), videoHwnd, &containsVideo, topology.GetAddressOf(), &problem);
        if (FAILED(hr)) {
            if (problem != nullptr) {
                failText(std::wstring(problem) + L"： " + DescribeHresult(hr));
            } else {
                fail(hr, L"无法建立播放拓扑");
            }
            releaseSession();
            state = PlayerState::Error;
            return false;
        }
        hasVideo = containsVideo;
        const int gen = generation;
        closedGeneration.store(-1);
        stop.store(false);
        try {
            ComPtr<IMFMediaSession> keep = session;
            eventThread = std::thread([this, gen, keep]() { eventLoop(keep, gen); });
        } catch (...) {
            failText(L"无法启动播放线程");
            releaseSession();
            state = PlayerState::Error;
            return false;
        }
        hr = session->SetTopology(0, topology.Get());
        if (FAILED(hr)) {
            fail(hr, L"无法设置播放拓扑");
            releaseSession();
            state = PlayerState::Error;
            return false;
        }
        Log::info(L"打开 " + file);
        return true;
    }

    std::int64_t readClock() {
        if (!session) {
            return -1;
        }
        ComPtr<IMFClock> clock;
        if (FAILED(session->GetClock(clock.GetAddressOf())) || !clock) {
            return -1;
        }
        ComPtr<IMFPresentationClock> presentation;
        if (FAILED(clock.As(&presentation)) || !presentation) {
            return -1;
        }
        MFTIME time = 0;
        if (FAILED(presentation->GetTime(&time))) {
            return -1;
        }
        return time;
    }
};

Player::Player(HWND owner) : d_(std::make_unique<Impl>()) {
    d_->owner = owner;
}

Player::~Player() {
    if (d_) {
        d_->listener = nullptr;
        d_->releaseSession();
    }
}

void Player::setListener(Listener listener) {
    d_->listener = std::move(listener);
}

void Player::setVideoWindow(HWND video) {
    d_->videoHwnd = video;
    if (d_->video && video != nullptr) {
        d_->video->SetVideoWindow(video);
        d_->updateVideo();
    }
}

bool Player::open(const std::wstring& path, bool autoPlay) {
    return d_->open(path, autoPlay);
}

void Player::play() {
    d_->play();
}

void Player::pause() {
    d_->pause();
}

void Player::toggle() {
    if (d_->state == PlayerState::Playing) {
        d_->pause();
    } else {
        d_->play();
    }
}

void Player::stop() {
    d_->stopPlayback();
}

void Player::close() {
    if (!d_ || d_->state == PlayerState::Closed) {
        return;
    }
    d_->releaseSession();
    d_->path.clear();
    d_->duration = 0;
    d_->shownPos = 0;
    d_->hasVideo = false;
    d_->error.clear();
    d_->state = PlayerState::Closed;
    d_->notify(false);
}

void Player::seek(std::int64_t hundredNanoseconds) {
    d_->seek(hundredNanoseconds);
}

void Player::setVolume(float volume) {
    d_->volume = std::clamp(volume, 0.f, 1.f);
    d_->applyVolume();
}

void Player::setMuted(bool muted) {
    d_->muted = muted;
    d_->applyVolume();
}

bool Player::setRate(float rate) {
    d_->rate = std::clamp(rate, 0.25f, 4.f);
    return d_->applyRate();
}

void Player::updateVideoLayout() {
    d_->updateVideo();
}

void Player::setVideoCrop(float left, float top, float right, float bottom) {
    left = std::clamp(left, 0.f, 1.f);
    top = std::clamp(top, 0.f, 1.f);
    right = std::clamp(right, left, 1.f);
    bottom = std::clamp(bottom, top, 1.f);
    d_->crop = {left, top, right, bottom};
    d_->updateVideo();
}

bool Player::nativeVideoSize(int& width, int& height) const {
    width = 0;
    height = 0;
    if (!d_->video) {
        return false;
    }
    SIZE size{};
    if (FAILED(d_->video->GetNativeVideoSize(&size, nullptr)) || size.cx <= 0 || size.cy <= 0) {
        return false;
    }
    width = size.cx;
    height = size.cy;
    return true;
}

void Player::pumpNote(void* note) {
    std::unique_ptr<Note> owned(static_cast<Note*>(note));
    if (owned && d_) {
        d_->onNote(*owned);
    }
}

PlayerState Player::state() const {
    return d_->state;
}

std::int64_t Player::position() {
    if (d_->holdUntil != 0 && GetTickCount() < d_->holdUntil) {
        const std::int64_t clock = d_->readClock();
        if (clock < 0 || clock + 3000000 < d_->holdPos) {
            return d_->holdPos;
        }
    }
    const std::int64_t clock = d_->readClock();
    if (clock >= 0) {
        d_->shownPos = clock;
    }
    if (d_->duration > 0 && d_->shownPos > d_->duration) {
        d_->shownPos = d_->duration;
    }
    if (d_->shownPos < 0) {
        d_->shownPos = 0;
    }
    return d_->shownPos;
}

std::int64_t Player::duration() const {
    return d_->duration;
}

bool Player::hasVideo() const {
    return d_->hasVideo;
}

float Player::volume() const {
    return d_->volume;
}

bool Player::muted() const {
    return d_->muted;
}

float Player::rate() const {
    return d_->rate;
}

const std::wstring& Player::path() const {
    return d_->path;
}

const std::wstring& Player::error() const {
    return d_->error;
}

bool Player::busy() const {
    return d_->releasing;
}

bool Player::startup() {
    const HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (FAILED(hr)) {
        Log::error(L"MFStartup 失败： " + DescribeHresult(hr));
        return false;
    }
    return true;
}

void Player::shutdownPlatform() {
    MFShutdown();
}
