#include "ProtocolTests.h"
#include "RingBufferTests.h"
#include "ResponseQueueTests.h"

int main()
{
    int failures = RunProtocolTests();
    failures += RunRingBufferTests();
    failures += RunResponseQueueTests();
    return failures == 0 ? 0 : 1;
}
