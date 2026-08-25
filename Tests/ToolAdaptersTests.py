from __future__ import annotations

from contextlib import redirect_stdout
import importlib.util
import io
from pathlib import Path
import sys
import threading
import types
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parent.parent


def load_module(name: str, path: Path):
    specification = importlib.util.spec_from_file_location(name, path)
    if specification is None or specification.loader is None:
        raise RuntimeError(f"Unable to load {path}")
    module = importlib.util.module_from_spec(specification)
    specification.loader.exec_module(module)
    return module


def install_scapy_stubs() -> None:
    scapy = types.ModuleType("scapy")
    compat = types.ModuleType("scapy.compat")
    layers = types.ModuleType("scapy.layers")
    dot11 = types.ModuleType("scapy.layers.dot11")
    supersocket = types.ModuleType("scapy.supersocket")
    utils = types.ModuleType("scapy.utils")

    class RadioTap:
        pass

    class SuperSocket:
        def close(self) -> None:
            if getattr(self, "ins", None) is not None:
                self.ins.fileno()

    class PcapReader:
        def __init__(self, stream) -> None:
            self.stream = stream

    def raw(value):
        if isinstance(value, bytes):
            return value
        return value.raw_bytes

    compat.raw = raw
    dot11.RadioTap = RadioTap
    supersocket.SuperSocket = SuperSocket
    utils.PcapReader = PcapReader
    sys.modules.update(
        {
            "scapy": scapy,
            "scapy.compat": compat,
            "scapy.layers": layers,
            "scapy.layers.dot11": dot11,
            "scapy.supersocket": supersocket,
            "scapy.utils": utils,
        }
    )


class ExtcapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.module = load_module(
            "alfa_wlan_extcap_test",
            ROOT / "Tools" / "alfa_wlan_extcap.py",
        )

    def test_discovery_records(self) -> None:
        output = io.StringIO()
        with redirect_stdout(output):
            self.module.print_interfaces()
            self.module.print_dlts()
            self.module.print_config()
        text = output.getvalue()
        self.assertIn("interface {value=wlan1}", text)
        self.assertIn("dlt {number=127}", text)
        self.assertIn("{call=--channel}", text)
        self.assertNotIn("github.com", text)

    def test_channel_validation(self) -> None:
        self.assertIsNotNone(
            self.module.CHANNEL_PATTERN.fullmatch("5:36")
        )
        self.assertIsNone(
            self.module.CHANNEL_PATTERN.fullmatch("5:0;echo")
        )

    def test_monitor_status_requires_exact_ready_line(self) -> None:
        completed = types.SimpleNamespace(
            returncode=0,
            stdout="interface=wlan1\nradio=monitorReady\n",
        )
        with mock.patch.object(
            self.module.subprocess,
            "run",
            return_value=completed,
        ):
            status, ready = self.module.monitor_status("/test/alfa-wlan")
        self.assertEqual(status, 0)
        self.assertTrue(ready)

        completed.stdout = "radio=monitorReadyLater\n"
        with mock.patch.object(
            self.module.subprocess,
            "run",
            return_value=completed,
        ):
            _, ready = self.module.monitor_status("/test/alfa-wlan")
        self.assertFalse(ready)


class ScapyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        install_scapy_stubs()
        cls.module = load_module(
            "alfa_scapy_test",
            ROOT / "Tools" / "alfa_scapy.py",
        )

    def test_radiotap_is_removed_before_injection(self) -> None:
        class Layer:
            payload = b"\x08\x00dot11"

        class Packet:
            def haslayer(self, layer) -> bool:
                return layer is self_module.RadioTap

            def getlayer(self, _layer):
                return Layer()

        self_module = self.module
        self.assertEqual(
            self.module._packet_bytes(Packet()), b"\x08\x00dot11"
        )

    def test_injection_requires_authorization(self) -> None:
        socket = self.module.AlfaMonitorSocket.__new__(
            self.module.AlfaMonitorSocket
        )
        socket.authorized = False
        with self.assertRaises(PermissionError):
            socket.send(b"\x08\x00")

    def test_monitor_ready_requires_exact_status_line(self) -> None:
        completed = types.SimpleNamespace(
            stdout="interface=wlan1\nradio=monitorReady\n"
        )
        with mock.patch.object(
            self.module.subprocess,
            "run",
            return_value=completed,
        ):
            self.assertTrue(
                self.module._monitor_ready("/test/alfa-wlan")
            )

        completed.stdout = "radio=monitorReadyLater\n"
        with mock.patch.object(
            self.module.subprocess,
            "run",
            return_value=completed,
        ):
            self.assertFalse(
                self.module._monitor_ready("/test/alfa-wlan")
            )

    def test_owned_monitor_is_disabled_once(self) -> None:
        socket = self.module.AlfaMonitorSocket.__new__(
            self.module.AlfaMonitorSocket
        )
        socket.cli = "/test/alfa-wlan"
        socket._monitor_enabled_by_us = True

        with mock.patch.object(
            self.module.subprocess,
            "run",
        ) as run_command:
            socket._disable_owned_monitor()
            socket._disable_owned_monitor()

        run_command.assert_called_once()
        self.assertEqual(
            run_command.call_args.args[0],
            ["/test/alfa-wlan", "monitor-off"],
        )

    def test_close_detaches_stream_closed_by_pcap_reader(self) -> None:
        class Stream:
            closed = False

            def fileno(self) -> int:
                if self.closed:
                    raise ValueError("closed")
                return 1

        class Reader:
            def __init__(self, stream) -> None:
                self.stream = stream

            def close(self) -> None:
                self.stream.closed = True

        socket = self.module.AlfaMonitorSocket.__new__(
            self.module.AlfaMonitorSocket
        )
        socket.ins = Stream()
        socket.reader = Reader(socket.ins)
        socket.process = None
        socket._monitor_enabled_by_us = False

        socket.close()

        self.assertIsNone(socket.reader)
        self.assertIsNone(socket.ins)

    def test_injection_uses_raw_frame_and_rotates_pid(self) -> None:
        socket = self.module.AlfaMonitorSocket.__new__(
            self.module.AlfaMonitorSocket
        )
        socket.authorized = True
        socket.cli = "/test/alfa-wlan"
        socket.channel = "5:36"
        socket.tx_mode = "ofdm"
        socket.tx_rate = 11
        socket.packet_id = 127
        socket.wait_status_ms = 500
        socket._send_lock = threading.Lock()
        captured = {}

        def inspect_call(arguments, **kwargs) -> None:
            frame_path = Path(arguments[3])
            captured["frame"] = frame_path.read_bytes()
            captured["arguments"] = arguments
            captured["kwargs"] = kwargs

        with mock.patch.object(
            self.module.subprocess, "run", side_effect=inspect_call
        ):
            sent = socket.send(b"\x08\x00payload")

        self.assertEqual(sent, 9)
        self.assertEqual(captured["frame"], b"\x08\x00payload")
        self.assertIn("--authorized", captured["arguments"])
        self.assertIn("--wait-status-ms", captured["arguments"])
        self.assertIn("500", captured["arguments"])
        self.assertEqual(captured["kwargs"]["timeout"], 5.0)
        self.assertEqual(socket.packet_id, 1)

    def test_injection_timeout_covers_status_wait(self) -> None:
        socket = self.module.AlfaMonitorSocket.__new__(
            self.module.AlfaMonitorSocket
        )
        socket.authorized = True
        socket.cli = "/test/alfa-wlan"
        socket.channel = "5:36"
        socket.tx_mode = "ofdm"
        socket.tx_rate = 11
        socket.packet_id = 1
        socket.wait_status_ms = 6000
        socket._send_lock = threading.Lock()

        with mock.patch.object(
            self.module.subprocess, "run"
        ) as run_command:
            socket.send(b"\x08\x00payload")

        self.assertEqual(run_command.call_args.kwargs["timeout"], 8.0)


if __name__ == "__main__":
    unittest.main()
