#!/usr/bin/env python3
"""LS027 USB 实时预览：电脑端把图片转成 1-bit 帧，经 USB 推到外接屏。

设备上：主菜单 d 进入 LS027，再按 u 进入 USB 预览。

用法：
  python3 scripts/ls027_preview.py
  python3 scripts/ls027_preview.py --watch design/logo_256.png
  python3 scripts/ls027_preview.py --send design/logo_256.png
"""

from __future__ import annotations

import argparse
import json
import mimetypes
import struct
import sys
import threading
import time
import webbrowser
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("需要 pyserial：pip install pyserial", file=sys.stderr)
    sys.exit(1)

W, H = 400, 240
FRAME_BYTES = W * H // 8
HTML = Path(__file__).with_name("ls027_preview.html")
IMAGE_EXTS = {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp", ".svg"}


class LinkError(Exception):
    pass


def find_port() -> str | None:
    for p in list_ports.comports():
        if p.vid == 0x303A and p.pid == 0x1001:
            return p.device
    return None


class Link:
    """串口链路。每次发送一个包并等待设备应答。"""

    def __init__(self, port: str | None):
        self.fixed_port = port
        self.ser: serial.Serial | None = None
        self.seq = 0
        self.rx = b""

    @property
    def port(self) -> str:
        return self.ser.port if self.ser else ""

    def open(self) -> None:
        if self.ser:
            return
        port = self.fixed_port or find_port()
        if not port:
            raise LinkError("未找到 Cardputer 的 USB 串口")
        ser = serial.Serial()
        ser.port = port
        ser.baudrate = 115200
        ser.timeout = 0.05
        ser.write_timeout = 1.5
        # 保持默认 DTR/RTS；预先拉低会让 ESP32-S3 复位
        try:
            ser.open()
        except (serial.SerialException, OSError) as e:
            raise LinkError(f"无法打开 {port}：{e}") from e
        self.ser = ser
        self.rx = b""

    def close(self) -> None:
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
        self.ser = None

    def request(self, cmd: bytes, payload: bytes = b"", timeout: float = 0.6) -> str:
        self.open()
        assert self.ser
        self.seq = (self.seq + 1) & 0xFF
        head = b"LS27" + cmd + bytes([self.seq]) + struct.pack("<H", len(payload))
        body = head + payload
        pkt = body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)
        try:
            self.ser.reset_input_buffer()
            self.rx = b""
            self.ser.write(pkt)
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                data = self.ser.read(self.ser.in_waiting or 1)
                if not data:
                    continue
                self.rx += data
                while b"\n" in self.rx:
                    line, self.rx = self.rx.split(b"\n", 1)
                    parts = line.decode("ascii", "ignore").strip().split()
                    if len(parts) == 4 and parts[0] == "LS27" and parts[2] == str(self.seq):
                        if parts[1] == "OK":
                            return parts[3]
                        raise LinkError(f"设备拒绝：{parts[3]}")
        except (serial.SerialException, OSError) as e:
            self.close()
            raise LinkError(f"串口中断：{e}") from e
        raise LinkError("设备无应答，请在 LS027 里按 u 进入 USB 预览")

    def ping(self) -> str:
        return self.request(b"P", timeout=0.4)

    def send_frame(self, frame: bytes) -> None:
        if len(frame) != FRAME_BYTES:
            raise ValueError("frame size")
        self.request(b"F", frame, timeout=1.5)


