#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace demo {

// This executable is deliberately dependency-light so it can run before you set
// up Pigweed. It models the pieces Pigweed would provide in production:
//   - pw_rpc packet metadata: channel, service, method, call id, status
//   - Nanopb-encoded protobuf payloads
//   - a transport frame boundary

constexpr uint32_t kChannelId = 1;
constexpr uint32_t kThermostatServiceId = 0x54484552;  // "THER" for readability.
constexpr uint32_t kGetStatusMethodId = 1;
constexpr uint32_t kSetTargetMethodId = 2;
constexpr uint32_t kWatchMethodId = 3;

enum class PacketType : uint8_t {
  kRequest = 0,
  kResponse = 1,
  kServerStream = 2,
  kServerError = 3,
};

enum class StatusCode : uint8_t {
  kOk = 0,
  kInvalidArgument = 3,
  kNotFound = 5,
};

struct RpcPacket {
  PacketType type = PacketType::kRequest;
  uint32_t channel_id = kChannelId;
  uint32_t service_id = kThermostatServiceId;
  uint32_t method_id = 0;
  uint32_t call_id = 0;
  StatusCode status = StatusCode::kOk;
  std::vector<uint8_t> payload;
};

struct Status {
  int32_t current_milli_c = 0;
  int32_t target_milli_c = 0;
  bool heater_on = false;
};

void WriteU32(std::vector<uint8_t>& out, uint32_t value) {
  out.push_back(static_cast<uint8_t>(value & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 16) & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 24) & 0xff));
}

uint32_t ReadU32(const std::vector<uint8_t>& bytes, size_t& offset) {
  if (offset + 4 > bytes.size()) {
    throw std::runtime_error("truncated uint32");
  }
  const uint32_t value = static_cast<uint32_t>(bytes[offset]) |
                         (static_cast<uint32_t>(bytes[offset + 1]) << 8) |
                         (static_cast<uint32_t>(bytes[offset + 2]) << 16) |
                         (static_cast<uint32_t>(bytes[offset + 3]) << 24);
  offset += 4;
  return value;
}

void WriteVarint(std::vector<uint8_t>& out, uint32_t value) {
  while (value >= 0x80) {
    out.push_back(static_cast<uint8_t>(value | 0x80));
    value >>= 7;
  }
  out.push_back(static_cast<uint8_t>(value));
}

uint32_t ReadVarint(const std::vector<uint8_t>& bytes, size_t& offset) {
  uint32_t value = 0;
  uint32_t shift = 0;
  while (offset < bytes.size() && shift <= 28) {
    const uint8_t byte = bytes[offset++];
    value |= static_cast<uint32_t>(byte & 0x7f) << shift;
    if ((byte & 0x80) == 0) {
      return value;
    }
    shift += 7;
  }
  throw std::runtime_error("bad varint");
}

uint32_t ZigZagEncode(int32_t value) {
  return (static_cast<uint32_t>(value) << 1) ^ static_cast<uint32_t>(value >> 31);
}

int32_t ZigZagDecode(uint32_t value) {
  return static_cast<int32_t>((value >> 1) ^ (~(value & 1) + 1));
}

void WriteScalarField(std::vector<uint8_t>& out, uint32_t field_number, uint32_t value) {
  constexpr uint32_t kVarintWireType = 0;
  WriteVarint(out, (field_number << 3) | kVarintWireType);
  WriteVarint(out, value);
}

std::vector<uint8_t> EncodeSetTargetRequest(int32_t target_milli_c) {
  std::vector<uint8_t> payload;
  WriteScalarField(payload, 1, ZigZagEncode(target_milli_c));
  return payload;
}

int32_t DecodeSetTargetRequest(const std::vector<uint8_t>& payload) {
  size_t offset = 0;
  int32_t target = 0;
  while (offset < payload.size()) {
    const uint32_t key = ReadVarint(payload, offset);
    const uint32_t field = key >> 3;
    const uint32_t wire_type = key & 0x7;
    if (wire_type != 0) {
      throw std::runtime_error("only varint fields are supported in this demo");
    }
    const uint32_t value = ReadVarint(payload, offset);
    if (field == 1) {
      target = ZigZagDecode(value);
    }
  }
  return target;
}

std::vector<uint8_t> EncodeWatchRequest(uint32_t sample_count) {
  std::vector<uint8_t> payload;
  WriteScalarField(payload, 1, sample_count);
  return payload;
}

