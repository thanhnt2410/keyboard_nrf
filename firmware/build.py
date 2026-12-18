#!/usr/bin/env python3
"""Build Pad using the locally installed Nordic SDK and toolchain."""
import json
import os
from pathlib import Path

app = Path(__file__).resolve().parent
sdk = Path(os.environ.get("NRF_HELLO_SDK", "/var/tmp/thanh-ncs/v3.4.3"))
toolchain = Path(os.environ.get("NRF_HELLO_TOOLCHAIN", "/home/thanh/ncs/toolchains/197d1ad490"))
env = os.environ.copy()
for item in json.loads((toolchain / "environment.json").read_text())["env_vars"]:
    key = item["key"]
    value = (os.pathsep.join(str(toolchain / p) for p in item["values"])
             if item["type"] == "relative_paths" else item["value"])
    if item.get("existing_value_treatment") == "prepend_to" and env.get(key):
        value += os.pathsep + env[key]
    env[key] = value
env["ZEPHYR_BASE"] = str(sdk / "zephyr")
os.chdir(sdk)
import sys
boot = "--boot" in sys.argv
key = Path(os.environ.get("PAD_KEY", app / ".keys/pad.pem")).resolve()
source = sdk / "bootloader/mcuboot/boot/zephyr" if boot else app
dest = app / ("build-boot" if boot else "build")
args = ["-DUSER_CACHE_DIR=/tmp/tft-build-cache", "-DUSE_CCACHE=0"]
if boot:
    args += [f"-DDTC_OVERLAY_FILE={app}/boot.overlay", f"-DEXTRA_CONF_FILE={app}/boot.conf",
             f'-DCONFIG_BOOT_SIGNATURE_KEY_FILE="{key.with_name("public.pem")}"']
else:
    args += [f'-DCONFIG_MCUBOOT_SIGNATURE_KEY_FILE="{key}"']
os.execvpe("west", ["west", "build", "--no-sysbuild", "-p", "auto",
    "-b", "promicro_nrf52840/nrf52840/uf2", "-d", str(dest), str(source), "--", *args], env)
