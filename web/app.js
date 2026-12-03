"use strict";

const MEDIA = /\.(mp4|m4v|webm|ogv|mov|mkv|avi|mp3|wav|ogg|oga|aac|m4a|flac|opus)$/i;
const PLAYLIST_EXT = /\.(m3u|m3u8)$/i;
const LOOP_TEXT = { off: "循环关", one: "单曲循环", all: "列表循环" };
const HELP = [
  "Space    播放或暂停",
  "Left / Right    后退或前进 5 秒",
  "Shift+Left / Shift+Right    30 秒",
  "Up / Down    音量",
  "M    静音",
  "N    下一项",
  "Ctrl+Left / Ctrl+Right    上一项 / 下一项",
  "F 或 F11    全屏",
  "Esc    退出全屏",
  "暂停后滚轮    放大当前画面",
  "放大镜        只放大光标下的一块",
  "放大后拖动    查看画面其他位置",
  "Delete    移除选中项",
  "双击画面也可以全屏。",
].join("\n");

const video = document.querySelector("#player");
const title = document.querySelector("#title");
const status = document.querySelector("#status");
const overlay = document.querySelector("#overlay");
const ring = document.querySelector("#ring");
const overlayTitle = document.querySelector("#overlayTitle");
const overlayHint = document.querySelector("#overlayHint");
const list = document.querySelector("#list");
const listEmpty = document.querySelector("#listEmpty");
const positionLabel = document.querySelector("#position");
const durationLabel = document.querySelector("#duration");
const seek = document.querySelector("#seek");
const playBtn = document.querySelector("#playBtn");
const zoomBtn = document.querySelector("#zoomBtn");
const loupeBtn = document.querySelector("#loupeBtn");
const loupe = document.querySelector("#loupe");
const subs = document.querySelector("#subs");
const subInput = document.querySelector("#subInput");
const muteBtn = document.querySelector("#muteBtn");
const volume = document.querySelector("#volume");
const rate = document.querySelector("#rate");
const loopBtn = document.querySelector("#loopBtn");
const context = document.querySelector("#context");
const urlDialog = document.querySelector("#urlDialog");
const urlInput = document.querySelector("#urlInput");
const urlError = document.querySelector("#urlError");

const items = [];
let current = -1;
let selected = -1;
let repeat = "off";
let seeking = false;
let wantPlay = false;
let token = 0;
let listWanted = true;
let lastMove = Date.now();
let contextIndex = -1;
let frameZoom = { zoom: 1, left: 0, top: 0 };
let frameDrag = null;
let loupeOn = false;
let loupeZoom = 3;
let loupePointer = null;
let loupeFrame = 0;
let cues = [];
let subsOn = true;

function parseClock(token) {
  const clean = token.trim().split(/\s+/)[0].replace(",", ".");
  const parts = clean.split(":");
  if (parts.length < 2 || parts.length > 3) return null;
  const secondsPart = parts[parts.length - 1].split(".");
  const minutes = Number(parts[parts.length - 2]);
  const hours = parts.length === 3 ? Number(parts[0]) : 0;
  const whole = Number(secondsPart[0]);
  const frac = secondsPart[1] || "";
  let fraction = Number(frac.slice(0, 3) || "0");
  if (frac.length === 1) fraction *= 100;
  else if (frac.length === 2) fraction *= 10;
  if (![hours, minutes, whole, fraction].every(Number.isFinite)) return null;
  return ((hours * 60 + minutes) * 60 + whole) * 1000 + fraction;
}

function stripCue(text) {
  return text.replace(/[{<][^}>]*[}>]/g, "").replace(/\\[Nn]/g, "\n").replace(/\\h/g, " ").trim();
}

function parseSubtitles(text) {
  const found = [];
  const source = text.replace(/^\uFEFF/, "");
  const lines = source.split(/\r?\n/);
  if (source.includes("-->") || source.trim().startsWith("WEBVTT")) {
    for (let i = 0; i < lines.length; i += 1) {
      const arrow = lines[i].indexOf("-->");
      if (arrow < 0) continue;
      const start = parseClock(lines[i].slice(0, arrow));
      const end = parseClock(lines[i].slice(arrow + 3));
      if (start == null || end == null || end <= start) continue;
      const body = [];
      i += 1;
      while (i < lines.length && lines[i].trim()) {
        body.push(lines[i]);
        i += 1;
      }
      const cue = stripCue(body.join("\n"));
      if (cue) found.push({ start, end, text: cue });
    }
  } else {
    lines.forEach((raw) => {
      const line = raw.trim();
      if (!/^dialogue:/i.test(line)) return;
      const fields = [];
      let fieldStart = 9;
      let commas = 0;
      for (let i = 9; i < line.length && commas < 9; i += 1) {
        if (line[i] === ",") {
          fields.push(line.slice(fieldStart, i));
          fieldStart = i + 1;
          commas += 1;
        }
      }
      if (commas < 9 || fields.length < 3) return;
      const start = parseClock(fields[1]);
      const end = parseClock(fields[2]);
      const cue = stripCue(line.slice(fieldStart));
      if (start == null || end == null || end <= start || !cue) return;
      found.push({ start, end, text: cue });
    });
  }
  found.sort((a, b) => a.start - b.start);
  return found;
}

function cueAt(ms) {
  let low = 0;
  let high = cues.length;
  while (low < high) {
    const mid = (low + high) >> 1;
    if (cues[mid].start <= ms) low = mid + 1;
    else high = mid;
  }
  if (low === 0) return "";
  const cue = cues[low - 1];
  return cue.start <= ms && ms < cue.end ? cue.text : "";
}