uint32_t DecodeWatchRequest(const std::vector<uint8_t>& payload) {
  size_t offset = 0;
  uint32_t sample_count = 0;
  while (offset < payload.size()) {
    const uint32_t key = ReadVarint(payload, offset);
    const uint32_t field = key >> 3;
    if ((key & 0x7) != 0) {
      throw std::runtime_error("only varint fields are supported in this demo");
    }
    const uint32_t value = ReadVarint(payload, offset);
    if (field == 1) {
      sample_count = value;
    }
  }
  return sample_count;
}

std::vector<uint8_t> EncodeStatus(const Status& status) {
  std::vector<uint8_t> payload;
  WriteScalarField(payload, 1, ZigZagEncode(status.current_milli_c));
  WriteScalarField(payload, 2, ZigZagEncode(status.target_milli_c));
  WriteScalarField(payload, 3, status.heater_on ? 1 : 0);
  return payload;
}

Status DecodeStatus(const std::vector<uint8_t>& payload) {
  size_t offset = 0;
  Status status;
  while (offset < payload.size()) {
    const uint32_t key = ReadVarint(payload, offset);
    const uint32_t field = key >> 3;
    if ((key & 0x7) != 0) {
      throw std::runtime_error("only varint fields are supported in this demo");
    }
    const uint32_t value = ReadVarint(payload, offset);
    if (field == 1) {
      status.current_milli_c = ZigZagDecode(value);
    } else if (field == 2) {
      status.target_milli_c = ZigZagDecode(value);
    } else if (field == 3) {
      status.heater_on = value != 0;
    }
  }
  return status;
}

std::vector<uint8_t> EncodePacket(const RpcPacket& packet) {
  std::vector<uint8_t> bytes;
  bytes.push_back(static_cast<uint8_t>(packet.type));
  bytes.push_back(static_cast<uint8_t>(packet.status));
  WriteU32(bytes, packet.channel_id);
  WriteU32(bytes, packet.service_id);
  WriteU32(bytes, packet.method_id);
  WriteU32(bytes, packet.call_id);
  WriteU32(bytes, static_cast<uint32_t>(packet.payload.size()));
  bytes.insert(bytes.end(), packet.payload.begin(), packet.payload.end());
  return bytes;
}

RpcPacket DecodePacket(const std::vector<uint8_t>& bytes) {
  if (bytes.size() < 22) {
    throw std::runtime_error("truncated packet");
  }
  size_t offset = 0;
  RpcPacket packet;
  packet.type = static_cast<PacketType>(bytes[offset++]);
  packet.status = static_cast<StatusCode>(bytes[offset++]);
  packet.channel_id = ReadU32(bytes, offset);
  packet.service_id = ReadU32(bytes, offset);
  packet.method_id = ReadU32(bytes, offset);
  packet.call_id = ReadU32(bytes, offset);
  const uint32_t payload_size = ReadU32(bytes, offset);
  if (offset + payload_size != bytes.size()) {
    throw std::runtime_error("packet payload size mismatch");
  }
  packet.payload.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset), bytes.end());
  return packet;
}

std::string Hex(const std::vector<uint8_t>& bytes) {
  std::ostringstream out;
  for (uint8_t byte : bytes) {
    out << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(byte) << ' ';
  }
  return out.str();
}

class ThermostatService {
 public:
  std::vector<RpcPacket> Handle(const RpcPacket& request) {
    if (request.channel_id != kChannelId || request.service_id != kThermostatServiceId) {
      return {ErrorFor(request, StatusCode::kNotFound)};
    }

    if (request.method_id == kGetStatusMethodId) {
      return {ResponseFor(request, EncodeStatus(CurrentStatus()))};
    }

    if (request.method_id == kSetTargetMethodId) {
      const int32_t target = DecodeSetTargetRequest(request.payload);
      if (target < 5000 || target > 35000) {
        return {ErrorFor(request, StatusCode::kInvalidArgument)};
      }
      target_milli_c_ = target;
      return {ResponseFor(request, EncodeStatus(CurrentStatus()))};
    }

    if (request.method_id == kWatchMethodId) {
      const uint32_t count = DecodeWatchRequest(request.payload);
      std::vector<RpcPacket> packets;
      for (uint32_t i = 0; i < count; ++i) {
        current_milli_c_ += heater_on_ ? 250 : -100;
        heater_on_ = current_milli_c_ < target_milli_c_;
        packets.push_back(StreamFor(request, EncodeStatus(CurrentStatus())));
      }
      return packets;
    }

    return {ErrorFor(request, StatusCode::kNotFound)};
  }

 private:
  Status CurrentStatus() const {
    Status status;
    status.current_milli_c = current_milli_c_;
    status.target_milli_c = target_milli_c_;
    status.heater_on = heater_on_;
    return status;
  }

