#include "RingBuffer.h"

bool InitializeRingBuffer(RingBuffer* buffer)
{
    if (buffer == NULL)
        return false;

    buffer->pushIdx = 0;
    buffer->popIdx = 0;
    buffer->count = 0;
    return true;
}

size_t RingBufferGetUsed(const RingBuffer* buffer)
{
    return buffer == NULL ? 0 : buffer->count;
}

size_t RingBufferGetFree(const RingBuffer* buffer)
{
    return buffer == NULL ? 0 : RING_BUFFER_CAPACITY - buffer->count;
}

bool RingBufferWrite(RingBuffer* buffer, const uint8_t* data, size_t length)
{
    if (buffer == NULL || (length != 0 && data == NULL) || length > RingBufferGetFree(buffer))
        return false;

    for (size_t i = 0; i < length; ++i)
    {
        buffer->data[buffer->pushIdx] = data[i];
        buffer->pushIdx = (buffer->pushIdx + 1) % RING_BUFFER_CAPACITY;
    }
    buffer->count += length;
    return true;
}

bool RingBufferPeek(const RingBuffer* buffer, uint8_t* data, size_t length)
{
    if (buffer == NULL || (length != 0 && data == NULL) || length > buffer->count)
        return false;

    size_t index = buffer->popIdx;
    for (size_t i = 0; i < length; ++i)
    {
        data[i] = buffer->data[index];
        index = (index + 1) % RING_BUFFER_CAPACITY;
    }
    return true;
}

bool RingBufferDiscard(RingBuffer* buffer, size_t length)
{
    if (buffer == NULL || length > buffer->count)
        return false;

    buffer->popIdx = (buffer->popIdx + length) % RING_BUFFER_CAPACITY;
    buffer->count -= length;
    return true;
}

bool RingBufferRead(RingBuffer* buffer, uint8_t* data, size_t length)
{
    if (!RingBufferPeek(buffer, data, length))
        return false;

    return RingBufferDiscard(buffer, length);
}
