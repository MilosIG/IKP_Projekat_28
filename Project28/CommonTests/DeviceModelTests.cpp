#include "DeviceModelTests.h"
#include "DeviceModel.h"
#include <stdio.h>
#include <string.h>

static int passed;
static int failed;

static void Check(bool success, const char* name)
{
    if (success)
        ++passed;
    else
    {
        ++failed;
        printf("FAIL %s\n", name);
    }
}

// Compare every address without relying on structure padding.
static bool SameDevice(const DeviceModel* a, const DeviceModel* b)
{
    return memcmp(a->coils, b->coils, sizeof(a->coils)) == 0 &&
           memcmp(a->registers, b->registers, sizeof(a->registers)) == 0;
}

// Start from nonzero values so missed addresses are observable.
static void TestInitialization(void)
{
    DeviceModel a, b;
    const DeviceModel zero = {};
    memset(&a, 0xFF, sizeof(a));
    Check(!InitializeDeviceModel(NULL), "null initialization");
    Check(InitializeDeviceModel(&a), "initialize");
    Check(memcmp(a.coils, zero.coils, sizeof(a.coils)) == 0, "all coils zero");
    Check(memcmp(a.registers, zero.registers, sizeof(a.registers)) == 0, "all registers zero");
    const uint16_t value = 0xFFFF;
    Check(InitializeDeviceModel(&b) && DeviceWriteCoil(&a, 999, 1) &&
          DeviceWriteRegisters(&a, 0, 1, &value, 1) && SameDevice(&b, &zero),
          "independent instances");
    Check(InitializeDeviceModel(&a) && SameDevice(&a, &zero), "reset after writes");
}

static void TestCoils(void)
{
    DeviceModel device, expected = {};
    InitializeDeviceModel(&device);
    uint8_t output[TOTAL_COILS];
    memset(output, 0xFF, sizeof(output));
    Check(DeviceWriteCoil(&device, 0, 1) && DeviceWriteCoil(&device, 999, 1), "coil endpoints");
    expected.coils[0] = expected.coils[999] = 1;
    Check(DeviceReadCoils(&device, 0, 1, output, 1) && output[0] == 1 && output[1] == 0xFF,
          "single coil");
    Check(DeviceReadCoils(&device, 997, 3, output, 3) &&
          output[0] == 0 && output[1] == 0 && output[2] == 1, "coils ending at 999");
    Check(DeviceReadCoils(&device, 0, TOTAL_COILS, output, TOTAL_COILS) &&
          memcmp(output, expected.coils, sizeof(output)) == 0, "all logical coils");
    Check(SameDevice(&device, &expected), "coil reads and unrelated addresses");
    expected.coils[0] = 0;
    Check(DeviceWriteCoil(&device, 0, 0) && SameDevice(&device, &expected), "clear one coil");
}

static void TestRegisters(void)
{
    DeviceModel device, expected = {};
    InitializeDeviceModel(&device);
    uint16_t values[MAX_WRITE_REGISTERS];
    uint16_t output[MAX_READ_REGISTERS] = {};
    const uint16_t start = TOTAL_REGISTERS - MAX_WRITE_REGISTERS;
    for (size_t i = 0; i < MAX_WRITE_REGISTERS; ++i)
        values[i] = (uint16_t)(0x1234 + i);
    values[1] = 0;
    values[MAX_WRITE_REGISTERS - 1] = 0xFFFF;
    Check(DeviceWriteRegisters(&device, 0, 1, values, 1) &&
          DeviceReadRegisters(&device, 0, 1, output, 1) && output[0] == 0x1234, "one register");
    expected.registers[0] = values[0];
    device.registers[start + 1] = 0xFFFF;
    Check(DeviceWriteRegisters(&device, start, MAX_WRITE_REGISTERS, values, MAX_WRITE_REGISTERS),
          "125 registers ending at 999");
    memcpy(expected.registers + start, values, sizeof(values));
    Check(SameDevice(&device, &expected), "only requested registers changed");
    Check(DeviceReadRegisters(&device, start, 3, output, 3) &&
          output[0] == 0x1234 && output[1] == 0 && output[2] == 0x1236, "host order and zero");
    Check(DeviceReadRegisters(&device, 999, 1, output, 1) && output[0] == 0xFFFF, "unsigned maximum");
    Check(DeviceReadRegisters(&device, start, MAX_READ_REGISTERS, output, MAX_READ_REGISTERS) &&
          memcmp(output, values, sizeof(values)) == 0, "read 125 registers");
    Check(SameDevice(&device, &expected), "register reads preserve device");
    Check(DeviceWriteRegisters(&device, start + 1, 3, device.registers + start, 3) &&
          memcmp(device.registers + start + 1, values, 3 * sizeof(values[0])) == 0,
          "overlapping register source");
}