class Session:
    def __init__(self, port: str | None):
        self.link = Link(port)
        self.cond = threading.Condition()
        self.frame: bytes | None = None
        self.rev = 0
        self.sent_rev = 0
        self.enabled = True
        self.connected = False
        self.error = "正在连接…"
        self.frames = 0
        self.last_ms = 0
        self.watch_path: Path | None = None
        self.watch_files: list[Path] = []
        self.watch_sig: tuple = ()
        self.watch_rev = 0

    def push(self, frame: bytes) -> int:
        with self.cond:
            self.frame = frame
            self.rev += 1
            self.cond.notify()
            return self.rev

    def set_watch(self, raw: str) -> None:
        raw = raw.strip()
        path = Path(raw).expanduser().resolve() if raw else None
        if path is not None:
            if not path.exists():
                raise ValueError(f"路径不存在：{path}")
            if path.is_file() and path.suffix.lower() not in IMAGE_EXTS:
                raise ValueError("只支持图片文件或文件夹")
        with self.cond:
            self.watch_path = path
            self.watch_sig = ()
            self.watch_files = []
            self.watch_rev += 1
        self.scan_watch()

    def scan_watch(self) -> None:
        with self.cond:
            path = self.watch_path
        if path is None:
            return
        try:
            if path.is_dir():
                files = sorted(p for p in path.iterdir() if p.is_file() and p.suffix.lower() in IMAGE_EXTS)[:40]
            elif path.is_file():
                files = [path]
            else:
                return  # 保存过程中文件可能短暂消失
            sig = tuple((str(p), p.stat().st_mtime_ns, p.stat().st_size) for p in files)
        except OSError:
            return
        if any(s[2] == 0 for s in sig):
            return
        with self.cond:
            if path == self.watch_path and sig != self.watch_sig:
                self.watch_sig = sig
                self.watch_files = files
                self.watch_rev += 1

    def status(self) -> dict:
        with self.cond:
            return {
                "enabled": self.enabled,
                "connected": self.connected,
                "port": self.link.port,
                "error": self.error,
                "frames": self.frames,
                "ms": self.last_ms,
                "pending": self.rev != self.sent_rev,
                "watch": {
                    "path": str(self.watch_path or ""),
                    "rev": self.watch_rev,
                    "files": [
                        {"name": p.name, "key": s[0], "ver": f"{s[1]}-{s[2]}"}
                        for p, s in zip(self.watch_files, self.watch_sig)
                    ],
                },
            }

    def run(self) -> None:
        next_ping = 0.0
        while True:
            self.scan_watch()
            with self.cond:
                if not (self.connected and self.rev != self.sent_rev):
                    self.cond.wait(0.25)
                frame, rev = self.frame, self.rev
                need = self.connected and rev != self.sent_rev
                enabled = self.enabled
            if not enabled:
                self.link.close()
                next_ping = 0.0
                continue
            try:
                if not need and time.monotonic() >= next_ping:
                    state = self.link.ping()
                    next_ping = time.monotonic() + 1.0
                    with self.cond:
                        if not self.enabled:
                            continue
                        self.connected = True
                        self.error = ""
                        if state == "wait" and self.frame is not None:
                            self.sent_rev = 0
                        frame, rev = self.frame, self.rev
                        need = rev != self.sent_rev
                if need and frame is not None:
                    t0 = time.monotonic()
                    self.link.send_frame(frame)
                    with self.cond:
                        self.sent_rev = rev
                        self.frames += 1
                        self.last_ms = int((time.monotonic() - t0) * 1000)
                    next_ping = time.monotonic() + 1.0
            except LinkError as e:
                with self.cond:
                    self.connected = False
                    if self.enabled:
                        self.error = str(e)
                    self.sent_rev = 0
                next_ping = time.monotonic() + 1.0


def make_handler(session: Session, http_port: int):
    allowed = {f"127.0.0.1:{http_port}", f"localhost:{http_port}"}

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def reply(self, code: int, body: bytes, ctype: str = "application/json") -> None:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.end_headers()
            self.wfile.write(body)

        def json(self, obj, code: int = 200) -> None:
            self.reply(code, json.dumps(obj, ensure_ascii=False).encode())

        def trusted(self) -> bool:
            if self.headers.get("Host") not in allowed:
                return False
            origin = self.headers.get("Origin")
            return origin is None or origin.removeprefix("http://") in allowed

        def do_GET(self):
            if not self.trusted():
                return self.json({"error": "forbidden"}, 403)
            url = urlparse(self.path)
            if url.path == "/":
                return self.reply(200, HTML.read_bytes(), "text/html; charset=utf-8")
            if url.path == "/api/status":
                return self.json(session.status())
            if url.path == "/api/watch":
                key = parse_qs(url.query).get("key", [""])[0]
                with session.cond:
                    match = next((p for p in session.watch_files if str(p) == key), None)
                if match is None:
                    return self.json({"error": "not found"}, 404)
                try:
                    data = match.read_bytes()
                except OSError:
                    return self.json({"error": "read failed"}, 503)
                ctype = mimetypes.guess_type(match.name)[0] or "application/octet-stream"
                return self.reply(200, data, ctype)
            self.json({"error": "not found"}, 404)

        def do_POST(self):
            if not self.trusted() or self.headers.get("X-LS027") != "1":
                return self.json({"error": "forbidden"}, 403)
            length = int(self.headers.get("Content-Length") or 0)
            if length > 64 * 1024:
                return self.json({"error": "too large"}, 413)
            body = self.rfile.read(length)
            if self.path == "/api/frame":
                if len(body) != FRAME_BYTES:
                    return self.json({"error": "bad frame"}, 400)
                return self.json({"rev": session.push(body)})
            if self.path == "/api/link":
                on = bool(json.loads(body or b"{}").get("enabled"))
                with session.cond:
                    session.enabled = on
                    session.connected = False
                    session.sent_rev = 0
                    session.error = "正在连接…" if on else "已释放串口"
                    session.cond.notify()
                return self.json(session.status())
            if self.path == "/api/watch":
                try:
                    session.set_watch(json.loads(body or b"{}").get("path", ""))
                except (ValueError, AttributeError) as e:
                    return self.json({"error": str(e)}, 400)
                return self.json(session.status())
            self.json({"error": "not found"}, 404)

    return Handler


