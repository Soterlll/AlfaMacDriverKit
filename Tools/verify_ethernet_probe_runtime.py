#!/usr/bin/env python3

import argparse
import json
import re
import subprocess
import sys
from dataclasses import asdict, dataclass
from typing import Callable, Sequence


PROBE_BUNDLE_IDENTIFIER = (
    "com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbe"
)
PROBE_MAC_ADDRESS = "02:41:4c:46:41:35"


@dataclass(frozen=True)
class RuntimeState:
    extension_enabled: bool
    extension_active: bool
    interface_name: str | None
    ioreg_service_present: bool

    @property
    def acceptance_complete(self) -> bool:
        return (
            self.extension_enabled
            and self.extension_active
            and self.interface_name is not None
            and self.ioreg_service_present
        )


def parse_extension_state(output: str) -> tuple[bool, bool]:
    for line in output.splitlines():
        if PROBE_BUNDLE_IDENTIFIER not in line:
            continue
        fields = line.split()
        return (
            len(fields) >= 1 and fields[0] == "*",
            len(fields) >= 2 and fields[1] == "*",
        )
    return False, False


def find_probe_interface(output: str) -> str | None:
    current_interface: str | None = None
    for line in output.splitlines():
        header = re.match(r"^([A-Za-z0-9]+):\s+flags=", line)
        if header is not None:
            current_interface = header.group(1)
            continue
        if (
            current_interface is not None
            and re.search(
                rf"\bether\s+{re.escape(PROBE_MAC_ADDRESS)}\b",
                line,
                flags=re.IGNORECASE,
            )
            is not None
        ):
            return current_interface
    return None


def parse_ioreg_presence(output: str) -> bool:
    return (
        "AlfaEthernetProbe" in output
        and "IOUserNetworkEthernet" in output
    )


def collect_runtime_state(
    runner: Callable[[Sequence[str]], str],
) -> RuntimeState:
    extension_output = runner(["systemextensionsctl", "list"])
    ifconfig_output = runner(["ifconfig", "-a"])
    ioreg_output = runner(
        ["ioreg", "-l", "-w", "0", "-c", "IOUserNetworkEthernet"]
    )
    extension_enabled, extension_active = parse_extension_state(
        extension_output
    )
    return RuntimeState(
        extension_enabled=extension_enabled,
        extension_active=extension_active,
        interface_name=find_probe_interface(ifconfig_output),
        ioreg_service_present=parse_ioreg_presence(ioreg_output),
    )


def run_command(command: Sequence[str]) -> str:
    completed = subprocess.run(
        command,
        check=True,
        capture_output=True,
        encoding="utf-8",
        errors="replace",
    )
    return completed.stdout


def main() -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Read-only runtime verification for the isolated "
            "AlfaEthernetProbe system extension."
        )
    )
    expectation = parser.add_mutually_exclusive_group(required=True)
    expectation.add_argument(
        "--expect-active",
        action="store_true",
        help="Require an active extension, IORegistry service, and enX interface.",
    )
    expectation.add_argument(
        "--expect-absent",
        action="store_true",
        help="Require the experimental extension and interface to be absent.",
    )
    arguments = parser.parse_args()

    try:
        state = collect_runtime_state(run_command)
    except subprocess.CalledProcessError as error:
        print(
            f"Runtime inspection failed: {' '.join(error.cmd)}",
            file=sys.stderr,
        )
        return 2

    payload = asdict(state)
    payload["acceptance_complete"] = state.acceptance_complete
    print(json.dumps(payload, indent=2, sort_keys=True))

    if arguments.expect_active:
        return 0 if state.acceptance_complete else 1

    is_absent = (
        not state.extension_enabled
        and not state.extension_active
        and state.interface_name is None
        and not state.ioreg_service_present
    )
    return 0 if is_absent else 1


if __name__ == "__main__":
    raise SystemExit(main())
