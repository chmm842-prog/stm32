# Modbus RTU Register Map

Status: interface skeleton; register addresses and scaling are not frozen yet.

## Protocol baseline

- Transport: RS485, USART2.
- Default serial settings: 115200 bit/s, 8N1 (configurable).
- Default slave address is 1. Valid configurable slave addresses are 1–247.
- Supported function codes: 0x01, 0x03, 0x04, 0x05, 0x06, 0x10.
- Exception codes: 0x01 (illegal function), 0x02 (illegal data address), 0x03 (illegal data value).
- Multi-register values: 16-bit big-endian; 32-bit values use high word first.
- Broadcast address 0 accepts supported writes and remains silent for every request, including writes with invalid data and broadcast reads. All response paths must check the station byte in the original ADU before building a reply.

## Register table

| Address | Name | Access | Unit / scale | Range | Default |
|---|---|---|---|---|---|
| TBD | To be assigned after parameter structure review | TBD | TBD | TBD | TBD |

Do not assign addresses until the parameter ownership, persistence policy, and
read/write behavior have been reviewed against the system specification.
