#include "ProtocolTests.h"
#include "RingBufferTests.h"
#include "ResponseQueueTests.h"
#include "ClientListTests.h"
#include "DeviceModelTests.h"
#include "NetworkLibTests.h"

int main()
{
    int failures = RunProtocolTests();
    failures += RunRingBufferTests();
    failures += RunResponseQueueTests();
    failures += RunClientListTests();
    failures += RunDeviceModelTests();
    failures += RunNetworkLibTests();
    return failures == 0 ? 0 : 1;
}
