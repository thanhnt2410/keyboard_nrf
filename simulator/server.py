"""Build the host-side ThanhPad model and serve only simulator assets on loopback."""
import argparse
import ctypes as c
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import secrets
import subprocess
import tempfile
import threading

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / "firmware/src"
FILES = {
    "/": (HERE / "index.html", "text/html"),
    "/sim.css": (HERE / "sim.css", "text/css"),
    "/sim.js": (HERE / "sim.js", "text/javascript"),
    "/pad.js": (HERE.parent / "app/pad.js", "text/javascript"),
}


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
    lib.board_apply.argtypes = [ptr, c.c_char_p, c.c_size_t]
    lib.board_screen.argtypes = [ptr]
    lib.board_screen.restype = ptr
    lib.board_info.argtypes = [ptr, ptr]
    lib.board_info.restype = None
    return lib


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
        if self.headers.get("Host") != host or self.headers.get("Origin") != "http://" + host:
            return self.send_error(403)
        try:
            n = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return self.send_error(400)
        if not 0 <= n <= 244:
            return self.send_error(413)
        packet = self.rfile.read(n)
        with self.server.lock:
            result = self.handle_board(packet)
        if result is None:
            return self.send_error(404)
        self.reply(result)

    def handle_board(self, packet):
        boards, lib = self.server.boards, self.server.lib
        if self.path == "/new":
            if len(boards) >= 32:
                del boards[next(iter(boards))]
            token = secrets.token_hex(16)
            board = boards[token] = c.create_string_buffer(lib.board_size())
            lib.board_reset(board, False)
            return token.encode()
        board = boards.get(self.headers.get("X-Board"))
        if board is None:
            return None
        if self.path == "/packet":
            return bytes([lib.board_apply(board, packet, len(packet))])
        if self.path == "/reset":
            lib.board_reset(board, True)
            return b""
        if self.path == "/screen":
            return c.string_at(lib.board_screen(board), 160 * 80 * 2)
        if self.path == "/info":
            info = c.create_string_buffer(2 + 7 * (1 + 8 * 2))
            lib.board_info(board, info)
            return info.raw


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=0)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        server.lib = build(tmp)
        server.boards = {}
        server.lock = threading.Lock()
        print(f"ThanhPad: http://127.0.0.1:{server.server_port}/", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
