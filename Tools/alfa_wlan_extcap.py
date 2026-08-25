#!/usr/bin/env python3
"""Wireshark extcap adapter for the AlfaMacDriver logical wlan1 device."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time


INTERFACE = "wlan1"
CHANNEL_PATTERN = re.compile(r"^(?:2|5|6):(?:[1-9][0-9]{0,2})$")


def find_cli() -> str:
    configured = os.environ.get("ALFA_WLAN_BIN")
    if configured:
        return configured
    installed = Path(
        "/Applications/AlfaMacDriver.app/Contents/MacOS/AlfaMacDriver"
    )
    if installed.is_file():
        return str(installed)
    candidate = Path(__file__).resolve().parent.parent / "build" / "alfa-wlan"
    if candidate.is_file():
        return str(candidate)
    return "alfa-wlan"


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(add_help=False)
    result.add_argument("--extcap-interfaces", action="store_true")
    result.add_argument("--extcap-dlts", action="store_true")
    result.add_argument("--extcap-config", action="store_true")
    result.add_argument("--extcap-version", action="store_true")
    result.add_argument("--extcap-interface")
    result.add_argument("--extcap-capture-filter")
    result.add_argument("--capture", action="store_true")
    result.add_argument("--fifo")
    result.add_argument("--channel")
    result.add_argument("--help", action="store_true")
    return result


def print_interfaces() -> None:
    print("extcap {version=1.0}")
    print(
        "interface {value=wlan1}"
        "{display=Alfa MT7921AU Monitor (wlan1)}"
    )


def print_dlts() -> None:
    print(
        "dlt {number=127}{name=IEEE802_11_RADIO}"
        "{display=IEEE 802.11 plus radiotap}"
    )


def print_config() -> None:
    print(
        "arg {number=0}{call=--channel}{display=Channel}"
        "{type=string}{tooltip=Band and channel, for example 5:36}"
        "{required=false}"
    )


def monitor_status(cli: str) -> tuple[int, bool]:
    result = subprocess.run(
        [cli, "status"],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=5,
    )
    ready = (
        result.returncode == 0
        and "radio=monitorReady" in result.stdout.splitlines()
    )
    return result.returncode, ready


def disable_monitor(cli: str) -> None:
    try:
        subprocess.run(
            [cli, "monitor-off"],
            check=False,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=10,
        )
    except (OSError, subprocess.SubprocessError):
        pass


def capture(args: argparse.Namespace) -> int:
    if args.extcap_interface != INTERFACE:
        print("Unsupported extcap interface.", file=sys.stderr)
        return 2
    if not args.fifo:
        print("Missing --fifo.", file=sys.stderr)
        return 2
    if args.channel and not CHANNEL_PATTERN.fullmatch(args.channel):
        print("Channel must use BAND:CHANNEL, for example 5:36.",
              file=sys.stderr)
        return 2

    cli = find_cli()
    status_code, monitor_ready = monitor_status(cli)
    if status_code != 0:
        return status_code
    monitor_enabled_by_us = False
    if not monitor_ready:
        result = subprocess.run(
            [cli, "monitor-on"],
            check=False,
            stdout=subprocess.DEVNULL,
            timeout=10,
        )
        if result.returncode != 0:
            return result.returncode
        monitor_enabled_by_us = True

    process: subprocess.Popen[bytes] | None = None
    try:
        if args.channel:
            result = subprocess.run(
                [cli, "set-channel", "--channel", args.channel],
                check=False,
                stdout=subprocess.DEVNULL,
                timeout=10,
            )
            if result.returncode != 0:
                return result.returncode

        with open(args.fifo, "wb", buffering=0) as fifo:
            process = subprocess.Popen(
                [cli, "capture", "--stdout"],
                stdout=fifo,
            )
            stopping = False
            stop_started = 0.0

            def stop(_signum: int, _frame: object) -> None:
                nonlocal stopping, stop_started
                if not stopping:
                    stopping = True
                    stop_started = time.monotonic()
                    process.terminate()

            signal.signal(signal.SIGTERM, stop)
            signal.signal(signal.SIGINT, stop)
            while True:
                try:
                    return process.wait(timeout=0.25)
                except subprocess.TimeoutExpired:
                    if stopping and time.monotonic() - stop_started >= 2:
                        process.kill()
    finally:
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        if monitor_enabled_by_us:
            disable_monitor(cli)


def main() -> int:
    args, unknown = parser().parse_known_args()
    if unknown:
        print(f"Unsupported arguments: {' '.join(unknown)}", file=sys.stderr)
        return 2
    if args.help:
        parser().print_help()
        return 0
    if args.extcap_interfaces:
        print_interfaces()
        return 0
    if args.extcap_version:
        print("1.0")
        return 0
    if args.extcap_dlts:
        print_dlts()
        return 0
    if args.extcap_config:
        print_config()
        return 0
    if args.capture:
        return capture(args)
    parser().print_help(sys.stderr)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
