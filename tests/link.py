"""The simulator's link for a client outside the page: the same packets and
notifications as GATT, over loopback HTTP. Needs only Python and cc, no browser.

    python3 tests/link.py
"""
from http.client import HTTPConnection
from pathlib import Path
import re
import sys
import tempfile
import threading
import time

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "simulator"))
import server

VERSION = re.search(r'CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION="([^"]+)"',
                    (root / "firmware/prj.conf").read_text()).group(1).encode()


class Sim:
    """One simulator on a free port, with the two kinds of caller."""

    def __init__(self, lib):
        self.http = server.create(lib)
        self.port = self.http.server_port
        self.origin = f"http://127.0.0.1:{self.port}"
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

    def close(self):
        self.http.shutdown()
        self.http.server_close()

    def post(self, path, body=b"", **headers):
        conn = HTTPConnection("127.0.0.1", self.port, timeout=10)
        try:
            conn.request("POST", path, body, {k.replace("_", "-"): v for k, v in headers.items()})
            reply = conn.getresponse()
            return reply.status, reply.read()
        finally:
            conn.close()

    # The page: always sends its own Origin, as a browser does.
    def page(self, path, body=b"", board=None):
        headers = {"Origin": self.origin}
        if board:
            headers["X_Board"] = board
        status, data = self.post(path, body, **headers)
        assert status == 200, (path, status)
        return data

    def new_board(self):
        return self.page("/new").decode()

    def watch(self, board, seen=b"", wait="100"):
        status, data = self.post("/watch", seen, Origin=self.origin, X_Board=board, X_Wait=wait)
        assert status == 200, status
        revision = int.from_bytes(data[:4], "little")
        return data, revision, data[4], data[5]

    # The outside client: no Origin at all, as a native app sends.
    def connect(self):
        status, data = self.post("/link/connect")
        assert status == 200, status
        return data.decode()

    def write(self, link, *packet):
        status, _ = self.post("/link/write", bytes(packet), X_Link=link)
        assert status == 200, status

    def notified(self, link, wait="300"):
        status, data = self.post("/link/notify", X_Link=link, X_Wait=wait)
        assert status == 200, status
        out = []
        while data:
            out.append(data[1:1 + data[0]])
            data = data[1 + data[0]:]
        return out


def test_outside_client_connects_without_origin(sim):
    status, token = sim.post("/link/connect")
    assert status == 200 and len(token) == 32, (status, token)


def test_another_site_is_refused(sim):
    status, _ = sim.post("/link/connect", Origin="http://evil.example")
    assert status == 403, status


def test_text_from_client_is_acked_and_drawn(sim):
    board = sim.new_board()
    before = sim.page("/screen", board=board)
    link = sim.connect()
    sim.write(link, 1, 1, 7, 0xFF, 0xFF, 0, 0, *b"hi")
    assert sim.notified(link) == [bytes([1, 0x80, 7, 0])]
    assert sim.page("/screen", board=board) != before


def test_refused_packet_is_acked_with_its_status(sim):
    link = sim.connect()
    sim.write(link, 1, 0x7F, 9)
    assert sim.notified(link) == [bytes([1, 0x80, 9, 6])]


def test_write_shorter_than_a_packet_is_refused(sim):
    link = sim.connect()
    status, _ = sim.post("/link/write", bytes([1, 9]), X_Link=link)
    assert status == 400, status


def test_ping_reports_status_then_ack(sim):
    link = sim.connect()
    sim.write(link, 1, 9, 2)
    assert sim.notified(link) == [bytes([1, 0x83, 1, 0, 1]) + VERSION, bytes([1, 0x80, 2, 0])]


def test_key_pressed_on_page_reaches_client(sim):
    board = sim.new_board()
    link = sim.connect()
    sim.page("/input", bytes([0, 1]), board)
    sim.page("/input", bytes([0, 0]), board)
    sim.page("/input", bytes([4, 1]), board)
    assert sim.notified(link) == [bytes([1, 0x81, 0, 1]), bytes([1, 0x81, 0, 0]),
                                  bytes([1, 0x81, 4, 1])]


def test_dial_turned_on_page_reaches_client(sim):
    board = sim.new_board()
    link = sim.connect()
    sim.page("/input", bytes([5, 1]), board)
    sim.page("/input", bytes([6, 1]), board)
    assert sim.notified(link) == [bytes([1, 0x82, 5, 0xFF]), bytes([1, 0x82, 6, 1])]


