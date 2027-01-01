#include "DeviceModel.h"
#include <string.h>

// Check the start first so subtraction cannot underflow.
static bool ValidRange(uint16_t start, uint16_t quantity, size_t total, size_t limit)
{
    return start < total && quantity >= MIN_QUANTITY && quantity <= limit &&
           quantity <= total - start;
}

bool InitializeDeviceModel(DeviceModel* device)
{
    if (device == NULL)
        return false;

    for (size_t i = 0; i < TOTAL_COILS; ++i)
        device->coils[i] = 0;
    for (size_t i = 0; i < TOTAL_REGISTERS; ++i)
        device->registers[i] = 0;
    return true;
}

bool DeviceReadCoils(const DeviceModel* device, uint16_t startAddress, uint16_t quantity,
                     uint8_t* output, size_t outputCapacity)
{
    if (device == NULL || output == NULL || outputCapacity < quantity ||
        !ValidRange(startAddress, quantity, TOTAL_COILS, MAX_READ_COILS))
        return false;

    for (size_t i = 0; i < quantity; ++i)
        output[i] = device->coils[startAddress + i];
    return true;
}

bool DeviceReadRegisters(const DeviceModel* device, uint16_t startAddress, uint16_t quantity,
                         uint16_t* output, size_t outputCapacity)
{
    if (device == NULL || output == NULL || outputCapacity < quantity ||
        !ValidRange(startAddress, quantity, TOTAL_REGISTERS, MAX_READ_REGISTERS))
        return false;

    for (size_t i = 0; i < quantity; ++i)
        output[i] = device->registers[startAddress + i];
    return true;
}

bool DeviceWriteCoil(DeviceModel* device, uint16_t address, uint8_t value)
{
    if (device == NULL || address >= TOTAL_COILS || value > 1)
        return false;

    device->coils[address] = value;
    return true;
}

bool DeviceWriteRegisters(DeviceModel* device, uint16_t startAddress, uint16_t quantity,
                          const uint16_t* values, size_t valueCount)
{
    if (device == NULL || values == NULL || valueCount != quantity ||
        !ValidRange(startAddress, quantity, TOTAL_REGISTERS, MAX_WRITE_REGISTERS))
        return false;

    // The source may be an overlapping range in this device.
    memmove(device->registers + startAddress, values, quantity * sizeof(*values));
    return true;
}
