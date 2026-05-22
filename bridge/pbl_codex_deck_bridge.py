#!/usr/bin/env python3
import argparse
import os
import signal
import subprocess
import sys
import time
from pathlib import Path
from typing import Optional

import serial


ROOT = Path(__file__).resolve().parent
ARDUINO_CLI = "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
THMI_ROOT = Path("/tmp/T-HMI")
THMI_PORT = "/dev/cu.usbmodem1101"
FQBN = "esp32:esp32:esp32s3box:USBMode=hwcdc,PartitionScheme=app3M_fat9M_16MB,DebugLevel=none,EraseFlash=none"

running: Optional[subprocess.Popen] = None


def send(ser: serial.Serial, prefix: str, text: str) -> None:
    text = " ".join(str(text).split())
    ser.write(f"{prefix}:{text[:72]}\n".encode())
    ser.flush()


def run_command(ser: serial.Serial, label: str, cmd: list[str], cwd: Path = ROOT, timeout: int = 60) -> None:
    global running
    send(ser, "PBL_STATUS", f"Running {label}")
    try:
        running = subprocess.Popen(
            cmd,
            cwd=str(cwd),
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        output_lines: list[str] = []
        start = time.time()
        assert running.stdout is not None
        while True:
            line = running.stdout.readline()
            if line:
                output_lines.append(line.rstrip())
                send(ser, "PBL_LOG", line.rstrip())
            if running.poll() is not None:
                break
            if time.time() - start > timeout:
                running.terminate()
                send(ser, "PBL_STATUS", f"{label} timeout")
                return
        code = running.returncode
        if code == 0:
            send(ser, "PBL_STATUS", f"{label} OK")
        else:
            send(ser, "PBL_STATUS", f"{label} failed {code}")
        if output_lines:
            send(ser, "PBL_LOG", output_lines[-1])
    except FileNotFoundError:
        send(ser, "PBL_STATUS", f"Missing command: {cmd[0]}")
    finally:
        running = None


def project_summary(ser: serial.Serial) -> None:
    files = [p for p in ROOT.rglob("*") if p.is_file() and ".git" not in p.parts]
    ino = sum(1 for p in files if p.suffix == ".ino")
    cpp = sum(1 for p in files if p.suffix in {".cpp", ".h"})
    send(ser, "PBL_STATUS", "Project summary")
    send(ser, "PBL_LOG", f"{len(files)} files, {ino} sketches, {cpp} C/C++ files")


def list_files(ser: serial.Serial) -> None:
    names = []
    for p in sorted(ROOT.iterdir()):
        if p.name.startswith("."):
            continue
        names.append(p.name + ("/" if p.is_dir() else ""))
    send(ser, "PBL_STATUS", "Project files")
    send(ser, "PBL_LOG", ", ".join(names[:6]) or "No files")


def build_firmware(ser: serial.Serial) -> None:
    sketch = THMI_ROOT / "examples" / "codex_deck"
    build = THMI_ROOT / "build-codex-deck"
    build.mkdir(exist_ok=True)
    run_command(
        ser,
        "Build deck",
        [
            ARDUINO_CLI,
            "compile",
            "--fqbn",
            FQBN,
            "--libraries",
            str(THMI_ROOT / "lib"),
            "--output-dir",
            str(build),
            str(sketch),
        ],
        cwd=THMI_ROOT,
        timeout=180,
    )


def flash_thmi(ser: serial.Serial) -> None:
    send(ser, "PBL_STATUS", "Flash not from bridge")
    send(ser, "PBL_LOG", "Serial is busy; use laptop flash command")


def handle_command(ser: serial.Serial, cmd: str) -> bool:
    cmd = cmd.strip()
    if cmd == "boot":
        send(ser, "PBL_STATUS", "Bridge connected")
        send(ser, "PBL_LOG", str(ROOT.name))
    elif cmd == "ping":
        send(ser, "PBL_STATUS", "Pong")
        send(ser, "PBL_LOG", time.strftime("%H:%M:%S"))
    elif cmd == "git_status":
        run_command(ser, "Git status", ["git", "status", "--short", "--branch"], timeout=20)
    elif cmd == "list_files":
        list_files(ser)
    elif cmd == "run_tests":
        if (ROOT / "platformio.ini").exists():
            run_command(ser, "PIO test", ["python3", "-m", "platformio", "test"], timeout=180)
        else:
            send(ser, "PBL_STATUS", "No test runner")
            send(ser, "PBL_LOG", "platformio.ini not found")
    elif cmd == "build_firmware":
        build_firmware(ser)
    elif cmd == "flash_thmi":
        flash_thmi(ser)
    elif cmd == "project_summary":
        project_summary(ser)
    elif cmd == "stop_task":
        global running
        if running and running.poll() is None:
            running.terminate()
            send(ser, "PBL_STATUS", "Stopped task")
        else:
            send(ser, "PBL_STATUS", "No task running")
    else:
        send(ser, "PBL_STATUS", f"Unknown: {cmd}")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="PBL Codex Deck USB bridge")
    parser.add_argument("--port", default=THMI_PORT)
    parser.add_argument("--baud", type=int, default=115200)
    args = parser.parse_args()

    print(f"PBL Codex Deck bridge listening on {args.port}", flush=True)
    with serial.Serial(args.port, args.baud, timeout=0.2) as ser:
      ser.dtr = False
      ser.rts = False
      time.sleep(1.0)
      send(ser, "PBL_STATUS", "Bridge connected")
      send(ser, "PBL_LOG", ROOT.name)
      line = ""
      while True:
          data = ser.read(256)
          if not data:
              continue
          for ch in data.decode(errors="replace"):
              if ch == "\n":
                  text = line.strip()
                  line = ""
                  if text.startswith("PBL_CODEX:"):
                      cmd = text.split(":", 1)[1]
                      print(f"deck -> {cmd}", flush=True)
                      handle_command(ser, cmd)
              elif ch != "\r":
                  line += ch
                  if len(line) > 200:
                      line = line[-200:]


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        if running and running.poll() is None:
            running.send_signal(signal.SIGTERM)
        print("\nBridge stopped", flush=True)