  static RpcPacket ResponseFor(const RpcPacket& request, std::vector<uint8_t> payload) {
    RpcPacket response = request;
    response.type = PacketType::kResponse;
    response.status = StatusCode::kOk;
    response.payload = std::move(payload);
    return response;
  }

  static RpcPacket StreamFor(const RpcPacket& request, std::vector<uint8_t> payload) {
    RpcPacket response = ResponseFor(request, std::move(payload));
    response.type = PacketType::kServerStream;
    return response;
  }

  static RpcPacket ErrorFor(const RpcPacket& request, StatusCode status) {
    RpcPacket response = request;
    response.type = PacketType::kServerError;
    response.status = status;
    response.payload.clear();
    return response;
  }

  int32_t current_milli_c_ = 21000;
  int32_t target_milli_c_ = 22000;
  bool heater_on_ = true;
};

void PrintStatus(std::string_view prefix, const RpcPacket& packet) {
  if (packet.status != StatusCode::kOk) {
    std::cout << prefix << " status=" << static_cast<int>(packet.status) << '\n';
    return;
  }
  const Status status = DecodeStatus(packet.payload);
  std::cout << prefix << " current=" << status.current_milli_c / 1000.0
            << "C target=" << status.target_milli_c / 1000.0
            << "C heater=" << (status.heater_on ? "on" : "off") << '\n';
}

RpcPacket MakeRequest(uint32_t method_id, uint32_t call_id, std::vector<uint8_t> payload = {}) {
  RpcPacket request;
  request.type = PacketType::kRequest;
  request.channel_id = kChannelId;
  request.service_id = kThermostatServiceId;
  request.method_id = method_id;
  request.call_id = call_id;
  request.status = StatusCode::kOk;
  request.payload = std::move(payload);
  return request;
}

int RunDemo() {
  ThermostatService device;

  const RpcPacket get = MakeRequest(kGetStatusMethodId, 100);
  std::cout << "host -> device GetStatus packet: " << Hex(EncodePacket(get)) << '\n';
  const RpcPacket get_response = DecodePacket(EncodePacket(device.Handle(get).front()));
  PrintStatus("device -> host GetStatus", get_response);

  const RpcPacket set = MakeRequest(kSetTargetMethodId, 101, EncodeSetTargetRequest(24500));
  std::cout << "host -> device SetTarget payload: " << Hex(set.payload) << '\n';
  const RpcPacket set_response = device.Handle(set).front();
  PrintStatus("device -> host SetTarget", set_response);

  const RpcPacket watch = MakeRequest(kWatchMethodId, 102, EncodeWatchRequest(4));
  std::cout << "host -> device Watch request starts stream" << '\n';
  int index = 0;
  for (const RpcPacket& stream_packet : device.Handle(watch)) {
    PrintStatus("device -> host Watch[" + std::to_string(index++) + "]", stream_packet);
  }

  return 0;
}

bool RunTests() {
  const auto set_payload = EncodeSetTargetRequest(-12345);
  if (DecodeSetTargetRequest(set_payload) != -12345) {
    std::cerr << "SetTargetRequest round trip failed\n";
    return false;
  }

  Status original;
  original.current_milli_c = 21125;
  original.target_milli_c = 24000;
  original.heater_on = true;
  const Status decoded = DecodeStatus(EncodeStatus(original));
  if (original.current_milli_c != decoded.current_milli_c ||
      original.target_milli_c != decoded.target_milli_c ||
      original.heater_on != decoded.heater_on) {
    std::cerr << "Status round trip failed\n";
    return false;
  }

  ThermostatService service;
  const auto error = service.Handle(MakeRequest(kSetTargetMethodId, 1, EncodeSetTargetRequest(100000))).front();
  if (error.type != PacketType::kServerError || error.status != StatusCode::kInvalidArgument) {
    std::cerr << "Invalid target error handling failed\n";
    return false;
  }

  const auto stream = service.Handle(MakeRequest(kWatchMethodId, 2, EncodeWatchRequest(3)));
  if (stream.size() != 3 || stream[0].type != PacketType::kServerStream) {
    std::cerr << "Server stream handling failed\n";
    return false;
  }

  return true;
}

}  // namespace demo

int main(int argc, char** argv) {
  try {
    if (argc == 2 && std::string_view(argv[1]) == "--test") {
      return demo::RunTests() ? 0 : 1;
    }
    if (argc != 1) {
      std::cerr << "usage: rpc_host_demo [--test]\n";
      return 2;
    }
    return demo::RunDemo();
  } catch (const std::exception& exc) {
    std::cerr << "error: " << exc.what() << '\n';
    return 1;
  }
}