def image_to_frame(path: Path, threshold: int, dither: bool, invert: bool) -> bytes:
    try:
        from PIL import Image
    except ImportError:
        sys.exit("--send 需要 Pillow：pip install pillow")
    img = Image.open(path).convert("RGBA")
    alpha = img.getchannel("A")
    if alpha.getextrema()[0] < 255:
        # 透明底上的浅色图标按透明度取墨
        gray = img.convert("L")
        hist = gray.histogram(mask=alpha.point(lambda a: 255 if a > 128 else 0))
        total = sum(hist) or 1
        mean = sum(i * n for i, n in enumerate(hist)) / total
        if mean > 160:
            gray = alpha.point(lambda a: 255 - a)
        else:
            bg = Image.new("RGBA", img.size, "white")
            gray = Image.alpha_composite(bg, img).convert("L")
    else:
        gray = img.convert("L")
    if gray.width > W or gray.height > H:
        gray.thumbnail((W, H), Image.LANCZOS)
    canvas = Image.new("L", (W, H), 255)
    canvas.paste(gray, ((W - gray.width) // 2, (H - gray.height) // 2))
    if invert:
        canvas = canvas.point(lambda v: 255 - v)
    if dither:
        mono = canvas.convert("1", dither=Image.FLOYDSTEINBERG)
    else:
        mono = canvas.point(lambda v: 255 if v >= threshold else 0).convert("1", dither=Image.NONE)
    px = mono.load()
    out = bytearray(FRAME_BYTES)
    for y in range(H):
        for x in range(W):
            if px[x, y]:
                out[(y * W + x) >> 3] |= 1 << (x & 7)
    return bytes(out)


def main() -> None:
    ap = argparse.ArgumentParser(description="LS027 USB 实时预览")
    ap.add_argument("--port", help="串口，默认自动查找 Cardputer")
    ap.add_argument("--http", type=int, default=8027, help="本地网页端口")
    ap.add_argument("--watch", help="监听图片文件或文件夹，保存后自动刷新")
    ap.add_argument("--send", type=Path, help="直接推送一张图片后退出")
    ap.add_argument("--threshold", type=int, default=128)
    ap.add_argument("--dither", action="store_true")
    ap.add_argument("--invert", action="store_true")
    ap.add_argument("--no-browser", action="store_true")
    args = ap.parse_args()

    if args.send:
        frame = image_to_frame(args.send, args.threshold, args.dither, args.invert)
        link = Link(args.port)
        try:
            link.ping()
            link.send_frame(frame)
            print(f"已推送到 {link.port}")
        except LinkError as e:
            sys.exit(str(e))
        finally:
            link.close()
        return

    session = Session(args.port)
    if args.watch:
        try:
            session.set_watch(args.watch)
        except ValueError as e:
            sys.exit(str(e))
    server = ThreadingHTTPServer(("127.0.0.1", args.http), make_handler(session, args.http))
    threading.Thread(target=session.run, daemon=True).start()
    url = f"http://127.0.0.1:{args.http}/"
    print(f"LS027 预览：{url}  （设备上 d → u，Ctrl+C 退出）")
    if not args.no_browser:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        session.link.close()


if __name__ == "__main__":
    main()
