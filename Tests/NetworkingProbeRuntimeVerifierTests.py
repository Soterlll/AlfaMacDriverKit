#!/usr/bin/env python3

import importlib.util
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
MODULE_PATH = ROOT / "Tools/verify_ethernet_probe_runtime.py"
SPEC = importlib.util.spec_from_file_location(
    "verify_ethernet_probe_runtime",
    MODULE_PATH,
)
assert SPEC is not None
assert SPEC.loader is not None
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class NetworkingProbeRuntimeVerifierTests(unittest.TestCase):
    def test_parses_active_extension(self) -> None:
        output = """
*    *    TEAMID    com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbe (0.4.0/35)
"""
        self.assertEqual(
            MODULE.parse_extension_state(output),
            (True, True),
        )

    def test_finds_interface_by_locally_administered_mac(self) -> None:
        output = """
en8: flags=8863<UP,BROADCAST,SMART,RUNNING,SIMPLEX,MULTICAST>
        ether aa:bb:cc:dd:ee:ff
en17: flags=8863<UP,BROADCAST,SMART,RUNNING,SIMPLEX,MULTICAST>
        ether 02:41:4C:46:41:35
"""
        self.assertEqual(MODULE.find_probe_interface(output), "en17")

    def test_collects_complete_runtime_state(self) -> None:
        outputs = {
            "systemextensionsctl": (
                "* * TEAM "
                "com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbe "
                "(0.4.0/35)"
            ),
            "ifconfig": (
                "en17: flags=8863<UP,BROADCAST,RUNNING>\n"
                "\tether 02:41:4c:46:41:35\n"
            ),
            "ioreg": (
                "+-o AlfaEthernetProbe "
                "<class IOUserNetworkEthernet, registered, active>"
            ),
        }

        def runner(command: list[str]) -> str:
            return outputs[command[0]]

        state = MODULE.collect_runtime_state(runner)
        self.assertTrue(state.acceptance_complete)
        self.assertEqual(state.interface_name, "en17")

    def test_rejects_partial_runtime_state(self) -> None:
        outputs = {
            "systemextensionsctl": "",
            "ifconfig": "",
            "ioreg": "",
        }

        def runner(command: list[str]) -> str:
            return outputs[command[0]]

        state = MODULE.collect_runtime_state(runner)
        self.assertFalse(state.acceptance_complete)
        self.assertIsNone(state.interface_name)


if __name__ == "__main__":
    unittest.main()
