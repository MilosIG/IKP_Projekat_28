#include "ProtocolTests.h"
#include "RingBufferTests.h"
#include "ResponseQueueTests.h"
#include "ClientListTests.h"
#include "DeviceModelTests.h"

int main()
{
    int failures = RunProtocolTests();
    failures += RunRingBufferTests();
    failures += RunResponseQueueTests();
    failures += RunClientListTests();
    failures += RunDeviceModelTests();
    return failures == 0 ? 0 : 1;
}
