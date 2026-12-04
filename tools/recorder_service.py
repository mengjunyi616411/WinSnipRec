"""recorder_service.py —— 录制核心的常驻服务，通过命名管道给外部前端下命令。

架构
====
    C++ 前端 (shell.exe)  ──命名管道──>  本服务  ──>  winsnip.core.recorder.Recorder

为什么做成独立进程：
  · 录制核心是 Python（mss + ffmpeg 管道），C++ 侧不需要重复实现一遍
  · 录制期间 UI 不能卡，独立进程各自跑各自的循环
  · 崩了互不影响

协议
====
命名管道名：``\\\\.\\pipe\\WinSnipRecRecorder``

每条消息 = 4 字节小端长度（不含自身）+ UTF-8 JSON 正文。
一问一答：客户端发一条命令，服务回一条结果。

命令（JSON 对象，``cmd`` 字段区分）::

    {"cmd": "ping"}
    {"cmd": "start", "x": 100, "y": 100, "w": 800, "h": 600,
     "fps": 30, "crf": 20, "capture_cursor": true, "out_dir": "..."}
    {"cmd": "pause"}
    {"cmd": "resume"}
    {"cmd": "stop"}
    {"cmd": "discard"}
    {"cmd": "status"}
    {"cmd": "quit"}

回复::

    {"ok": true, "state": "recording", "elapsed": 12.3,
     "frames": 369, "file": "...", "error": null}

用法::

    python tools/recorder_service.py            # 前台跑
    python tools/recorder_service.py --once     # 处理一条命令就退出（调试用）
"""

from __future__ import annotations

import ctypes
import ctypes.wintypes as wintypes
import json
import os
import struct
import sys
import threading
import time
import traceback

PIPE_NAME = r"\\.\pipe\WinSnipRecRecorder"
BUFFER_SIZE = 65536

# ---------------------------------------------------------------------------
# Win32 命名管道（用 ctypes 直接调，不依赖 pywin32）
# ---------------------------------------------------------------------------
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

PIPE_ACCESS_DUPLEX = 0x00000003
PIPE_TYPE_BYTE = 0x00000000
PIPE_READMODE_BYTE = 0x00000000
PIPE_WAIT = 0x00000000
PIPE_UNLIMITED_INSTANCES = 255
ERROR_PIPE_CONNECTED = 535
INVALID_HANDLE_VALUE = wintypes.HANDLE(-1).value

kernel32.CreateNamedPipeW.restype = wintypes.HANDLE
kernel32.CreateNamedPipeW.argtypes = [
    wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
    wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p,
]
kernel32.ConnectNamedPipe.restype = wintypes.BOOL
kernel32.ConnectNamedPipe.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
kernel32.DisconnectNamedPipe.restype = wintypes.BOOL
kernel32.DisconnectNamedPipe.argtypes = [wintypes.HANDLE]
kernel32.ReadFile.restype = wintypes.BOOL
kernel32.ReadFile.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
    ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p,
]
kernel32.WriteFile.restype = wintypes.BOOL
kernel32.WriteFile.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
    ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p,
]
kernel32.CloseHandle.restype = wintypes.BOOL
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]


def _read_exact(handle, n: int) -> bytes:
    buf = bytearray(n)
    got = 0
    while got < n:
        chunk = (ctypes.c_char * (n - got))()
        read = wintypes.DWORD(0)
        ok = kernel32.ReadFile(handle, chunk, n - got, ctypes.byref(read), None)
        if not ok or read.value == 0:
            raise ConnectionError("pipe closed")
        buf[got:got + read.value] = bytes(chunk[:read.value])
        got += read.value
    return bytes(buf)


def _write_all(handle, data: bytes) -> None:
    off = 0
    while off < len(data):
        chunk = data[off:]
        written = wintypes.DWORD(0)
        ok = kernel32.WriteFile(handle, chunk, len(chunk), ctypes.byref(written), None)
        if not ok or written.value == 0:
            raise ConnectionError("pipe write failed")
        off += written.value


def read_message(handle) -> dict:
    header = _read_exact(handle, 4)
    size = struct.unpack("<I", header)[0]
    if size == 0 or size > 16 * 1024 * 1024:
        raise ValueError(f"bad message size {size}")
    body = _read_exact(handle, size)
    return json.loads(body.decode("utf-8"))


def write_message(handle, obj: dict) -> None:
    body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
    _write_all(handle, struct.pack("<I", len(body)) + body)


