"use strict";
Object.defineProperty(exports, "__esModule", { value: true });
const { BaseService } = require("@sdk/baseService.js");
const net = require("net");
const fs = require("fs");

const MARKER = "/tmp/vidaa_app_launcher_boot.log";
const SOCKET = "/var/run/superwatch_socket";
const PAYLOADS = [
    "20:54:20;re.vidaa-app-launcher;",
    "21:53:21;/APPS/re.vidaa-app-launcher.ipk;re.vidaa-app-launcher;"
];

function log(msg) {
    try { fs.appendFileSync(MARKER, new Date().toISOString() + " " + msg + "\n"); } catch (e) {}
}

function daemonRunning() {
    return new Promise((resolve) => {
        let done = false;
        const fin = (v) => { if (!done) { done = true; resolve(v); } };
        const c = net.createConnection(8008, "127.0.0.1", () => {
            c.write("GET /healthz HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        });
        let buf = "";
        c.on("data", d => { buf += d.toString("utf8"); });
        c.on("end", () => fin(buf.indexOf("true") >= 0));
        c.on("error", () => fin(false));
        c.setTimeout(3000, () => { c.destroy(); fin(false); });
    });
}

function sendOne(payload) {
    return new Promise((resolve) => {
        let chunks = [];
        const c = net.createConnection(SOCKET, () => {
            const b = Buffer.from(payload, "utf8");
            const h = Buffer.alloc(4); h.writeUInt32LE(b.length, 0);
            c.write(Buffer.concat([h, b]));
        });
        c.setTimeout(15000);
        c.on("data", d => chunks.push(d));
        c.on("end", () => resolve(Buffer.concat(chunks).toString("utf8").slice(0, 120)));
        c.on("timeout", () => { c.destroy(); resolve("TIMEOUT"); });
        c.on("error", e => resolve("ERR " + e.message));
    });
}

async function arm() {
    for (let i = 1; i <= 36; i++) {
        if (await daemonRunning()) { log("launcher already running"); return; }
        const r1 = await sendOne(PAYLOADS[0]);
        const r2 = await sendOne(PAYLOADS[1]);
        log("attempt " + i + " uninstall=[" + r1 + "] install=[" + r2 + "]");
        await new Promise(r => setTimeout(r, 5000));
        if (await daemonRunning()) { log("ARMED: launcher up"); return; }
    }
    log("GAVE UP after 36 attempts");
}

class VidaaAppLauncher extends BaseService {
    constructor(name, dest) { super(name, dest); }
    async start() {
        log("vidaa_app_launcher start pid=" + process.pid + " uid=" + process.getuid());
        await super.start();
        arm().catch(e => log("arm error: " + e));
    }
}
module.exports = VidaaAppLauncher;
