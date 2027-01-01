#pragma once

#include "DeviceModel.h"
#include "RequestParser.h"

// Pass the matching result and request from a complete InspectRequest call.
// Use separate, non-overlapping storage for the device, request and outputs.
// True returns a complete success or protocol error frame and its size in bytes.
// False leaves the device, responseBuffer and responseSize unchanged.
// The server must reserve a response slot before executing a write. Commit the
// response before discarding the request. This function does neither operation.
bool ProcessRequest(DeviceModel* device, RequestResult result, const ParsedRequest* request,
                    uint8_t* responseBuffer, size_t responseCapacity, size_t* responseSize);