function applyNativeSubs() {
  const tracks = video.textTracks;
  if (!tracks) return;
  const useNative = subsOn && cues.length === 0;
  for (let i = 0; i < tracks.length; i += 1) tracks[i].mode = useNative ? "showing" : "disabled";
}

function updateSubs() {
  const text = subsOn ? cueAt((video.currentTime || 0) * 1000) : "";
  subs.hidden = !text;
  subs.textContent = text;
  applyNativeSubs();
}

function clearSubs() {
  cues = [];
  updateSubs();
}

async function trySidecar(url, myToken) {
  if (!/^https?:/i.test(url)) return;
  const bare = url.split(/[?#]/)[0];
  const stem = bare.replace(/\.[^./]+$/, "");
  if (stem === bare) return;
  for (const ext of [".srt", ".vtt", ".ass", ".ssa"]) {
    try {
      const response = await fetch(stem + ext);
      if (!response.ok) continue;
      const parsed = parseSubtitles(await response.text());
      if (!parsed.length || myToken !== token) continue;
      cues = parsed;
      setStatus(`已加载 ${cues.length} 条字幕`);
      updateSubs();
      return;
    } catch (error) {
      /* 下一个后缀 */
    }
  }
}

function formatTime(seconds) {
  if (!Number.isFinite(seconds) || seconds < 0) return "00:00";
  const total = Math.floor(seconds);
  const h = Math.floor(total / 3600);
  const m = Math.floor((total % 3600) / 60);
  const s = total % 60;
  const pad = (n) => String(n).padStart(2, "0");
  return h > 0 ? `${h}:${pad(m)}:${pad(s)}` : `${pad(m)}:${pad(s)}`;
}

function setStatus(text, error) {
  status.textContent = text;
  status.classList.toggle("error", Boolean(error));
}

function setHeading(text) {
  title.textContent = text;
  document.title = text === "Lumina" ? "Lumina 播放器" : `${text} — Lumina`;
}

function settings() {
  try {
    return JSON.parse(localStorage.getItem("lumina-web") || "{}");
  } catch {
    return {};
  }
}

function saveSettings(partial) {
  const next = Object.assign(settings(), partial, { urls: httpItems() });
  localStorage.setItem("lumina-web", JSON.stringify(next));
}

function httpItems() {
  return items
    .filter((item) => /^https?:/i.test(item.url))
    .map((item) => ({ name: item.name, url: item.url }));
}

function closeMenus() {
  document.querySelectorAll("details.menu[open]").forEach((menu) => {
    menu.open = false;
  });
}

function sampleUrl(name) {
  return new URL(`../samples/${name}`, window.location.href).href;
}

function nameFromUrl(href) {
  try {
    const url = new URL(href);
    const last = decodeURIComponent(url.pathname.split("/").filter(Boolean).pop() || "");
    return last || href;
  } catch {
    return href;
  }
}

function resolvePlayable(value) {
  const text = value.trim();
  if (!text) return null;
  try {
    const url = new URL(text, window.location.href);
    if (url.protocol === "http:" || url.protocol === "https:") return url.href;
  } catch {
    return null;
  }
  return null;
}

function hasPicture() {
  return video.videoWidth > 0 && video.videoHeight > 0;
}

function clampZoom(zoom) {
  return Math.min(8, Math.max(1, zoom));
}

function normalizeZoom(view) {
  const zoom = clampZoom(view.zoom);
  if (zoom <= 1.001) return { zoom: 1, left: 0, top: 0 };
  const span = 1 / zoom;
  return {
    zoom,
    left: Math.min(Math.max(view.left, 0), 1 - span),
    top: Math.min(Math.max(view.top, 0), 1 - span),
  };
}

function zoomAt(view, newZoom, cursorX, cursorY) {
  const nx = Math.min(1, Math.max(0, cursorX));
  const ny = Math.min(1, Math.max(0, cursorY));
  const u = view.left + nx / view.zoom;
  const v = view.top + ny / view.zoom;
  const zoom = clampZoom(newZoom);
  if (zoom <= 1.001) return { zoom: 1, left: 0, top: 0 };
  const span = 1 / zoom;
  return normalizeZoom({ zoom, left: u - nx * span, top: v - ny * span });
}

function panBy(view, du, dv) {
  if (view.zoom <= 1.001) return { zoom: 1, left: 0, top: 0 };
  return normalizeZoom({ zoom: view.zoom, left: view.left + du, top: view.top + dv });
}

function fitContain(boxW, boxH, srcW, srcH) {
  if (boxW <= 0 || boxH <= 0) return { x: 0, y: 0, w: 1, h: 1 };
  if (srcW <= 0 || srcH <= 0) return { x: 0, y: 0, w: boxW, h: boxH };
  const scale = Math.min(boxW / srcW, boxH / srcH);
  const w = srcW * scale;
  const h = srcH * scale;
  return { x: (boxW - w) / 2, y: (boxH - h) / 2, w, h };
}

function pictureCursor(boxW, boxH, srcW, srcH, px, py) {
  const fit = fitContain(boxW, boxH, srcW, srcH);
  if (px < fit.x || py < fit.y || px > fit.x + fit.w || py > fit.y + fit.h) return null;
  return { nx: (px - fit.x) / fit.w, ny: (py - fit.y) / fit.h };
}

function canPauseZoom() {
  return video.paused && hasPicture();
}

function applyFrameZoom() {
  const stage = document.querySelector("#stage");
  if (frameZoom.zoom <= 1.001 || !hasPicture()) {
    video.style.position = "";
    video.style.left = "";
    video.style.top = "";
    video.style.width = "";
    video.style.height = "";
    video.style.objectFit = "";
    video.style.maxWidth = "";
    video.style.cursor = "";
    zoomBtn.textContent = "放大";
    return;
  }
  const fit = fitContain(stage.clientWidth, stage.clientHeight, video.videoWidth, video.videoHeight);
  const shownW = fit.w * frameZoom.zoom;
  const shownH = fit.h * frameZoom.zoom;
  video.style.position = "absolute";
  video.style.objectFit = "fill";
  video.style.maxWidth = "none";
  video.style.width = `${shownW}px`;
  video.style.height = `${shownH}px`;
  video.style.left = `${fit.x - frameZoom.left * shownW}px`;
  video.style.top = `${fit.y - frameZoom.top * shownH}px`;
  video.style.cursor = "grab";
  zoomBtn.textContent = `${frameZoom.zoom.toFixed(1)}×`;
}

function resetFrameZoom() {
  frameZoom = { zoom: 1, left: 0, top: 0 };
  frameDrag = null;
  applyFrameZoom();
}

function showZoomStatus() {
  if (frameZoom.zoom <= 1.001) setStatus("已恢复原始画面");
  else setStatus(`已放大 ${frameZoom.zoom.toFixed(1)}× · 拖动查看，播放后恢复`);
}

const LOUPE_LEVELS = [2, 3, 4, 6];

function nextLoupeZoom(zoom, steps) {
  let index = 0;
  let best = 100;
  LOUPE_LEVELS.forEach((level, i) => {
    const distance = Math.abs(level - zoom);
    if (distance < best) {
      best = distance;
      index = i;
    }
  });
  return LOUPE_LEVELS[Math.min(LOUPE_LEVELS.length - 1, Math.max(0, index + steps))];
}

function loupeLabel() {
  loupeBtn.textContent = loupeOn ? `${loupeZoom.toFixed(0)}×镜` : "放大镜";
}

function hideLoupeGlass() {
  loupe.hidden = true;
}

function videoPoint(stage, px, py) {
  const fit = fitContain(stage.clientWidth, stage.clientHeight, video.videoWidth, video.videoHeight);
  if (px < fit.x || py < fit.y || px > fit.x + fit.w || py > fit.y + fit.h) return null;
  const nx = (px - fit.x) / fit.w;
  const ny = (py - fit.y) / fit.h;
  const zoom = frameZoom.zoom > 1.001 ? frameZoom.zoom : 1;
  return {
    x: (frameZoom.left + nx / zoom) * video.videoWidth,
    y: (frameZoom.top + ny / zoom) * video.videoHeight,
    displayW: fit.w * zoom,
    displayH: fit.h * zoom,
  };
}

function drawLoupe() {
  if (!loupeOn || !loupePointer || !hasPicture()) {
    hideLoupeGlass();
    return;
  }
  const stage = document.querySelector("#stage");
  const rect = stage.getBoundingClientRect();
  const point = videoPoint(stage, loupePointer.x - rect.left, loupePointer.y - rect.top);
  if (!point) {
    hideLoupeGlass();
    return;
  }
  const lens = 168;
  const srcW = (lens / loupeZoom) * (video.videoWidth / point.displayW);
  const srcH = (lens / loupeZoom) * (video.videoHeight / point.displayH);
  const ctx = loupe.getContext("2d");
  ctx.clearRect(0, 0, loupe.width, loupe.height);
  ctx.drawImage(video, point.x - srcW / 2, point.y - srcH / 2, srcW, srcH, 0, 0, loupe.width, loupe.height);
  loupe.style.left = `${loupePointer.x - lens / 2}px`;
  loupe.style.top = `${loupePointer.y - lens / 2}px`;
  loupe.hidden = false;
}

function requestLoupe() {
  if (!loupeOn || loupeFrame) return;
  const tick = () => {
    loupeFrame = 0;
    drawLoupe();
    if (loupeOn) loupeFrame = requestAnimationFrame(tick);
  };
  loupeFrame = requestAnimationFrame(tick);
}

function toggleLoupe() {
  if (!loupeOn && !hasPicture()) {
    setStatus("先打开一段视频，再使用放大镜");
    return;
  }
  loupeOn = !loupeOn;
  loupeLabel();
  if (!loupeOn) {
    if (loupeFrame) cancelAnimationFrame(loupeFrame);
    loupeFrame = 0;
    loupePointer = null;
    hideLoupeGlass();
    setStatus("已关闭放大镜");
    return;
  }
  setStatus(`放大镜 ${loupeZoom.toFixed(0)}×，在画面上移动，滚轮改倍数`);
  requestLoupe();
}

function stepZoom() {
  if (!canPauseZoom()) {
    setStatus("先暂停，再放大这一帧");
    return;
  }
  let target = 2;
  if (frameZoom.zoom >= 7) target = 1;
  else if (frameZoom.zoom >= 3.5) target = 8;
  else if (frameZoom.zoom >= 1.5) target = 4;
  frameZoom = zoomAt(frameZoom, target, 0.5, 0.5);
  applyFrameZoom();
  showZoomStatus();
}

function updateStage() {
  const picture = hasPicture();
  overlay.hidden = picture;
  if (picture) return;
  const item = current >= 0 ? items[current] : null;
  if (!item) {
    overlayTitle.textContent = "尚未播放";
    overlayHint.textContent = "支持本地文件，也支持 http、https 地址";
    ring.style.setProperty("--p", "0");
    return;
  }
  overlayTitle.textContent = item.name;
  overlayHint.textContent = video.paused ? "音频" : "正在播放音频";
  const progress = video.duration ? Math.min(100, (video.currentTime / video.duration) * 100) : 0;
  ring.style.setProperty("--p", String(progress));
}

function updateClock() {
  const duration = video.duration;
  durationLabel.textContent = formatTime(duration);
  if (!seeking) {
    positionLabel.textContent = formatTime(video.currentTime);
    seek.value = duration ? String(Math.round((video.currentTime / duration) * 10000)) : "0";
  }
  seek.disabled = !Number.isFinite(duration) || duration <= 0;
  if (current >= 0 && Number.isFinite(duration) && duration > 0) items[current].duration = duration;
  updateStage();
  if (current >= 0) paintRow(current);
  updateSubs();
}

function updateTransport() {
  playBtn.textContent = video.paused ? "播放" : "暂停";
  muteBtn.textContent = video.muted ? "取消静音" : "静音";
  loopBtn.textContent = LOOP_TEXT[repeat];
}

function renderList() {
  list.replaceChildren();
  items.forEach((item, index) => {
    const li = document.createElement("li");
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = rowText(item);
    button.title = item.url;
    button.classList.toggle("current", index === current);
    button.classList.toggle("selected", index === selected);
    if (index === current) button.setAttribute("aria-current", "true");
    button.addEventListener("click", () => {
      selected = index;
      renderList();
    });
    button.addEventListener("dblclick", () => playIndex(index));
    button.addEventListener("contextmenu", (event) => {
      event.preventDefault();
      selected = index;
      openContext(event.clientX, event.clientY, index);
      renderList();
    });
    li.appendChild(button);
    list.appendChild(li);
  });
  listEmpty.hidden = items.length > 0;
}

function paintRow(index) {
  const button = list.children[index]?.querySelector("button");
  if (!button || !items[index]) return;
  button.textContent = rowText(items[index]);
}

function rowText(item) {
  return item.duration ? `${item.name}    ${formatTime(item.duration)}` : item.name;
}

function revokeItem(item) {
  if (item.revoke) URL.revokeObjectURL(item.url);
}

function clearItems() {
  items.forEach(revokeItem);
  items.length = 0;
  current = -1;
  selected = -1;
  token += 1;
  wantPlay = false;
  video.removeAttribute("src");
  video.load();
  setHeading("Lumina");
  setStatus("把音视频拖进来，或打开文件、网址");
  positionLabel.textContent = "00:00";
  durationLabel.textContent = "00:00";
  seek.value = "0";
  seek.disabled = true;
  updateTransport();
  updateStage();
  renderList();
  saveSettings({});
}

function addItem(name, url, revoke) {
  items.push({ name, url, revoke: Boolean(revoke), duration: 0 });
}

function playIndex(index) {
  if (index < 0 || index >= items.length) return;
  resetFrameZoom();
  token += 1;
  const myToken = token;
  current = index;
  selected = index;
  const item = items[index];
  wantPlay = true;
  setHeading(item.name);
  setStatus("正在打开…");
  clearSubs();
  video.src = item.url;
  trySidecar(item.url, myToken);
  video.playbackRate = Number(rate.value);
  renderList();
  const pending = video.play();
  if (!pending) return;
  pending.then(() => {
    if (myToken !== token) return;
  }).catch((error) => {
    if (myToken !== token || error.name === "AbortError") return;
    setStatus(error.message || "无法播放", true);
    wantPlay = false;
    updateTransport();
  });
}

function startPlayback() {
  resetFrameZoom();
  wantPlay = true;
  const pending = video.play();
  if (!pending) return;
  pending.catch((error) => {
    if (error.name === "AbortError") return;
    setStatus(error.message || "无法播放", true);
    wantPlay = false;
    updateTransport();
  });
}

function playFromStart() {
  if (video.currentTime > 0.05) {
    const onSeeked = () => {
      video.removeEventListener("seeked", onSeeked);
      if (wantPlay) startPlayback();
    };
    wantPlay = true;
    video.addEventListener("seeked", onSeeked);
    video.currentTime = 0;
    return;
  }
  startPlayback();
}

function togglePlay() {
  if (!video.getAttribute("src")) {
    if (items.length) playIndex(selected >= 0 ? selected : 0);
    return;
  }
  if (video.paused) {
    const atEnd = video.ended || (Number.isFinite(video.duration) && video.currentTime >= video.duration - 0.05);
    if (atEnd) playFromStart();
    else startPlayback();
    return;
  }
  wantPlay = false;
  video.pause();
}

function stopPlayback() {
  wantPlay = false;
  resetFrameZoom();
  video.pause();
  if (Number.isFinite(video.duration)) video.currentTime = 0;
  setStatus(items.length ? "已停止" : "把音视频拖进来，或打开文件、网址");
  updateClock();
  updateTransport();
}

function playPrevious() {
  if (!items.length) return;
  if (current < 0) {
    playIndex(0);
    return;
  }
  if (video.currentTime > 3) {
    video.currentTime = 0;
    if (video.paused) togglePlay();
    return;
  }
  if (current === 0) {
    if (repeat === "all") playIndex(items.length - 1);
    else video.currentTime = 0;
    return;
  }
  playIndex(current - 1);
}

function playNext() {
  if (!items.length) return;
  if (current < 0 || current + 1 >= items.length) {
    if (repeat === "all" || current < 0) playIndex(0);
    return;
  }
  playIndex(current + 1);
}

function seekBy(delta) {
  if (!Number.isFinite(video.duration) || video.duration <= 0) return;
  video.currentTime = Math.min(video.duration, Math.max(0, video.currentTime + delta));
}

function changeVolume(delta) {
  const next = Math.min(100, Math.max(0, Number(volume.value) + delta));
  volume.value = String(next);
  video.volume = next / 100;
  if (next > 0 && video.muted) video.muted = false;
  updateTransport();
  saveSettings({ volume: next, muted: video.muted });
}

function cycleRepeat() {
  repeat = repeat === "off" ? "one" : repeat === "one" ? "all" : "off";
  updateTransport();
  saveSettings({ repeat });
}

function removeAt(index) {
  if (index < 0 || index >= items.length) return;
  const removingCurrent = index === current;
  revokeItem(items[index]);
  items.splice(index, 1);
  if (current > index) current -= 1;
  else if (removingCurrent) current = -1;
  if (selected > index) selected -= 1;
  else if (selected === index) selected = -1;
  if (removingCurrent) {
    if (!items.length) {
      clearItems();
      return;
    }
    playIndex(Math.min(index, items.length - 1));
  } else {
    renderList();
  }
  saveSettings({});
}

function openPlayable(href, name, replace) {
  if (replace) {
    items.forEach(revokeItem);
    items.length = 0;
    current = -1;
  }
  addItem(name || nameFromUrl(href), href, false);
  renderList();
  playIndex(items.length - 1);
  saveSettings({});
}

async function consumeFiles(fileList, replace) {
  const files = Array.from(fileList || []);
  if (!files.length) return;
  if (replace) {
    items.forEach(revokeItem);
    items.length = 0;
    current = -1;
    token += 1;
    wantPlay = false;
  }
  const first = items.length;
  let truncated = false;
  const media = files.filter((file) => MEDIA.test(file.name));
  media.sort((a, b) => (a.webkitRelativePath || a.name).localeCompare(b.webkitRelativePath || b.name, "zh"));
  for (const file of media) {
    if (items.length - first >= 2000) {
      truncated = true;
      break;
    }
    addItem(file.name, URL.createObjectURL(file), true);
  }
  for (const file of files.filter((entry) => PLAYLIST_EXT.test(entry.name))) {
    appendM3u(await file.text());
  }
  renderList();
  if (truncated) setStatus("文件夹里的媒体超过 2000 个，只加入了前 2000 个");
  else if (first === items.length) setStatus("没有可播放的文件", true);
  const playing = !video.paused && Boolean(video.getAttribute("src"));
  if (items.length > first && (replace || !playing)) playIndex(first);
  else saveSettings({});
}

function appendM3u(text) {
  let added = 0;
  text.replace(/^\uFEFF/, "").split(/\r?\n/).forEach((line) => {
    const trimmed = line.trim();
    if (!trimmed || trimmed.startsWith("#")) return;
    const href = resolvePlayable(trimmed);
    if (!href) return;
    addItem(nameFromUrl(href), href, false);
    added += 1;
  });
  if (!added) setStatus("播放列表里没有可用的 http 地址", true);
}

function openContext(x, y, index) {
  contextIndex = index;
  context.hidden = false;
  const copy = document.querySelector("#ctxCopy");
  copy.hidden = !/^https?:/i.test(items[index].url);
  context.style.left = `${x}px`;
  context.style.top = `${y}px`;
}

function hideContext() {
  context.hidden = true;
  contextIndex = -1;
}

function makeToneUrl() {
  const seconds = 4;
  const sampleRate = 44100;
  const frames = sampleRate * seconds;
  const dataBytes = frames * 2;
  const buffer = new ArrayBuffer(44 + dataBytes);
  const view = new DataView(buffer);
  const write = (offset, text) => {
    for (let i = 0; i < text.length; i += 1) view.setUint8(offset + i, text.charCodeAt(i));
  };
  write(0, "RIFF");
  view.setUint32(4, 36 + dataBytes, true);
  write(8, "WAVE");
  write(12, "fmt ");
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  view.setUint32(24, sampleRate, true);
  view.setUint32(28, sampleRate * 2, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  write(36, "data");
  view.setUint32(40, dataBytes, true);
  const notes = [440, 523.25, 659.25, 880];
  for (let i = 0; i < frames; i += 1) {
    const t = i / sampleRate;
    const note = Math.min(3, Math.floor(t));
    const local = t - note;
    const env = Math.max(0, Math.min(local * 20, (1 - local) * 20, 1));
    const sample = Math.sin(2 * Math.PI * notes[note] * t) * 0.3 * env;
    view.setInt16(44 + i * 2, Math.max(-1, Math.min(1, sample)) * 32767, true);
  }
  return URL.createObjectURL(new Blob([buffer], { type: "audio/wav" }));
}

function playTestTone() {
  items.forEach(revokeItem);
  items.length = 0;
  addItem("测试音", makeToneUrl(), true);
  renderList();
  playIndex(0);
}

function showUrlError(text) {
  urlError.hidden = !text;
  urlError.textContent = text || "";
}

function urlHistory() {
  const saved = Array.isArray(settings().urlHistory) ? settings().urlHistory : [];
  const history = [];
  const push = (href) => {
    if (!/^https?:/i.test(href || "")) return;
    if (history.some((item) => item === href)) return;
    if (history.length < 12) history.push(href);
  };
  saved.forEach(push);
  items.forEach((item) => push(item.url));
  return history;
}

function fillUrlHistory() {
  const list = document.querySelector("#urlHistory");
  list.replaceChildren();
  urlHistory().forEach((href) => {
    const option = document.createElement("option");
    option.value = href;
    list.append(option);
  });
}

function rememberUrl(href) {
  const history = urlHistory().filter((item) => item !== href);
  history.unshift(href);
  saveSettings({ urlHistory: history.slice(0, 12) });
  fillUrlHistory();
}

function applyUrl(replace) {
  const text = urlInput.value.trim();
  if (/^ftps?:/i.test(text)) {
    showUrlError("浏览器不能连接 FTP。请用 Lumina.exe 或 LuminaQt，它们会先下载再播放。");
    return;
  }
  const href = resolvePlayable(text);
  if (!href) {
    showUrlError("请输入 http 或 https 地址");
    return;
  }
  showUrlError("");
  rememberUrl(href);
  urlDialog.close();
  if (replace) {
    openPlayable(href, nameFromUrl(href), true);
    return;
  }
  addItem(nameFromUrl(href), href, false);
  renderList();
  saveSettings({});
  setStatus("已加入列表");
}

function toggleFullscreen() {
  if (document.fullscreenElement) {
    document.exitFullscreen();
    return;
  }
  document.documentElement.requestFullscreen().catch(() => {
    setStatus("当前环境不能进入全屏", true);
  });
}

function setListVisible(visible) {
  listWanted = visible;
  document.body.classList.toggle("list-hidden", !visible);
  document.querySelector("#toggleList").textContent = visible ? "隐藏播放列表" : "显示播放列表";
  saveSettings({ listWanted: visible });
}

function noteActivity() {
  lastMove = Date.now();
  if (document.body.classList.contains("chrome-hidden")) {
    document.body.classList.remove("chrome-hidden");
  }
}

function onChromeTick() {
  const fullscreen = Boolean(document.fullscreenElement);
  if (!fullscreen) {
    document.body.classList.remove("chrome-hidden");
    return;
  }
  const hide = !video.paused && !seeking && Date.now() - lastMove > 2200;
  document.body.classList.toggle("chrome-hidden", hide);
}

function loadSettings() {
  const saved = settings();
  const savedVolume = Number.isFinite(saved.volume) ? saved.volume : 80;
  volume.value = String(Math.min(100, Math.max(0, savedVolume)));
  video.volume = Number(volume.value) / 100;
  video.muted = Boolean(saved.muted);
  if (["0.5", "0.75", "1", "1.25", "1.5", "2"].includes(String(saved.rate))) {
    rate.value = String(saved.rate);
  }
  video.playbackRate = Number(rate.value);
  repeat = saved.repeat === "one" || saved.repeat === "all" ? saved.repeat : "off";
  (saved.urls || []).forEach((item) => {
    if (item && resolvePlayable(item.url)) addItem(item.name || nameFromUrl(item.url), item.url, false);
  });
  renderList();
  setListVisible(saved.listWanted !== false);
  updateTransport();
  updateStage();
  if (items.length) setStatus(`已恢复 ${items.length} 项`);
}

function bind() {
  document.querySelector("#openFiles").addEventListener("click", () => {
    closeMenus();
    document.querySelector("#fileInput").click();
  });
  document.querySelector("#addFiles").addEventListener("click", () => {
    closeMenus();
    document.querySelector("#addInput").click();
  });
  document.querySelector("#openDir").addEventListener("click", () => {
    closeMenus();
    document.querySelector("#dirInput").click();
  });
  document.querySelector("#fileInput").addEventListener("change", (event) => {
    consumeFiles(event.target.files, true);
    event.target.value = "";
  });
  document.querySelector("#addInput").addEventListener("change", (event) => {
    consumeFiles(event.target.files, false);
    event.target.value = "";
  });
  document.querySelector("#dirInput").addEventListener("change", (event) => {
    consumeFiles(event.target.files, true);
    event.target.value = "";
  });
  document.querySelector("#openUrl").addEventListener("click", () => {
    closeMenus();
    showUrlError("");
    fillUrlHistory();
    const history = urlHistory();
    if (!urlInput.value && history.length)
      urlInput.value = history[0];
    urlDialog.showModal();
    urlInput.focus();
  });
  document.querySelector("#urlPlay").addEventListener("click", () => applyUrl(true));
  document.querySelector("#urlAdd").addEventListener("click", () => applyUrl(false));
  document.querySelector("#urlCancel").addEventListener("click", () => urlDialog.close());
  document.querySelector("#sampleVideo").addEventListener("click", () => {
    closeMenus();
    openPlayable(sampleUrl("demo.mp4"), "demo.mp4", true);
  });
  document.querySelector("#sampleAudio").addEventListener("click", () => {
    closeMenus();
    openPlayable(sampleUrl("tone.wav"), "tone.wav", true);
  });
  document.querySelector("#clearList").addEventListener("click", () => {
    closeMenus();
    clearItems();
  });
  document.querySelector("#menuToggle").addEventListener("click", () => {
    closeMenus();
    togglePlay();
  });
  document.querySelector("#menuStop").addEventListener("click", () => {
    closeMenus();
    stopPlayback();
  });
  document.querySelector("#menuPrev").addEventListener("click", () => {
    closeMenus();
    playPrevious();
  });
  document.querySelector("#menuNext").addEventListener("click", () => {
    closeMenus();
    playNext();
  });
  document.querySelector("#menuMute").addEventListener("click", () => {
    closeMenus();
    video.muted = !video.muted;
    updateTransport();
    saveSettings({ muted: video.muted });
  });
  document.querySelector("#toggleList").addEventListener("click", () => {
    closeMenus();
    setListVisible(!listWanted);
  });
  document.querySelector("#menuFull").addEventListener("click", () => {
    closeMenus();
    toggleFullscreen();
  });
  document.querySelector("#menuZoom").addEventListener("click", () => {
    closeMenus();
    stepZoom();
  });
  document.querySelector("#menuLoupe").addEventListener("click", () => {
    closeMenus();
    toggleLoupe();
  });
  document.querySelector("#menuSub").addEventListener("click", () => {
    closeMenus();
    subInput.click();
  });
  document.querySelector("#menuSubOff").addEventListener("click", () => {
    closeMenus();
    subsOn = !subsOn;
    document.querySelector("#menuSubOff").textContent = subsOn ? "关闭字幕" : "显示字幕";
    updateSubs();
    setStatus(subsOn ? "字幕已显示" : "字幕已关闭");
  });
  subInput.addEventListener("change", () => {
    const file = subInput.files && subInput.files[0];
    subInput.value = "";
    if (!file) return;
    const reader = new FileReader();
    reader.onload = () => {
      const parsed = parseSubtitles(String(reader.result || ""));
      if (!parsed.length) {
        setStatus("这份字幕里没有可用的时间轴", true);
        return;
      }
      cues = parsed;
      subsOn = true;
      document.querySelector("#menuSubOff").textContent = "关闭字幕";
      setStatus(`已加载 ${cues.length} 条字幕`);
      updateSubs();
    };
    reader.readAsText(file);
  });
  document.querySelector("#showHelp").addEventListener("click", () => {
    closeMenus();
    document.querySelector("#helpText").textContent = HELP;
    document.querySelector("#helpDialog").showModal();
  });
  document.querySelector("#testTone").addEventListener("click", () => {
    closeMenus();
    playTestTone();
  });
  document.querySelector("#showAbout").addEventListener("click", () => {
    closeMenus();
    document.querySelector("#aboutDialog").showModal();
  });

  playBtn.addEventListener("click", togglePlay);
  document.querySelector("#prevBtn").addEventListener("click", playPrevious);
  document.querySelector("#nextBtn").addEventListener("click", playNext);
  document.querySelector("#stopBtn").addEventListener("click", stopPlayback);
  muteBtn.addEventListener("click", () => {
    video.muted = !video.muted;
    updateTransport();
    saveSettings({ muted: video.muted });
  });
  document.querySelector("#fullBtn").addEventListener("click", toggleFullscreen);
  zoomBtn.addEventListener("click", stepZoom);
  loupeBtn.addEventListener("click", toggleLoupe);
  loopBtn.addEventListener("click", cycleRepeat);
  rate.addEventListener("change", () => {
    video.playbackRate = Number(rate.value);
    saveSettings({ rate: rate.value });
  });
  volume.addEventListener("input", () => {
    video.volume = Number(volume.value) / 100;
    if (Number(volume.value) > 0 && video.muted) video.muted = false;
    updateTransport();
    saveSettings({ volume: Number(volume.value), muted: video.muted });
  });
  seek.addEventListener("input", () => {
    seeking = true;
    if (video.duration) positionLabel.textContent = formatTime((video.duration * seek.value) / 10000);
  });
  seek.addEventListener("change", () => {
    seeking = false;
    if (video.duration) video.currentTime = (video.duration * seek.value) / 10000;
  });

  document.querySelector("#ctxPlay").addEventListener("click", () => {
    const index = contextIndex;
    hideContext();
    playIndex(index);
  });
  document.querySelector("#ctxRemove").addEventListener("click", () => {
    const index = contextIndex;
    hideContext();
    removeAt(index);
  });
  document.querySelector("#ctxCopy").addEventListener("click", async () => {
    const index = contextIndex;
    hideContext();
    if (index < 0 || !items[index]) return;
    try {
      await navigator.clipboard.writeText(items[index].url);
      setStatus("已复制地址");
    } catch {
      setStatus("复制失败", true);
    }
  });

  const stage = document.querySelector("#stage");
  stage.addEventListener("dblclick", toggleFullscreen);
  stage.addEventListener("pointermove", (event) => {
    loupePointer = { x: event.clientX, y: event.clientY };
  });
  stage.addEventListener("pointerleave", () => {
    loupePointer = null;
    hideLoupeGlass();
  });
  stage.addEventListener("wheel", (event) => {
    if (loupeOn && hasPicture()) {
      event.preventDefault();
      const steps = event.deltaY < 0 ? 1 : -1;
      loupeZoom = nextLoupeZoom(loupeZoom, steps);
      loupeLabel();
      setStatus(`放大镜 ${loupeZoom.toFixed(0)}×`);
      return;
    }
    if (!canPauseZoom()) return;
    const rect = stage.getBoundingClientRect();
    const cursor = pictureCursor(stage.clientWidth, stage.clientHeight, video.videoWidth, video.videoHeight,
      event.clientX - rect.left, event.clientY - rect.top);
    if (!cursor) return;
    event.preventDefault();
    const steps = event.deltaY < 0 ? 1 : -1;
    frameZoom = zoomAt(frameZoom, frameZoom.zoom * (1.25 ** steps), cursor.nx, cursor.ny);
    applyFrameZoom();
    showZoomStatus();
  }, { passive: false });
  stage.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || frameZoom.zoom <= 1.001 || !canPauseZoom()) return;
    frameDrag = { x: event.clientX, y: event.clientY, view: { ...frameZoom } };
    stage.setPointerCapture(event.pointerId);
    video.style.cursor = "grabbing";
  });
  stage.addEventListener("pointermove", (event) => {
    if (!frameDrag) return;
    const fit = fitContain(stage.clientWidth, stage.clientHeight, video.videoWidth, video.videoHeight);
    if (fit.w <= 1 || fit.h <= 1) return;
    frameZoom = panBy(frameDrag.view,
      -(event.clientX - frameDrag.x) / fit.w / frameDrag.view.zoom,
      -(event.clientY - frameDrag.y) / fit.h / frameDrag.view.zoom);
    applyFrameZoom();
    video.style.cursor = "grabbing";
  });
  const endFrameDrag = () => {
    if (!frameDrag) return;
    frameDrag = null;
    applyFrameZoom();
  };
  stage.addEventListener("pointerup", endFrameDrag);
  stage.addEventListener("pointercancel", endFrameDrag);
  window.addEventListener("resize", applyFrameZoom);
  window.addEventListener("pointermove", noteActivity);
  window.addEventListener("keydown", onKey);
  window.addEventListener("click", (event) => {
    if (!event.target.closest("#context")) hideContext();
    if (!event.target.closest("details.menu")) closeMenus();
  });
  window.addEventListener("dragover", (event) => event.preventDefault());
  window.addEventListener("drop", onDrop);
  document.addEventListener("fullscreenchange", () => {
    noteActivity();
    onChromeTick();
    applyFrameZoom();
  });
  window.setInterval(onChromeTick, 200);

  if (video.textTracks) video.textTracks.addEventListener("addtrack", applyNativeSubs);
  video.addEventListener("loadedmetadata", () => {
    updateClock();
    applyNativeSubs();
  });
  video.addEventListener("durationchange", updateClock);
  video.addEventListener("timeupdate", updateClock);
  video.addEventListener("playing", () => {
    wantPlay = false;
    resetFrameZoom();
    setStatus("正在播放");
    updateTransport();
    updateStage();
  });
  video.addEventListener("pause", () => {
    updateTransport();
    updateStage();
    if (!video.getAttribute("src") || wantPlay || video.ended) return;
    setStatus(hasPicture() ? "已暂停 · 滚轮或「放大」可以放大这一帧" : "已暂停");
  });
  video.addEventListener("ended", onEnded);
  video.addEventListener("error", () => {
    const code = video.error ? video.error.code : 0;
    const text = code === 2 ? "网络错误，地址可能无法访问" :
      code === 3 ? "浏览器解不了这个编码" :
      code === 4 ? "浏览器不支持这个地址或格式" : "无法播放";
    setStatus(text, true);
    wantPlay = false;
    updateTransport();
  });
}

