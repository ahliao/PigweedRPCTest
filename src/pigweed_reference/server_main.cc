// Reference setup for a real embedded Pigweed server.
//
// Production code usually differs only in the transport implementation. UART,
// USB CDC, SPI, BLE, or a test socket all eventually feed bytes into an RPC
// channel and write response bytes back to the host.

#include <array>

#include "pw_rpc/server.h"
#include "pw_rpc/system_server/rpc_server.h"
#include "pw_stream/stream.h"

namespace tutorial::thermostat {
pw::rpc::Service& GetThermostatService();
}

namespace {

// Replace this with pw_stream_uart, pw_stream_socket, a USB stream, or a small
// adapter around your RTOS driver.
pw::stream::ReaderWriter& RpcTransport();

}  // namespace

int main() {
  pw::rpc::system_server::Init(RpcTransport());
  pw::rpc::system_server::Server().RegisterService(
      tutorial::thermostat::GetThermostatService());

  // This loop reads framed RPC packets from RpcTransport and dispatches them to
  // registered services. On bare metal, call it from the main loop or an RPC task.
  pw::rpc::system_server::Start();
}