# ---------------------------------------------------------------------------
# 录制会话
# ---------------------------------------------------------------------------
class Session:
    """持有一个 Recorder，把命令翻译成方法调用。"""

    def __init__(self) -> None:
        self._recorder = None
        self._lock = threading.RLock()
        self._started_at = 0.0

    # -- 内部 --
    def _ensure_app(self) -> None:
        # Recorder 是 QObject，必须先有 QCoreApplication
        from PySide6.QtCore import QCoreApplication

        self._app = QCoreApplication.instance() or QCoreApplication(sys.argv[:1])

    def _snapshot(self) -> dict:
        rec = self._recorder
        if rec is None:
            return {
                "ok": True, "state": "idle", "elapsed": 0.0,
                "frames": 0, "file": None, "error": None,
            }
        try:
            state = rec.state.value if hasattr(rec.state, "value") else str(rec.state)
            return {
                "ok": True,
                "state": state,
                "elapsed": round(float(rec.elapsed), 2),
                "frames": int(rec.frames_recorded),
                "file": rec.output_path or None,
                "error": rec.error_message or None,
            }
        except Exception as exc:  # noqa: BLE001
            return {"ok": False, "state": "error", "error": str(exc)}

    # -- 命令 --
    def handle(self, msg: dict) -> dict:
        cmd = (msg.get("cmd") or "").strip().lower()
        with self._lock:
            try:
                if cmd == "ping":
                    return {"ok": True, "pong": True, "pid": os.getpid()}
                if cmd == "start":
                    return self._start(msg)
                if cmd == "pause":
                    if self._recorder:
                        self._recorder.pause()
                    return self._snapshot()
                if cmd == "resume":
                    if self._recorder:
                        self._recorder.resume()
                    return self._snapshot()
                if cmd == "stop":
                    return self._stop()
                if cmd == "discard":
                    if self._recorder:
                        self._recorder.discard()
                        self._recorder = None
                    return {"ok": True, "state": "idle"}
                if cmd == "status":
                    return self._snapshot()
                if cmd == "quit":
                    return {"ok": True, "quitting": True}
                return {"ok": False, "error": f"unknown cmd {cmd!r}"}
            except Exception as exc:  # noqa: BLE001
                return {
                    "ok": False,
                    "error": f"{type(exc).__name__}: {exc}",
                    "trace": traceback.format_exc(limit=3),
                }

    def _start(self, msg: dict) -> dict:
        if self._recorder is not None:
            snap = self._snapshot()
            if snap.get("state") in ("recording", "paused"):
                return {"ok": False, "error": "already recording", **snap}

        self._ensure_app()
        from winsnip.core.recorder import Recorder

        x = int(msg.get("x", 0))
        y = int(msg.get("y", 0))
        w = int(msg.get("w", 0))
        h = int(msg.get("h", 0))
        if w <= 0 or h <= 0:
            return {"ok": False, "error": "invalid region"}

        out_dir = msg.get("out_dir") or os.path.join(
            os.environ.get("USERPROFILE", os.path.expanduser("~")), "Videos", "录制")
        os.makedirs(out_dir, exist_ok=True)
        stamp = time.strftime("%Y%m%d_%H%M%S")
        out_path = os.path.join(out_dir, f"录屏_{stamp}.mp4")

        rec = Recorder(
            rect=(x, y, w, h),
            fps=int(msg.get("fps", 30)),
            crf=int(msg.get("crf", 20)),
            capture_cursor=bool(msg.get("capture_cursor", True)),
            out_path=out_path,
        )
        rec.start()
        self._recorder = rec
        self._started_at = time.monotonic()
        out = self._snapshot()
        out["file"] = out_path
        return out

    def _stop(self) -> dict:
        rec = self._recorder
        if rec is None:
            return {"ok": True, "state": "idle", "file": None}
        try:
            path = rec.stop()
            self._recorder = None
            return {"ok": True, "state": "idle", "file": path}
        except Exception as exc:  # noqa: BLE001
            self._recorder = None
            return {"ok": False, "state": "idle", "error": str(exc)}


# ---------------------------------------------------------------------------
# 管道服务主循环
# ---------------------------------------------------------------------------
def _serve_connection(handle, session: Session, should_quit: list) -> None:
    """一个连接一个线程：主循环可以立刻回去接下一个连接。

    单线程版本会让"先 ping 再 status"这种连续调用失败 ——
    第一次调用把管道实例占住了，第二次 WaitNamedPipe 拿不到新实例。
    """
    try:
        while True:
            try:
                msg = read_message(handle)
            except (ConnectionError, ValueError):
                break
            reply = session.handle(msg)
            try:
                write_message(handle, reply)
            except ConnectionError:
                break
            if (msg.get("cmd") or "").lower() == "quit":
                should_quit.append(True)
                break
    finally:
        kernel32.DisconnectNamedPipe(handle)
        kernel32.CloseHandle(handle)


def serve_forever(session: Session, should_quit: list) -> None:
    while not should_quit:
        handle = kernel32.CreateNamedPipeW(
            PIPE_NAME,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES,
            BUFFER_SIZE, BUFFER_SIZE,
            0, None,
        )
        if handle == INVALID_HANDLE_VALUE:
            raise OSError(f"CreateNamedPipeW failed: {ctypes.get_last_error()}")

        ok = kernel32.ConnectNamedPipe(handle, None)
        if not ok:
            err = ctypes.get_last_error()
            if err != ERROR_PIPE_CONNECTED:
                kernel32.CloseHandle(handle)
                raise OSError(f"ConnectNamedPipe failed: {err}")

        threading.Thread(
            target=_serve_connection,
            args=(handle, session, should_quit),
            daemon=True,
        ).start()


def main(argv: list[str]) -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if root not in sys.path:
        sys.path.insert(0, root)

    session = Session()
    should_quit: list = []

    print(f"[service] listening on {PIPE_NAME}", flush=True)
    try:
        serve_forever(session, should_quit)
    except OSError as exc:
        print(f"[service] pipe error: {exc}", flush=True)
    except KeyboardInterrupt:
        pass

    # 退出前把手上的录制收掉，避免留下半截 MP4
    session.handle({"cmd": "stop"})
    print("[service] bye", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