function onEnded() {
  if (current < 0 || wantPlay) return;
  if (repeat === "one") {
    playFromStart();
    return;
  }
  if (current + 1 < items.length || repeat === "all") {
    playNext();
    return;
  }
  setStatus("播放结束");
  updateTransport();
}

function onDrop(event) {
  event.preventDefault();
  const files = event.dataTransfer?.files;
  if (files && files.length) {
    consumeFiles(files, false);
    return;
  }
  const text = event.dataTransfer?.getData("text/uri-list") || event.dataTransfer?.getData("text/plain") || "";
  const href = resolvePlayable(text.split("\n")[0] || "");
  if (href) openPlayable(href, nameFromUrl(href), false);
}

function onKey(event) {
  const tag = document.activeElement ? document.activeElement.tagName : "";
  if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT") return;
  if (event.key === " ") {
    event.preventDefault();
    togglePlay();
  } else if (event.key === "ArrowLeft" && event.ctrlKey) {
    event.preventDefault();
    playPrevious();
  } else if (event.key === "ArrowRight" && event.ctrlKey) {
    event.preventDefault();
    playNext();
  } else if (event.key === "ArrowLeft") {
    event.preventDefault();
    seekBy(event.shiftKey ? -30 : -5);
  } else if (event.key === "ArrowRight") {
    event.preventDefault();
    seekBy(event.shiftKey ? 30 : 5);
  } else if (event.key === "ArrowUp" && !event.ctrlKey) {
    event.preventDefault();
    changeVolume(5);
  } else if (event.key === "ArrowDown" && !event.ctrlKey) {
    event.preventDefault();
    changeVolume(-5);
  } else if (event.key === "m" || event.key === "M") {
    video.muted = !video.muted;
    updateTransport();
    saveSettings({ muted: video.muted });
  } else if (event.key === "n" || event.key === "N") {
    playNext();
  } else if (event.key === "f" || event.key === "F" || event.key === "F11") {
    event.preventDefault();
    toggleFullscreen();
  } else if (event.key === "Escape" && document.fullscreenElement) {
    document.exitFullscreen();
  } else if (event.key === "Delete") {
    removeAt(selected);
  }
}

document.querySelector("#helpText").textContent = HELP;
loadSettings();
bind();
updateTransport();
updateStage();
