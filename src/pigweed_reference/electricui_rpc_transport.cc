#include "electricui_rpc_transport.h"

namespace tutorial::electricui_rpc {

pw::Status ElectricUiRpcChannelOutput::Send(pw::ConstByteSpan rpc_packet) {
  return ElectricUiSendBinaryPacket(message_id_, rpc_packet);
}

pw::Status ProcessElectricUiPacket(pw::rpc::Server& server,
                                   std::string_view message_id,
                                   pw::ConstByteSpan payload) {
  if (message_id != kRpcMessageId) {
    return pw::OkStatus();
  }

  // payload is exactly the raw pw_rpc packet bytes carried inside the Electric
  // UI packet. Do not COBS-decode here; that already happened before packet
  // parsing produced message_id and payload.
  return server.ProcessPacket(payload);
}

}  // namespace tutorial::electricui_rpc
