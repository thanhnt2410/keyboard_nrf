"""Find Chrome for the browser tests: PAD_CHROME, then PATH, then the macOS app."""
import os
import shutil

MAC = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"


def chrome():
    for candidate in (os.environ.get("PAD_CHROME"), shutil.which("google-chrome"),
                      shutil.which("chromium"), MAC):
        if candidate and os.path.exists(candidate):
            return candidate
    raise SystemExit("Chrome not found. Set PAD_CHROME to its executable.")