// Use nonzero device state and distinct output sentinels to detect partial copies.
static void TestInvalidArguments(void)
{
    DeviceModel device;
    memset(device.coils, 1, sizeof(device.coils));
    memset(device.registers, 0xAB, sizeof(device.registers));
    const DeviceModel before = device;
    uint8_t coils[TOTAL_COILS + 1];
    uint16_t registers[MAX_READ_REGISTERS + 1];
    uint16_t values[MAX_WRITE_REGISTERS + 1] = {};
    uint8_t originalCoils[sizeof(coils)];
    uint16_t originalRegisters[MAX_READ_REGISTERS + 1];
    memset(coils, 0x55, sizeof(coils));
    memset(registers, 0x55, sizeof(registers));
    memcpy(originalCoils, coils, sizeof(coils));
    memcpy(originalRegisters, registers, sizeof(registers));

    Check(!DeviceReadCoils(NULL, 0, 1, coils, 1), "null coil reader");
    Check(!DeviceReadCoils(&device, 0, 1, NULL, 1), "null coil output");
    Check(!DeviceReadRegisters(NULL, 0, 1, registers, 1), "null register reader");
    Check(!DeviceReadRegisters(&device, 0, 1, NULL, 1), "null register output");
    Check(!DeviceWriteCoil(NULL, 0, 0), "null coil writer");
    Check(!DeviceWriteRegisters(NULL, 0, 1, values, 1), "null register writer");
    Check(!DeviceWriteRegisters(&device, 0, 1, NULL, 1), "null register input");
    Check(!DeviceWriteCoil(&device, 0, 2), "coil value 2");
    Check(!DeviceWriteCoil(&device, 999, 255), "coil value 255");
    Check(!DeviceWriteCoil(&device, 1000, 0), "coil address 1000");
    Check(!DeviceWriteCoil(&device, 65535, 0), "coil address 65535");

    const uint16_t starts[] = { 0, 999, 1000, 65535 };
    const uint16_t quantities[] = { 0, 2, 1, 2 };
    for (size_t i = 0; i < sizeof(starts) / sizeof(starts[0]); ++i)
    {
        uint16_t start = starts[i];
        uint16_t count = quantities[i];
        Check(!DeviceReadCoils(&device, start, count, coils, count), "invalid coil range");
        Check(!DeviceReadRegisters(&device, start, count, registers, count), "invalid read range");
        Check(!DeviceWriteRegisters(&device, start, count, values, count) &&
              SameDevice(&device, &before), "reject full write before any change");
    }
    Check(!DeviceReadCoils(&device, 0, 1001, coils, 1001), "1001 coils");
    Check(!DeviceReadRegisters(&device, 0, 126, registers, 126), "read 126");
    Check(!DeviceWriteRegisters(&device, 0, 126, values, 126), "write 126");
    Check(!DeviceReadCoils(&device, 0, 2, coils, 1), "short coil output");
    Check(!DeviceReadRegisters(&device, 0, 2, registers, 1), "short register output");
    Check(!DeviceWriteRegisters(&device, 0, 2, values, 1), "too few input values");
    Check(!DeviceWriteRegisters(&device, 0, 2, values, 3), "too many input values");
    Check(memcmp(coils, originalCoils, sizeof(coils)) == 0, "failed coil reads preserve output");
    Check(memcmp(registers, originalRegisters, sizeof(registers)) == 0,
          "failed register reads preserve output");
    Check(SameDevice(&device, &before), "failed operations preserve every address");
}

int RunDeviceModelTests(void)
{
    passed = failed = 0;
    TestInitialization();
    TestCoils();
    TestRegisters();
    TestInvalidArguments();
    printf("DeviceModel tests: %d passed, %d failed (device %zu bytes)\n",
           passed, failed, sizeof(DeviceModel));
    return failed;
}
