#pragma once

#include "Protocol.h"

// The server owns one device shared by all connections.
typedef struct DeviceModel
{
    uint8_t coils[TOTAL_COILS];
    uint16_t registers[TOTAL_REGISTERS];
} DeviceModel;

// Invalid arguments return false without changing the device or output.
// Initialize or reset every coil and register to zero.
bool InitializeDeviceModel(DeviceModel* device);

// Read one logical byte per coil into a separate array. Capacity counts coils.
bool DeviceReadCoils(const DeviceModel* device, uint16_t startAddress, uint16_t quantity,
                     uint8_t* output, size_t outputCapacity);

// Read host-order values into a separate array. Capacity counts registers.
bool DeviceReadRegisters(const DeviceModel* device, uint16_t startAddress, uint16_t quantity,
                         uint16_t* output, size_t outputCapacity);

// Set one coil to logical 0 or 1.
bool DeviceWriteCoil(DeviceModel* device, uint16_t address, uint8_t value);

// Write the entire host-order range only when valueCount equals quantity.
bool DeviceWriteRegisters(DeviceModel* device, uint16_t startAddress, uint16_t quantity,
                          const uint16_t* values, size_t valueCount);
