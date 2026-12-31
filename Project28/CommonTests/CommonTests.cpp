#include "ProtocolTests.h"
#include "RingBufferTests.h"
#include "ResponseQueueTests.h"
#include "ClientListTests.h"

int main()
{
    int failures = RunProtocolTests();
    failures += RunRingBufferTests();
    failures += RunResponseQueueTests();
    failures += RunClientListTests();
    return failures == 0 ? 0 : 1;
}
