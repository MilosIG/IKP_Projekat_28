#include "ProtocolTests.h"
#include "RingBufferTests.h"
#include "ResponseQueueTests.h"
#include "ClientListTests.h"
#include "DeviceModelTests.h"
#include "RequestParserTests.h"
#include "RequestProcessorTests.h"
#include "NetworkLibTests.h"

int main()
{
    int failures = RunProtocolTests();
    failures += RunRingBufferTests();
    failures += RunResponseQueueTests();
    failures += RunClientListTests();
    failures += RunDeviceModelTests();
    failures += RunRequestParserTests();
    failures += RunRequestProcessorTests();
    failures += RunNetworkLibTests();
    return failures == 0 ? 0 : 1;
}
