#pragma once

#include <algorithm>
#include <cmath>

// 暂停时看的那一帧。zoom 为 1 时显示整幅；更大时 left/top 是裁切窗口的左上角，宽高都是 1/zoom。
struct FrameZoom {
    float zoom = 1.f;
    float left = 0.f;
    float top = 0.f;

    float width() const { return 1.f / zoom; }
    float height() const { return 1.f / zoom; }
    bool active() const { return zoom > 1.001f; }
};

inline float ClampZoom(float zoom) {
    return std::clamp(zoom, 1.f, 8.f);
}

inline FrameZoom Normalized(FrameZoom view) {
    view.zoom = ClampZoom(view.zoom);
    if (!view.active()) {
        view.zoom = 1.f;
        view.left = 0.f;
        view.top = 0.f;
        return view;
    }
    const float span = view.width();
    view.left = std::clamp(view.left, 0.f, 1.f - span);
    view.top = std::clamp(view.top, 0.f, 1.f - span);
    return view;
}

// cursorX/Y 是当前可见画面里的位置，0 到 1。放大后这个点仍留在光标下。
inline FrameZoom ZoomAt(FrameZoom view, float newZoom, float cursorX, float cursorY) {
    cursorX = std::clamp(cursorX, 0.f, 1.f);
    cursorY = std::clamp(cursorY, 0.f, 1.f);
    const float u = view.left + cursorX * view.width();
    const float v = view.top + cursorY * view.height();
    FrameZoom next;
    next.zoom = ClampZoom(newZoom);
    if (!next.active()) {
        return next;
    }
    const float span = next.width();
    next.left = u - cursorX * span;
    next.top = v - cursorY * span;
    return Normalized(next);
}

inline FrameZoom PanBy(FrameZoom view, float du, float dv) {
    if (!view.active()) {
        return Normalized(view);
    }
    view.left += du;
    view.top += dv;
    return Normalized(view);
}

struct PictureFit {
    float x = 0.f;
    float y = 0.f;
    float w = 1.f;
    float h = 1.f;
};

inline PictureFit FitContain(float boxW, float boxH, float srcW, float srcH) {
    PictureFit fit;
    if (boxW <= 0.f || boxH <= 0.f) {
        return fit;
    }
    if (srcW <= 0.f || srcH <= 0.f) {
        fit.w = boxW;
        fit.h = boxH;
        return fit;
    }
    const float scale = std::min(boxW / srcW, boxH / srcH);
    fit.w = srcW * scale;
    fit.h = srcH * scale;
    fit.x = (boxW - fit.w) * 0.5f;
    fit.y = (boxH - fit.h) * 0.5f;
    return fit;
}

struct LensSample {
    float centerX = 0.5f;
    float centerY = 0.5f;
    float spanX = 0.25f;
    float spanY = 0.25f;
};

// cursor 和 span 都相对整幅画面。pictureW/H 是整幅在屏幕上的像素宽高。
inline LensSample LensAt(float cursorX, float cursorY, float lensPx, float zoom, float pictureW, float pictureH) {
    LensSample sample;
    sample.centerX = std::clamp(cursorX, 0.f, 1.f);
    sample.centerY = std::clamp(cursorY, 0.f, 1.f);
    const float power = std::clamp(zoom, 1.5f, 6.f);
    if (pictureW > 1.f && pictureH > 1.f) {
        sample.spanX = std::clamp((lensPx / power) / pictureW, 0.02f, 1.f);
        sample.spanY = std::clamp((lensPx / power) / pictureH, 0.02f, 1.f);
    }
    return sample;
}

inline float NextLoupeZoom(float zoom, int steps) {
    const float levels[] = {2.f, 3.f, 4.f, 6.f};
    int index = 0;
    float best = 100.f;
    for (int i = 0; i < 4; ++i) {
        const float distance = std::fabs(levels[i] - zoom);
        if (distance < best) {
            best = distance;
            index = i;
        }
    }
    index = std::clamp(index + steps, 0, 3);
    return levels[index];
}

// 点落在黑边上时返回 false。nx/ny 是画面内部的位置。
inline bool PictureCursor(float boxW, float boxH, float srcW, float srcH, float px, float py, float& nx, float& ny) {
    const PictureFit fit = FitContain(boxW, boxH, srcW, srcH);
    if (fit.w <= 0.f || fit.h <= 0.f || px < fit.x || py < fit.y || px > fit.x + fit.w || py > fit.y + fit.h) {
        return false;
    }
    nx = (px - fit.x) / fit.w;
    ny = (py - fit.y) / fit.h;
    return true;
}
