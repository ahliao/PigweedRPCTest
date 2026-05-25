# Porting This Example To Embedded Hardware

The host simulator keeps dependencies small, but the architecture maps directly to a Pigweed firmware target.

## Firmware Checklist

1. Add Pigweed to your project with the build system you already use, usually Bazel, GN, or CMake.
2. Generate Nanopb RPC code from `proto/thermostat.proto`.
3. Implement the generated service base class, using `src/pigweed_reference/thermostat_service.cc` as the template.
4. Create an RPC server and register the service.
5. Connect the server to a byte transport such as UART, USB CDC, SPI, BLE, or a test socket.
6. Put one frame protocol around the raw byte stream. Pigweed commonly uses `pw_hdlc` for UART-like links. If you already use Electric UI COBS packets, use `docs/electricui-transport.md` and do not add HDLC.
7. Build a host client from the same `.proto` file so host and firmware agree on service, method, and payload schema.

## What Changes On Hardware

The service logic should barely change. The transport and scheduling change the most.

For bare metal, call the RPC receive loop from `main()` or from a cooperative scheduler. For an RTOS, put the receive loop in a task and make service methods short or hand work off to another queue. For interrupt-driven UART, keep ISR work limited to filling a ring buffer; decode and dispatch RPC packets outside the ISR.

## Memory Guidance

Nanopb is useful on embedded targets because message memory is explicit. Scalar fields are cheap. Strings, bytes, and repeated fields need bounds in the `.options` file or callback-based streaming. Keep request and response buffers sized for the largest encoded message plus framing overhead.

## Recommended Pigweed Modules

Use `pw_rpc` for dispatch, `pw_rpc/nanopb` for generated service/client bindings, `pw_status` for portable errors, and `pw_log` for diagnostics. Use either `pw_hdlc` for Pigweed-native serial framing or your existing Electric UI COBS packet layer as described in `docs/electricui-transport.md`.
