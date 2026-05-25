#!/usr/bin/env bash
set -euo pipefail

protoc --proto_path=proto --descriptor_set_out=/tmp/thermostat.pb proto/thermostat.proto
echo "proto/thermostat.proto parsed successfully"
