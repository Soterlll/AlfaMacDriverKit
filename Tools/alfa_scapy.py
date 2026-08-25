"""Scapy SuperSocket backend for AlfaMacDriver's logical wlan1 interface."""

from __future__ import annotations

import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
from typing import Any

try:
    from scapy.compat import raw
    from scapy.layers.dot11 import RadioTap
    from scapy.supersocket import SuperSocket
    from scapy.utils import PcapReader
except ImportError as error:
    raise ImportError("Install Scapy before importing alfa_scapy.") from error


def _find_cli() -> str:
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


_CHANNEL_PATTERN = re.compile(r"^(?:2|5|6):(?:[1-9][0-9]{0,2})$")


def _monitor_ready(cli: str) -> bool:
    result = subprocess.run(
        [cli, "status"],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=5,
    )
    return "radio=monitorReady" in result.stdout.splitlines()


def _packet_bytes(packet: Any) -> bytes:
    if hasattr(packet, "haslayer") and packet.haslayer(RadioTap):
        radiotap = packet.getlayer(RadioTap)
        return raw(radiotap.payload)
    return raw(packet)


class AlfaMonitorSocket(SuperSocket):
    """Receive Radiotap packets and optionally inject raw 802.11 frames."""

    def __init__(
        self,
        *,
        channel: str,
        tx_mode: str = "ofdm",
        tx_rate: int = 11,
        packet_id: int = 1,
        wait_status_ms: int | None = None,
        authorized: bool = False,
        cli: str | None = None,
        **_: Any,
    ) -> None:
        if not _CHANNEL_PATTERN.fullmatch(channel):
            raise ValueError(
                "channel must use BAND:CHANNEL, for example 5:36"
            )
        if not 1 <= packet_id <= 127:
            raise ValueError("packet_id must be between 1 and 127")
        if wait_status_ms is not None and wait_status_ms <= 0:
            raise ValueError("wait_status_ms must be positive")
        self.cli = cli or _find_cli()
        self.channel = channel
        self.tx_mode = tx_mode
        self.tx_rate = tx_rate
        self.packet_id = packet_id
        self.wait_status_ms = wait_status_ms
        self.authorized = authorized
        self._send_lock = threading.Lock()
        self._monitor_enabled_by_us = False
        self.process = None
        self.reader = None
        try:
            if not _monitor_ready(self.cli):
                self._monitor_enabled_by_us = True
                subprocess.run(
                    [self.cli, "monitor-on"],
                    check=True,
                    stdout=subprocess.DEVNULL,
                    timeout=10,
                )
            subprocess.run(
                [self.cli, "set-channel", "--channel", channel],
                check=True,
                stdout=subprocess.DEVNULL,
                timeout=10,
            )
            self.process = subprocess.Popen(
                [self.cli, "capture", "--stdout"],
                stdout=subprocess.PIPE,
            )
            if self.process.stdout is None:
                raise RuntimeError("Unable to open capture stream.")
            self.ins = self.process.stdout
            self.outs = None
            self.reader = PcapReader(self.ins)
        except BaseException:
            self._stop_capture_process()
            self._disable_owned_monitor()
            raise

    def recv(self, _size: int | None = None) -> Any:
        return self.reader.recv()

    def send(self, packet: Any) -> int:
        if not self.authorized:
            raise PermissionError(
                "Set authorized=True only for permitted test traffic."
            )
        payload = _packet_bytes(packet)
        with self._send_lock:
            with tempfile.NamedTemporaryFile() as frame_file:
                frame_file.write(payload)
                frame_file.flush()
                arguments = [
                    self.cli,
                    "inject",
                    "--file",
                    frame_file.name,
                    "--channel",
                    self.channel,
                    "--mode",
                    self.tx_mode,
                    "--rate",
                    str(self.tx_rate),
                    "--pid",
                    str(self.packet_id),
                    "--authorized",
                ]
                if self.wait_status_ms is not None:
                    arguments.extend(
                        ["--wait-status-ms", str(self.wait_status_ms)]
                    )
                subprocess.run(
                    arguments,
                    check=True,
                    stdout=subprocess.DEVNULL,
                    timeout=max(
                        5.0,
                        (self.wait_status_ms or 0) / 1000.0 + 2.0,
                    ),
                )
            self.packet_id = self.packet_id % 127 + 1
        return len(payload)

    def fileno(self) -> int:
        return self.ins.fileno()

    def close(self) -> None:
        if getattr(self, "reader", None) is not None:
            self.reader.close()
            self.reader = None
            self.ins = None
        self._stop_capture_process()
        self._disable_owned_monitor()
        super().close()

    def _stop_capture_process(self) -> None:
        if getattr(self, "process", None) is None:
            return
        self.process.terminate()
        try:
            self.process.wait(timeout=1)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        self.process = None

    def _disable_owned_monitor(self) -> None:
        if not getattr(self, "_monitor_enabled_by_us", False):
            return
        try:
            subprocess.run(
                [self.cli, "monitor-off"],
                check=False,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=10,
            )
        except (OSError, subprocess.SubprocessError):
            pass
        finally:
            self._monitor_enabled_by_us = False


def open_socket(**kwargs: Any) -> AlfaMonitorSocket:
    """Create a Scapy-compatible monitor socket."""

    return AlfaMonitorSocket(**kwargs)
