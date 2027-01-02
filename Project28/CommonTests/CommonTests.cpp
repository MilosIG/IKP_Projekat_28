#include "ProtocolTests.h"
#include "RingBufferTests.h"
#include "ResponseQueueTests.h"
#include "ClientListTests.h"
#include "DeviceModelTests.h"
#include "RequestParserTests.h"
#include "RequestProcessorTests.h"
#include "NetworkLibTests.h"
#include "PendingTableTests.h"
#include "ClientProtocolTests.h"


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
    failures += RunPendingTableTests();
    failures += RunClientProtocolTests();
    return failures == 0 ? 0 : 1;
}
