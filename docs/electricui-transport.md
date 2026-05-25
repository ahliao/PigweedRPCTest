# Pigweed RPC Over Electric UI COBS Packets

This project can use Electric UI only as a packet/framing layer. Pigweed RPC remains the API layer, and Nanopb remains the firmware protobuf codec.

## Layering

Use this stack:

```text
UART / USB CDC byte stream
  -> Electric UI COBS frame
    -> Electric UI packet id: "rpc"
      -> raw Pigweed RPC packet bytes
        -> Nanopb-encoded protobuf request or response
```

Do not also use `pw_hdlc`. Electric UI COBS already gives the receiver complete packet boundaries. Adding HDLC inside COBS usually only increases overhead and complexity.

## Device Receive Path

The receive path is:

```text
serial bytes
  -> your existing Electric UI COBS decoder
  -> your existing Electric UI packet parser
  -> if packet id == "rpc"
  -> server.ProcessPacket(payload)
```

In code, the boundary should look like this:

```cpp
void OnElectricUiPacket(std::string_view id, pw::ConstByteSpan payload) {
  if (id == "rpc") {
    rpc_server.ProcessPacket(payload).IgnoreError();
  }
}
```

The `payload` must be the raw Pigweed RPC packet bytes. It must not include the Electric UI packet id, COBS delimiter, checksum, or other Electric UI framing fields.

## Device Transmit Path

Pigweed sends responses through a `pw::rpc::ChannelOutput`. The Electric UI version wraps the raw Pigweed RPC packet in an Electric UI packet with id `"rpc"`:

```cpp
class ElectricUiRpcChannelOutput final : public pw::rpc::ChannelOutput {
 public:
  pw::Status Send(pw::ConstByteSpan rpc_packet) override {
    return ElectricUiSendBinaryPacket("rpc", rpc_packet);
  }
};
```

`ElectricUiSendBinaryPacket()` is your existing Electric UI packet writer. It should create an Electric UI packet, put `rpc_packet` in the binary payload, COBS-encode it, and write bytes to UART/USB.

## Reference Files

- `src/pigweed_reference/electricui_rpc_transport.h`: the `ChannelOutput` and RX dispatch API.
- `src/pigweed_reference/electricui_rpc_transport.cc`: the minimal adapter implementation.
- `src/pigweed_reference/electricui_server_main.cc`: server setup without `pw_rpc/system_server` or `pw_hdlc`.
- `src/pigweed_reference/thermostat_service.cc`: the Nanopb RPC service. This file does not change for Electric UI.

## Host-Side Rule

The host must mirror the same layering:

```text
Pigweed RPC client packet bytes
  -> Electric UI packet id "rpc"
  -> COBS encode
  -> serial write
```

Incoming host bytes reverse the process:

```text
serial read
  -> COBS decode
  -> Electric UI packet parse
  -> if id == "rpc"
  -> feed payload to Pigweed RPC client
```

If you already have host code that reads and writes Electric UI packets, the only new rule is that `"rpc"` is reserved for opaque Pigweed RPC packet bytes.

## Channel ID

The reference code creates Pigweed channel `1`:

```cpp
pw::rpc::Channel channels[] = {
    pw::rpc::Channel::Create<1>(&rpc_output),
};
```

The host client must use the same channel id. If your host client creates requests for channel `1`, the device responses must also go out on channel `1`.

## Packet Size

Size the Electric UI binary payload for the largest complete Pigweed RPC packet you expect:

```text
max Electric UI payload >= max pw_rpc packet
max pw_rpc packet >= RPC metadata + largest encoded Nanopb message
```

For small command/control APIs like the thermostat example, 256 to 512 bytes is often enough. For logs, file transfer, snapshots, repeated fields, or large strings, calculate this intentionally and set Nanopb bounds in the `.options` file.

## Why This Works

Pigweed RPC does not require HDLC. It requires complete RPC packet bytes on receive and a `ChannelOutput` for transmit. Electric UI COBS packets provide the complete-packet boundary, so they are a valid Pigweed transport.

## Migration Steps

1. Keep your existing Electric UI COBS serial implementation.
2. Reserve one Electric UI packet id, such as `"rpc"`.
3. Add `ElectricUiRpcChannelOutput` to send Pigweed responses as Electric UI binary packets.
4. Forward incoming `"rpc"` payloads to `server.ProcessPacket()`.
5. Keep non-RPC Electric UI packet ids if you need legacy messages during migration.
6. Move new command APIs into `.proto` services instead of adding more ad-hoc Electric UI variables.
