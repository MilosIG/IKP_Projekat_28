#pragma once

#include <stddef.h>
#include <stdint.h>

#define RING_BUFFER_CAPACITY 4096

typedef struct RingBuffer
{
    uint8_t data[RING_BUFFER_CAPACITY];
    size_t pushIdx;
    size_t popIdx;
    size_t count;
} RingBuffer;

// Initialize or reset to empty. A null buffer is rejected.
bool InitializeRingBuffer(RingBuffer* buffer);

// Return the number of unread bytes, or zero for a null buffer.
size_t RingBufferGetUsed(const RingBuffer* buffer);

// Return the remaining capacity, or zero for a null buffer.
size_t RingBufferGetFree(const RingBuffer* buffer);

// Use an initialized buffer and separate input/output arrays.
// Transfers are all-or-nothing. Failure leaves the buffer and output unchanged.
// Zero length succeeds without accessing data, which may then be NULL.

// Append bytes in order if the entire input fits.
bool RingBufferWrite(RingBuffer* buffer, const uint8_t* data, size_t length);

// Copy and consume the oldest bytes.
bool RingBufferRead(RingBuffer* buffer, uint8_t* data, size_t length);

// Copy the oldest bytes without consuming them.
bool RingBufferPeek(const RingBuffer* buffer, uint8_t* data, size_t length);

// Consume the oldest bytes without copying them.
bool RingBufferDiscard(RingBuffer* buffer, size_t length);