def test_key_pressed_before_client_connects_is_dropped(sim):
    board = sim.new_board()
    sim.page("/input", bytes([0, 1]), board)
    link = sim.connect()
    assert sim.notified(link, wait="100") == []


def test_notify_waits_for_the_next_event(sim):
    board = sim.new_board()
    link = sim.connect()
    threading.Timer(0.2, lambda: sim.page("/input", bytes([2, 1]), board)).start()
    start = time.monotonic()
    got = sim.notified(link, wait="3000")
    assert got == [bytes([1, 0x81, 2, 1])] and time.monotonic() - start < 2, got


def test_one_client_at_a_time(sim):
    link = sim.connect()
    status, _ = sim.post("/link/connect")
    assert status == 409, status
    status, _ = sim.post("/link/disconnect", X_Link=link)
    assert status == 200, status
    sim.connect()


def test_client_that_went_silent_gives_way(sim):
    sim.http.link_idle = 0.2
    old = sim.connect()
    time.sleep(0.4)
    sim.connect()
    status, _ = sim.post("/link/write", bytes([1, 9, 0]), X_Link=old)
    assert status == 404, status


def test_key_leds_show_on_page_then_expire(sim):
    board = sim.new_board()
    link = sim.connect()
    sim.write(link, 1, 0x0C, 1, 0b0101)
    assert sim.notified(link) == [bytes([1, 0x80, 1, 0])]
    assert sim.watch(board)[3] == 0b0101
    time.sleep(1.0)
    assert sim.watch(board)[3] == 0


def test_page_learns_of_client_and_of_what_it_draws(sim):
    board = sim.new_board()
    seen, revision, linked, _ = sim.watch(board)
    assert linked == 0
    link = sim.connect()
    seen, same, linked, _ = sim.watch(board, seen, wait="3000")
    assert linked == 1 and same == revision
    sim.write(link, 1, 2, 0, 0x00, 0xF8)
    _, after, _, _ = sim.watch(board, seen, wait="3000")
    assert after != revision


def test_watch_returns_unchanged_after_its_wait(sim):
    board = sim.new_board()
    seen = sim.watch(board)[0]
    assert sim.watch(board, seen, wait="100")[0] == seen


def test_new_connection_drops_a_half_sent_picture(sim):
    link = sim.connect()
    sim.write(link, 1, 3, 0, 0x00, 0x64, 0, 0, 1, 2, 3, 4)
    assert sim.notified(link) == [bytes([1, 0x80, 0, 0])]
    sim.post("/link/disconnect", X_Link=link)
    link = sim.connect()
    sim.write(link, 1, 4, 1, 0, 0, 0, 0, 42)
    assert sim.notified(link) == [bytes([1, 0x80, 1, 2])]


def test_reloaded_page_takes_the_client_with_it(sim):
    sim.new_board()
    link = sim.connect()
    board = sim.new_board()
    before = sim.page("/screen", board=board)
    sim.write(link, 1, 2, 0, 0x1F, 0x00)
    assert sim.page("/screen", board=board) != before


def test_phone_on_the_network_reaches_the_link_when_opened(sim):
    sim.http.lan = True
    status, token = sim.post("/link/connect", Host=f"192.168.1.20:{sim.port}")
    assert status == 200 and len(token) == 32, status


def test_phone_on_the_network_is_refused_by_default(sim):
    status, _ = sim.post("/link/connect", Host=f"192.168.1.20:{sim.port}")
    assert status == 403, status


def test_network_opens_the_link_only_never_the_page_calls(sim):
    sim.http.lan = True
    name = f"192.168.1.20:{sim.port}"
    status, _ = sim.post("/new", Host=name, Origin="http://" + name)
    assert status == 403, status


def test_browser_on_the_network_is_refused_on_the_link(sim):
    sim.http.lan = True
    name = f"192.168.1.20:{sim.port}"
    status, _ = sim.post("/link/connect", Host=name, Origin="http://" + name)
    assert status == 403, status


def test_page_calls_still_need_the_page_origin(sim):
    status, _ = sim.post("/new")
    assert status == 403, status


if __name__ == "__main__":
    tests = [(name, fn) for name, fn in sorted(globals().items()) if name.startswith("test_")]
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        lib = server.build(tmp)
        for name, fn in tests:
            sim = Sim(lib)
            try:
                fn(sim)
                print("ok  ", name)
            except AssertionError as error:
                failed += 1
                print("FAIL", name, "·", repr(error.args[0]) if error.args else "")
            finally:
                sim.close()
    print(f"{len(tests) - failed} of {len(tests)} passed")
    sys.exit(1 if failed else 0)
