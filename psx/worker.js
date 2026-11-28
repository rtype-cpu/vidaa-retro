// Runs the PlayStation emulator in a background thread.
// The disc image is read from the TV in pieces, only when the game asks for them.
// (A background thread is the one place a web page may wait for a file read, which the emulator needs.)
"use strict";

var core, files = {}, openFiles = {}, nextFd = 4, logLines = 0;
var diskReads = 0, diskMs = 0;
var CACHE_PIECES = 12, cache = new Map();

function post(msg, transfer) { self.postMessage(msg, transfer || []); }

function xhrSync(name) {
  var x = new XMLHttpRequest();
  x.open("GET", name, false);
  x.responseType = "arraybuffer";
  x.send();
  if (!x.response || !x.response.byteLength || (x.status !== 200 && x.status !== 0)) {
    throw new Error("could not read " + name);
  }
  return new Uint8Array(x.response);
}

// ---------- the files the emulator can see ----------
var disc;   // { size, piece, pieces }
function piece(index) {
  var data = cache.get(index);
  if (data) { cache.delete(index); cache.set(index, data); return data; }
  var t = performance.now();
  data = xhrSync("disc/game." + ("00" + index).slice(-3));
  diskMs += performance.now() - t; diskReads++;
  cache.set(index, data);
  if (cache.size > CACHE_PIECES) { cache.delete(cache.keys().next().value); }
  return data;
}
function readFile(file, position, target) {
  var count = Math.max(0, Math.min(target.length, file.size - position)), done = 0;
  if (file.data) { target.set(file.data.subarray(position, position + count)); return count; }
  while (done < count) {
    var at = position + done, data = piece(Math.floor(at / disc.piece)), offset = at % disc.piece;
    var n = Math.min(count - done, data.length - offset);
    target.set(data.subarray(offset, offset + n), done);
    done += n;
  }
  return count;
}

// ---------- the few system calls the emulator makes ----------
var OK = 0, BADF = 8, INVAL = 28, NOENT = 44;
var DIR = 3, REGULAR = 4, DEVICE = 2;
function view() { return new DataView(core.memory.buffer); }
function bytes(ptr, len) { return new Uint8Array(core.memory.buffer, ptr, len); }
function text(ptr, len) { return new TextDecoder().decode(bytes(ptr, len).slice()); }
function join(base, path) {
  var parts = (base + "/" + path).split("/").filter(function (p) { return p && p !== "."; });
  return parts.join("/");
}
function pathOf(fd) { return fd === 3 ? "" : (openFiles[fd] ? openFiles[fd].path : null); }
function stat(file, ptr) {
  var v = view();
  bytes(ptr, 64).fill(0);
  v.setUint8(ptr + 16, file.dir ? DIR : REGULAR);
  v.setBigUint64(ptr + 24, 1n, true);
  v.setBigUint64(ptr + 32, BigInt(file.dir ? 0 : file.size), true);
}
function eachBuffer(iovs, count, fn) {
  var v = view(), total = 0;
  for (var i = 0; i < count; i++) {
    var ptr = v.getUint32(iovs + i * 8, true), len = v.getUint32(iovs + i * 8 + 4, true);
    var n = fn(bytes(ptr, len));
    total += n;
    if (n < len) { break; }
  }
  return total;
}
var wasi = {
  environ_sizes_get: function (count, size) { view().setUint32(count, 0, true); view().setUint32(size, 0, true); return OK; },
  environ_get: function () { return OK; },
  clock_time_get: function (id, precision, out) {
    var ms = id === 0 ? Date.now() : performance.now();
    view().setBigUint64(out, BigInt(Math.round(ms * 1000)) * 1000n, true);
    return OK;
  },
  proc_exit: function (code) { throw new Error("the emulator stopped, code " + code); },
  fd_prestat_get: function (fd, out) {
    if (fd !== 3) { return BADF; }
    view().setUint32(out, 0, true); view().setUint32(out + 4, 1, true);
    return OK;
  },
  fd_prestat_dir_name: function (fd, ptr, len) { if (fd !== 3) { return BADF; } bytes(ptr, 1)[0] = 47; return OK; },
  path_open: function (dirfd, dirflags, ptr, len, oflags, rights, inherit, fdflags, out) {
    var base = pathOf(dirfd);
    if (base === null) { return BADF; }
    var path = join(base, text(ptr, len)), file = files[path];
    if (!file && (oflags & 1) && path.indexOf("save/") === 0) { file = files[path] = { data: new Uint8Array(0), size: 0 }; }
    if (!file) { return NOENT; }
    if ((oflags & 8) && !file.dir) { file.data = new Uint8Array(0); file.size = 0; }
    openFiles[nextFd] = { path: path, file: file, position: 0 };
    view().setUint32(out, nextFd++, true);
    return OK;
  },
  path_filestat_get: function (dirfd, flags, ptr, len, out) {
    var base = pathOf(dirfd);
    if (base === null) { return BADF; }
    var file = files[join(base, text(ptr, len))];
    if (!file) { return NOENT; }
    stat(file, out);
    return OK;
  },
  fd_filestat_get: function (fd, out) {
    if (fd === 3) { stat(files[""], out); return OK; }
    if (!openFiles[fd]) { return BADF; }
    stat(openFiles[fd].file, out);
    return OK;
  },
  fd_fdstat_get: function (fd, out) {
    var type = fd < 3 ? DEVICE : fd === 3 ? DIR : openFiles[fd] ? (openFiles[fd].file.dir ? DIR : REGULAR) : 0;
    if (!type) { return BADF; }
    bytes(out, 24).fill(0);
    view().setUint8(out, type);
    view().setBigUint64(out + 8, 0xffffffffn, true); view().setBigUint64(out + 16, 0xffffffffn, true);
    return OK;
  },
  fd_fdstat_set_flags: function () { return OK; },
  fd_close: function (fd) { delete openFiles[fd]; return OK; },
  fd_read: function (fd, iovs, count, out) {
    var o = openFiles[fd];
    if (fd === 0) { view().setUint32(out, 0, true); return OK; }
    if (!o) { return BADF; }
    var total = eachBuffer(iovs, count, function (buf) { var n = readFile(o.file, o.position, buf); o.position += n; return n; });
    view().setUint32(out, total, true);
    return OK;
  },
  fd_write: function (fd, iovs, count, out) {
    var o = openFiles[fd];
    var total = eachBuffer(iovs, count, function (buf) {
      if (fd === 1 || fd === 2) {
        if (logLines < 60) { logLines++; post({ type: "log", text: new TextDecoder().decode(buf.slice()).trim() }); }
      } else if (o && o.file.data) {
        var end = o.position + buf.length;
        if (end > o.file.data.length) { var bigger = new Uint8Array(end); bigger.set(o.file.data); o.file.data = bigger; }
        o.file.data.set(buf, o.position); o.position = end; o.file.size = o.file.data.length;
      }
      return buf.length;
    });
    view().setUint32(out, total, true);
    return OK;
  },
  fd_seek: function (fd, offset, whence, out) {
    var o = openFiles[fd];
    if (!o) { return BADF; }
    var from = whence === 0 ? 0 : whence === 1 ? o.position : o.file.size;
    var position = from + Number(offset);
    if (position < 0) { return INVAL; }
    o.position = position;
    view().setBigUint64(out, BigInt(position), true);
    return OK;
  },
  fd_readdir: function (fd, buf, len, cookie, used) {
    var base = pathOf(fd);
    if (base === null) { return BADF; }
    var names = Object.keys(files).filter(function (p) {
      return p && p.indexOf(base ? base + "/" : "") === 0 && p.slice(base ? base.length + 1 : 0).indexOf("/") < 0;
    });
    var written = 0;
    for (var i = Number(cookie); i < names.length && written < len; i++) {
      var name = new TextEncoder().encode(names[i].slice(names[i].lastIndexOf("/") + 1));
      var entry = new Uint8Array(24 + name.length), v = new DataView(entry.buffer);
      v.setBigUint64(0, BigInt(i + 1), true); v.setBigUint64(8, BigInt(i + 1), true);
      v.setUint32(16, name.length, true); v.setUint8(20, files[names[i]].dir ? DIR : REGULAR);
      entry.set(name, 24);
      var n = Math.min(entry.length, len - written);
      bytes(buf + written, n).set(entry.subarray(0, n));
      written += n;
    }
    view().setUint32(used, written, true);
    return OK;
  }
};

