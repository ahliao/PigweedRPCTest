#!/usr/bin/env python3
"""Example Pigweed RPC Python client for the Thermostat service.

This talks to real firmware running a Pigweed RPC server over an HDLC-framed
serial link. It is intentionally separate from the C++ host simulator because
Pigweed's Python client expects real pw_rpc packets and generated protobuf
descriptors from the same .proto used by firmware.

Typical setup from a Pigweed checkout or project environment:

    python3 -m pip install pyserial
    source path/to/pigweed/environment/activate.sh
    python3 scripts/pigweed_python_client.py --device /dev/ttyACM0

The exact import paths and generated module names depend on your Pigweed build
layout, so treat this as the client pattern to copy into your project.
"""

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Iterable

import serial
from pw_hdlc import rpc


PROJECT_ROOT = Path(__file__).resolve().parents[1]
THERMOSTAT_PROTO = PROJECT_ROOT / "proto" / "thermostat.proto"
RPC_CHANNEL_ID = 1


def celsius(milli_c: int) -> str:
    return f"{milli_c / 1000:.2f} C"


def print_status(prefix: str, status: object) -> None:
    """Prints a generated tutorial.thermostat.Status protobuf message."""

    heater = "on" if status.heater_on else "off"
    print(
        f"{prefix}: current={celsius(status.current_milli_c)} "
        f"target={celsius(status.target_milli_c)} heater={heater}"
    )


def create_client(device: str, baudrate: int) -> rpc.HdlcRpcClient:
    serial_device = serial.Serial(device, baudrate=baudrate, timeout=1)

    # default_channels() creates channel 1 by default and writes outgoing RPC
    # packets through the provided byte sink. The firmware must use the same
    # channel id when it constructs its pw::rpc::Channel.
    return rpc.HdlcRpcClient(
        serial_device,
        protos=[THERMOSTAT_PROTO],
        channels=rpc.default_channels(serial_device.write),
    )


def thermostat_service(client: rpc.HdlcRpcClient) -> object:
    # Pigweed exposes services by proto package and service name. For this proto:
    # package tutorial.thermostat;
    # service Thermostat { ... }
    return client.client.channel(RPC_CHANNEL_ID).rpcs.tutorial.thermostat.Thermostat


def run_unary_examples(service: object) -> None:
    # Empty messages can normally be omitted; Pigweed creates the Empty request.
    status, response = service.GetStatus()
    if not status.ok():
        raise RuntimeError(f"GetStatus failed: {status}")
    print_status("GetStatus", response)

    # Request fields are passed as keyword arguments. Pigweed constructs the
    # generated SetTargetRequest protobuf, serializes it, sends it, and decodes
    # the Status response.
    status, response = service.SetTarget(target_milli_c=24500)
    if not status.ok():
        raise RuntimeError(f"SetTarget failed: {status}")
    print_status("SetTarget", response)


def run_streaming_example(service: object, sample_count: int) -> None:
    # Server-streaming RPCs return a call object. The exact helper names vary a
    # little across Pigweed versions; this pattern matches current pw_rpc usage.
    call = service.Watch.invoke(sample_count=sample_count)

    for index, response in enumerate(iter_stream_responses(call), start=1):
        print_status(f"Watch[{index}]", response)

    status = call.status()
    if not status.ok():
        raise RuntimeError(f"Watch failed: {status}")


def iter_stream_responses(call: object) -> Iterable[object]:
    """Version-tolerant wrapper around Pigweed streaming call helpers.

    Pigweed's Python APIs have evolved. Recent versions expose a response
    iterator on streaming calls; older examples use callbacks. This small shim
    keeps the educational example focused on RPC concepts instead of one exact
    helper spelling.
    """

    if hasattr(call, "responses"):
        yield from call.responses()
        return

    if hasattr(call, "__iter__"):
        yield from call
        return

    raise TypeError(
        "This Pigweed version does not expose an iterable streaming call. "
        "Use the callback client API or adapt iter_stream_responses()."
    )


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", required=True, help="Serial device, for example /dev/ttyACM0")
    parser.add_argument("--baudrate", type=int, default=115200)
    parser.add_argument("--samples", type=int, default=4)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    client = create_client(args.device, args.baudrate)
    service = thermostat_service(client)

    run_unary_examples(service)
    run_streaming_example(service, args.samples)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
