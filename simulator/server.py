"""Build the host-side ThanhPad model and serve it on loopback: the page, and a
link for one client outside the page that speaks the GATT packets."""
import argparse
import ctypes as c
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import secrets
import socket
import subprocess
import tempfile
import threading
import time

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / "firmware/src"
FILES = {
    "/": (HERE / "index.html", "text/html"),
    "/sim.css": (HERE / "sim.css", "text/css"),
    "/sim.js": (HERE / "sim.js", "text/javascript"),
    "/pad.js": (HERE.parent / "app/pad.js", "text/javascript"),
}
VERSION = re.search(r'CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION="([^"]+)"',
                    (HERE.parent / "firmware/prj.conf").read_text()).group(1).encode()
ACK, BUTTON, ENCODER, STATUS = 0x80, 0x81, 0x82, 0x83
PING, KEY_LEDS = 9, 12
BAD_PACKET = 1
LED_HOLD = 0.9      # main.c drops the client's LEDs 900 ms after the last request
LINK_IDLE = 15.0    # a client that stops asking for notifications has gone
WAIT_MAX = 8.0      # below the socket timeout


def build(directory):
    library = Path(directory) / "board.so"
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-shared", "-fPIC", "-I", SRC, SRC / "protocol.c",
                    HERE / "board.c", "-o", library], check=True)
    lib = c.CDLL(str(library))
    ptr = c.c_void_p
    lib.board_size.restype = c.c_size_t
    lib.board_reset.argtypes = [ptr, c.c_bool]
    lib.board_reset.restype = None
    lib.board_session.argtypes = [ptr]
    lib.board_session.restype = None
    lib.board_apply.argtypes = [ptr, c.c_char_p, c.c_size_t]
    lib.board_screen.argtypes = [ptr]
    lib.board_screen.restype = ptr
    lib.board_info.argtypes = [ptr, ptr]
    lib.board_info.restype = None
    return lib


class Board:
    """One board's C state, and what its page has to be told about."""

    def __init__(self, lib):
        self.state = c.create_string_buffer(lib.board_size())
        lib.board_reset(self.state, False)
        self.revision = 0       # counts what the client changed
        self.leds = 0           # LEDs the client holds on
        self.leds_until = 0.0

    def remote_leds(self):
        return self.leds if time.monotonic() < self.leds_until else 0