// ---------- running ----------
function load() {
  var started = performance.now();
  disc = JSON.parse(new TextDecoder().decode(xhrSync("disc/info.json")));
  var bios = xhrSync("system/scph1001.bin");
  files = {
    "": { dir: true }, "system": { dir: true }, "disc": { dir: true }, "save": { dir: true },
    "system/scph1001.bin": { data: bios, size: bios.length },
    "disc/game.chd": { size: disc.size }
  };
  var wasm = xhrSync("vendor/pcsx.wasm");
  return WebAssembly.instantiate(wasm, { wasi_snapshot_preview1: wasi }).then(function (res) {
    core = res.instance.exports;
    core._initialize();
    core.web_init();
    var fps = core.web_load();
    if (!fps) { throw new Error("the game was not accepted"); }
    post({ type: "ready", fps: fps / 1000, loadMs: Math.round(performance.now() - started) });
  });
}

function tick(m) {
  var audio = [], samples = 0;
  diskReads = 0; diskMs = 0;
  var t = performance.now();
  for (var i = 0; i < m.buttons.length; i++) {
    // When catching up, only the last frame is drawn.
    core.web_run(m.buttons[i], i === m.buttons.length - 1 ? 1 : 0);
    var n = core.web_audio_frames();
    if (n) { audio.push(new Int16Array(core.memory.buffer, core.web_audio(), n * 2).slice()); samples += n * 2; }
  }
  var ms = performance.now() - t;
  var out = { type: "frame", frames: m.buttons.length, ms: ms, diskMs: diskMs, diskReads: diskReads,
              memoryMB: Math.round(core.memory.buffer.byteLength / 1048576) };
  var sound = new Int16Array(samples), at = 0;
  audio.forEach(function (a) { sound.set(a, at); at += a.length; });
  out.audio = sound;
  var ptr = core.web_video(), transfer = [sound.buffer];
  if (ptr) {
    var w = core.web_width(), h = core.web_height(), row = core.web_pitch() / 2;
    var source = new Uint16Array(core.memory.buffer, ptr, row * (h - 1) + w), picture = new Uint16Array(w * h);
    for (var y = 0; y < h; y++) { picture.set(source.subarray(y * row, y * row + w), y * w); }
    out.video = picture; out.width = w; out.height = h; transfer.push(picture.buffer);
  }
  post(out, transfer);
}

self.onmessage = function (e) {
  var fail = function (err) { post({ type: "error", text: String(err && err.message ? err.message : err) }); };
  try {
    if (e.data.type === "load") { load().catch(fail); }
    else if (e.data.type === "tick") { tick(e.data); }
  } catch (err) { fail(err); }
};
