// Electric UI COBS transport adapter for Pigweed RPC.
//
// This reference code shows the integration boundary when you already use
// Electric UI's COBS framing and packet structure, but want Pigweed RPC/Nanopb
// as the command API inside those packets.
//
// Wire format, conceptually:
//   UART bytes
//     -> Electric UI COBS frame
//       -> Electric UI packet with message id "rpc"
//         -> raw pw_rpc packet bytes
//
// This file is not compiled by the host simulator. Copy the pattern into your
// firmware project and connect the two ElectricUi* functions to your existing
// Electric UI packet encoder/decoder.

#pragma once

#include <cstddef>
#include <string_view>

#include "pw_bytes/span.h"
#include "pw_rpc/channel.h"
#include "pw_rpc/server.h"
#include "pw_status/status.h"

namespace tutorial::electricui_rpc {

inline constexpr std::string_view kRpcMessageId = "rpc";

// Implement this with your existing Electric UI packet writer. It must create
// an Electric UI packet with id "rpc", put rpc_packet in the binary payload,
// COBS-encode the full Electric UI packet, and write it to the serial link.
pw::Status ElectricUiSendBinaryPacket(std::string_view message_id,
                                      pw::ConstByteSpan payload);

// Pigweed calls ChannelOutput::Send whenever an RPC response or server-stream
// packet needs to go back to the host.
class ElectricUiRpcChannelOutput final : public pw::rpc::ChannelOutput {
 public:
  explicit ElectricUiRpcChannelOutput(std::string_view message_id = kRpcMessageId)
      : message_id_(message_id) {}

  std::string_view name() const override { return "electricui-rpc"; }

  pw::Status Send(pw::ConstByteSpan rpc_packet) override;

 private:
  std::string_view message_id_;
};

// Call this from your Electric UI packet receive handler after COBS decoding and
// packet parsing. Only the packet with id "rpc" is forwarded to Pigweed.
pw::Status ProcessElectricUiPacket(pw::rpc::Server& server,
                                   std::string_view message_id,
                                   pw::ConstByteSpan payload);

}  // namespace tutorial::electricui_rpc
