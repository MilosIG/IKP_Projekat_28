#include "ProtocolTests.h"
#include "RingBufferTests.h"

int main()
{
    int failures = RunProtocolTests();
    failures += RunRingBufferTests();
    return failures == 0 ? 0 : 1;
}
