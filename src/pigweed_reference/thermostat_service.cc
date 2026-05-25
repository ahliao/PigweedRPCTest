// Reference implementation for a real Pigweed target.
//
// This file is not compiled by the host simulator. Copy the shape into a Pigweed
// GN/Bazel/CMake target after generating thermostat.rpc.pb.h with Pigweed's
// Nanopb RPC code generator.

#include "pw_rpc/nanopb/server_reader_writer.h"
#include "pw_status/status.h"
#include "thermostat.rpc.pb.h"

namespace tutorial::thermostat {
namespace {

class ThermostatService final
    : public pw_rpc::nanopb::Thermostat::Service<ThermostatService> {
 public:
  pw::Status GetStatus(const Empty&, Status& response) {
    response = CurrentStatus();
    return pw::OkStatus();
  }

  pw::Status SetTarget(const SetTargetRequest& request, Status& response) {
    if (request.target_milli_c < 5000 || request.target_milli_c > 35000) {
      return pw::Status::InvalidArgument();
    }

    target_milli_c_ = request.target_milli_c;
    response = CurrentStatus();
    return pw::OkStatus();
  }

  void Watch(const WatchRequest& request,
             pw::rpc::NanopbServerWriter<Status>& writer) {
    for (uint32_t i = 0; i < request.sample_count; ++i) {
      current_milli_c_ += heater_on_ ? 250 : -100;
      heater_on_ = current_milli_c_ < target_milli_c_;
      writer.Write(CurrentStatus()).IgnoreError();
    }
    writer.Finish().IgnoreError();
  }

 private:
  Status CurrentStatus() const {
    Status status = Status_init_default;
    status.current_milli_c = current_milli_c_;
    status.target_milli_c = target_milli_c_;
    status.heater_on = heater_on_;
    return status;
  }

  int32_t current_milli_c_ = 21000;
  int32_t target_milli_c_ = 22000;
  bool heater_on_ = true;
};

ThermostatService thermostat_service;

}  // namespace

pw::rpc::Service& GetThermostatService() { return thermostat_service; }

}  // namespace tutorial::thermostat
