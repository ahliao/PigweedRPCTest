// Reference setup for Pigweed RPC over Electric UI COBS packets.
//
// Use this instead of pw_rpc/system_server when Electric UI already owns the
// serial frame format. The main loop receives bytes, lets Electric UI decode
// COBS frames and packet ids, and forwards only the "rpc" binary payload to
// Pigweed RPC.

#include <array>
#include <cstddef>
#include <string_view>

#include "electricui_rpc_transport.h"
#include "pw_bytes/span.h"
#include "pw_rpc/channel.h"
#include "pw_rpc/server.h"
#include "pw_status/status.h"

namespace tutorial::thermostat {
pw::rpc::Service& GetThermostatService();
}

namespace {

tutorial::electricui_rpc::ElectricUiRpcChannelOutput rpc_output;

pw::rpc::Channel channels[] = {
    pw::rpc::Channel::Create<1>(&rpc_output),
};

pw::rpc::Server rpc_server(channels);

// Replace these declarations with your project's Electric UI integration.
// The important contract is that OnElectricUiPacket() is called with a complete
// decoded Electric UI packet, not with raw serial bytes.
void PollSerialAndDecodeElectricUiPackets();

}  // namespace

void OnElectricUiPacket(std::string_view message_id, pw::ConstByteSpan payload) {
  tutorial::electricui_rpc::ProcessElectricUiPacket(
      rpc_server, message_id, payload)
      .IgnoreError();
}

int main() {
  rpc_server.RegisterService(tutorial::thermostat::GetThermostatService());

  while (true) {
    // This should read UART/USB bytes, COBS-decode Electric UI frames, parse the
    // Electric UI packet id and payload, then call OnElectricUiPacket().
    PollSerialAndDecodeElectricUiPackets();
  }
}
