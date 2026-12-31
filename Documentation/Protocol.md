# Project 28 device register protocol

This custom TCP protocol draws inspiration from Modbus TCP and is not fully
Modbus TCP compliant. Client and Server share definitions in
[`Protocol.h`](../Project28/Common/Protocol.h).

## Frame layout

Offsets start at zero. All multi-byte numbers are unsigned and use network
byte order (big-endian), including addresses, quantities and register values.

| Offset | Bytes | Field |
| --- | ---: | --- |
| 0 | 2 | Transaction ID |
| 2 | 2 | Length |
| 4 | 1 | Function Code |
| 5 | 0–255 | Payload |

Length counts everything after the four-byte prefix, so
`Length = 1 + payload bytes` and `frame bytes = 4 + Length`.
Length ranges from 1 to 256. The five-byte header and up to 255 payload
bytes give a maximum frame of 260 bytes. The decoded host struct may contain
padding. Never transmit it directly or use its size as the header size.

## Requests and successful responses

Every response echoes the Transaction ID. Successful responses also echo
the Function Code. The table lists payload fields in wire order, with byte
widths in parentheses. Q denotes Quantity and B denotes the number of data
bytes following Byte Count. The last column gives request and response
Length values, excluding the four-byte prefix.

| Code and operation | Request payload | Success payload | Length (request / response) |
| --- | --- | --- | --- |
| 0x01 Read Coils | Start Address (2), Quantity (2) | Byte Count (1), packed coils (B) | 5 / 2 + ceil(Q / 8) |
| 0x03 Read Registers | Start Address (2), Quantity (2) | Byte Count (1), values (2Q) | 5 / 2 + 2Q |
| 0x05 Write Single Coil | Address (2), Value (2) | Echo Address (2), Value (2) | 5 / 5 |
| 0x10 Write Multiple Registers | Start Address (2), Quantity (2), values (2Q) | Start Address (2), Quantity (2) | 5 + 2Q / 5 |

Each device has 1,000 coils and 1,000 registers, each space addressed
from 0 through 999. For a range, require `Start Address + Q <= 1000`.
Read 1–1,000 coils or read or write 1–125 registers per request.
Register values are unsigned 16-bit integers (0–65535) in ascending address
order. For register reads B = 2Q. The 0x10 request has no Byte Count field.

Coils store logical 0 or 1. For reads B = ceil(Q / 8). Place the first
requested coil in bit 0 of the first byte, continue through bit 7, then
resume at bit 0 of the next byte. Zero all unused high bits of the final
byte. For a single write only 0x0000 (OFF) and 0xFF00 (ON) are valid.

## Framing and errors

TCP reads may split or combine frames. Wait for the four-byte prefix.
If Length is zero or exceeds 256, immediately close that client's connection
without sending an error. Otherwise wait for all `4 + Length` bytes before
processing the frame. Keep subsequent bytes for the next frame. Discard
any incomplete frame on disconnect.

For a complete frame with valid framing but an invalid request, return
the original Transaction ID (2 bytes), Length = 2 (2 bytes), the original
Function Code OR 0x80 (1 byte), and the Error Code (1 byte). The error
frame occupies 6 bytes. Validate the entire request before modifying any
device data. Failed writes must leave all values unchanged.

| Error Code | Meaning | Condition |
| --- | --- | --- |
| 0x01 | Illegal Function | Unsupported function code |
| 0x02 | Illegal Data Address | Address or range outside the device |
| 0x03 | Illegal Data Value | Invalid quantity or single-coil encoding |
| 0x04 | Invalid Request Format | Missing or extra payload bytes for the function and quantity |

## Worked request and size checks

Read two registers starting at address 0 with Transaction ID 1.

```text
00 01 00 05 03 00 00 00 02
```

The ID is `00 01`. Length is `00 05` because function `03`, start address
`00 00` and quantity `00 02` take 1 + 2 + 2 = 5 bytes. Adding the four-byte
prefix gives 9 bytes.

| Operation at maximum quantity | Request frame bytes | Success frame bytes |
| --- | ---: | ---: |
| Read 1,000 coils | 9 | 4 + 2 + 125 = 131 |
| Read 125 registers | 9 | 4 + 2 + 250 = 256 |
| Write one coil | 9 | 9 |
| Write 125 registers | 259 | 9 |

The largest supported request writes 125 registers. Its Length is
1 + 2 + 2 + 125 × 2 = 255 bytes. The complete frame occupies
4 + 255 = 259 bytes, one byte below the 260-byte limit.