class Link:
    """The one client outside the page; firmware allows one connection."""

    def __init__(self):
        self.token = secrets.token_hex(16)
        self.queue = []
        self.seen = time.monotonic()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    disable_nagle_algorithm = True
    timeout = 10

    def log_message(self, *args):
        pass

    def reply(self, data, mime="application/octet-stream"):
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Security-Policy", "default-src 'self'; object-src 'none'")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path not in FILES:
            return self.send_error(404)
        path, mime = FILES[self.path]
        self.reply(path.read_bytes(), mime + "; charset=utf-8")

    def do_POST(self):
        host = f"127.0.0.1:{self.server.server_port}"
        origin = self.headers.get("Origin")
        # A browser always names its Origin on a POST, so only this page gets
        # in from a browser. A native client sends none and may use the link.
        link = origin is None and self.path.startswith("/link/")
        if self.headers.get("Host") == host:
            allowed = origin == "http://" + host or link
        else:
            # Under --lan a phone names this machine by its network address.
            # Only the link opens to it, never the page's own calls.
            allowed = self.server.lan and link
        if not allowed:
            return self.send_error(403)
        try:
            n = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return self.send_error(400)
        if not 0 <= n <= 244:
            return self.send_error(413)
        body = self.rfile.read(n)
        with self.server.lock:
            handle = self.handle_link if self.path.startswith("/link/") else self.handle_board
            result = handle(body)
        if isinstance(result, int):
            return self.send_error(result)
        self.reply(result)

    def wait(self):
        try:
            ms = int(self.headers.get("X-Wait", "5000"))
        except ValueError:
            ms = 5000
        return min(max(ms, 0) / 1000, WAIT_MAX)

    def new_board(self):
        server = self.server
        if len(server.boards) >= 32:
            del server.boards[next(iter(server.boards))]
        token = secrets.token_hex(16)
        server.current = server.boards[token] = Board(server.lib)
        return token

    def live_link(self):
        server = self.server
        if server.link and time.monotonic() - server.link.seen > server.link_idle:
            server.link = None
        return server.link

    def handle_board(self, body):
        server, lib = self.server, self.server.lib
        if self.path == "/new":
            token = self.new_board()
            server.lock.notify_all()
            return token.encode()
        board = server.boards.get(self.headers.get("X-Board"))
        if board is None:
            return 404
        if self.path == "/packet":
            return bytes([lib.board_apply(board.state, body, len(body))])
        if self.path == "/reset":
            lib.board_reset(board.state, True)
            return b""
        if self.path == "/screen":
            return c.string_at(lib.board_screen(board.state), 160 * 80 * 2)
        if self.path == "/info":
            info = c.create_string_buffer(2 + 7 * (1 + 8 * 2))
            lib.board_info(board.state, info)
            return info.raw
        if self.path == "/input":
            # main.c input_event(): keys and the knob's push say down or up,
            # a turn is one event per step. Heard only by a connected client.
            if len(body) != 2 or body[0] > 6:
                return 400
            link = self.live_link()
            if link and board is server.current:
                slot = body[0]
                event = ([BUTTON, slot, 1 if body[1] else 0] if slot < 5
                         else [ENCODER, slot, 0xFF if slot == 5 else 1])
                link.queue.append(bytes([1, *event]))
                server.lock.notify_all()
            return b""
        if self.path == "/watch":
            def state():
                linked = bool(self.live_link()) and board is server.current
                return (board.revision.to_bytes(4, "little")
                        + bytes([linked, board.remote_leds()]))
            end = time.monotonic() + self.wait()
            while state() == body and time.monotonic() < end:
                # Wake for the LEDs' expiry too; nothing announces that.
                server.lock.wait(min(end - time.monotonic(), 0.1) if board.remote_leds()
                                 else end - time.monotonic())
            return state()
        return 404

    def handle_link(self, body):
        server, lib = self.server, self.server.lib
        link = self.live_link()
        if self.path == "/link/connect":
            if link:
                return 409
            if server.current is None:
                self.new_board()
            # main.c on a new session: a half-sent picture or macro is dropped.
            lib.board_session(server.current.state)
            link = server.link = Link()
            server.lock.notify_all()
            return link.token.encode()
        if link is None or self.headers.get("X-Link") != link.token:
            return 404
        link.seen = time.monotonic()
        board = server.current
        if self.path == "/link/disconnect":
            server.link = None
            board.leds = 0
            server.lock.notify_all()
            return b""
        if self.path == "/link/notify":
            end = time.monotonic() + self.wait()
            while not link.queue and server.link is link and time.monotonic() < end:
                server.lock.wait(end - time.monotonic())
                link.seen = time.monotonic()
            sent, link.queue = link.queue, []
            return b"".join(bytes([len(m)]) + m for m in sent)
        if self.path == "/link/write":
            if len(body) < 3:
                return 400
            if body[0] == 1 and body[1] == KEY_LEDS:
                status = 0 if len(body) == 4 else BAD_PACKET
                if not status:
                    board.leds = body[3]
                    board.leds_until = time.monotonic() + LED_HOLD
            else:
                status = lib.board_apply(board.state, body, len(body))
            if not status:
                board.revision = (board.revision + 1) % 2 ** 32
                if body[1] == PING:
                    info = c.create_string_buffer(2 + 7 * (1 + 8 * 2))
                    lib.board_info(board.state, info)
                    # confirmed image, macros armed, backlight, version
                    link.queue.append(bytes([1, STATUS, 1, info.raw[0], info.raw[1]]) + VERSION[:15])
            link.queue.append(bytes([1, ACK, body[2], status]))
            server.lock.notify_all()
            return b""
        return 404


def create(lib, port=0, handler=Handler, lan=False):
    """A simulator ready for serve_forever(): on loopback, or with lan on
    every interface so a phone on the same network reaches the link."""
    http = ThreadingHTTPServer(("0.0.0.0" if lan else "127.0.0.1", port), handler)
    http.lan = lan
    http.lib = lib
    http.boards = {}
    http.current = None         # the newest board: the page last opened
    http.link = None
    http.link_idle = LINK_IDLE
    http.lock = threading.Condition()
    return http


def address():
    """This machine's address on the network; no packet is sent to find it."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("192.0.2.1", 9))
            return probe.getsockname()[0]
        except OSError:
            return "địa-chỉ-máy-này"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--lan", action="store_true",
                        help="let a phone on the same network use the link")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, create(build(tmp), args.port, lan=args.lan) as server:
        print(f"ThanhPad: http://127.0.0.1:{server.server_port}/", flush=True)
        if args.lan:
            print(f"Link cho điện thoại: http://{address()}:{server.server_port}/link/", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
