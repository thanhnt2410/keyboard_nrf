"""Run the simulator's end-to-end test with a temporary HTTP server and Chrome profile."""
from http.server import ThreadingHTTPServer
from pathlib import Path
from queue import Queue
import subprocess
import sys
import tempfile
import threading

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "simulator"))
import server

result = Queue()


class TestHandler(server.Handler):
    def do_GET(self):
        if self.path == "/":
            self.reply((server.HERE / "index.html").read_bytes().replace(
                b"</html>", b'<script src="/test.js"></script></html>'), "text/html")
        elif self.path == "/test.js":
            script = Path(__file__).with_suffix(".js").read_text()
            self.reply((script + """
                .catch(error=>String(error)+' '+error.stack)
                .then(body=>fetch('/result',{method:'POST',body}));
            """).encode(), "text/javascript")
        else:
            super().do_GET()

    def do_POST(self):
        if self.path == "/result":
            report = self.rfile.read(int(self.headers["Content-Length"]))
            self.reply(b"")
            result.put(report.decode())
        else:
            super().do_POST()


with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(("127.0.0.1", 0), TestHandler) as http:
    http.lib = server.build(tmp)
    http.boards = {}
    http.lock = threading.Lock()
    threading.Thread(target=http.serve_forever, daemon=True).start()
    with subprocess.Popen(["google-chrome", "--headless", "--disable-gpu",
                           "--disable-background-networking", "--user-data-dir="+tmp+"/chrome",
                           f"http://127.0.0.1:{http.server_port}/"], stderr=subprocess.DEVNULL) as browser:
        try:
            report = result.get(timeout=25)
            assert report == "PASS", report
            print("ThanhPad simulator passed")
        finally:
            browser.terminate()
            http.shutdown()
