# Modbus RTU Register Map

Status: review draft. Register addresses and wire encodings remain open.

## Protocol baseline

- Transport: RS485, USART2.
- Default serial settings: 115200 bit/s, 8N1 (configurable).
- Default slave address is 1. Valid configurable slave addresses are 1–247.
- Supported function codes: 0x01, 0x03, 0x04, 0x05, 0x06, 0x10.
- Exception codes: 0x01 (illegal function), 0x02 (illegal data address), 0x03 (illegal data value).
- Multi-register values: 16-bit big-endian; 32-bit values use high word first.
- Broadcast address 0 accepts supported writes and remains silent for every request, including writes with invalid data and broadcast reads. All response paths must check the station byte in the original ADU before building a reply.

## Proposed W1 register entries

The [system design baseline](00_system_design_spec.md) defines the data and fault behavior in §§2.3, 2.4, and 3.1–3.3. The entries below are candidates for the first register access implementation.

| Address | Entry | Access | Data owner | Proposed wire type, scale, and range | Default / persistence |
|---|---|---|---|---|---|
| TBD | Flow setpoint (SP) | Holding register, FC03 read / FC06 or FC10 write | Task_Control setpoint, updated through Task_Comm | u16, 0.01%, 0–100% | Startup value TBD. RAM only by default (§3.3) |
| TBD | Measured flow (PV) | Input register, FC04 read | Task_Control measurement | u16, 0.01%, 0–100% when valid. Fault display policy TBD | Live value |
| TBD | Measured loop current | Input register, FC04 read | Task_Control ADC conversion and calibration | 0.001 mA. Type and representable range TBD after front-end review | Live value |
| TBD | Measured valve position | Input register, FC04 read | Task_Control encoder feedback | u16, 0.01%, 0–100%. Behavior before homing TBD | Live value |
| TBD | Controller state | Input register, FC04 read | Task_Control state machine | u16 proposed. Wire values TBD | Live value |
| TBD | Active fault code | Input register, FC04 read | Fault owner publishes code to the app status snapshot | Code values from §2.4. Encoding for no active fault and multiple faults TBD | Live value. Fault-log storage is separate |

## Candidates for later integration

| Entry | Proposed access | Data owner and persistence | Open decisions |
|---|---|---|---|
| Fault reset | FC05 command coil | Task_Control checks the reset conditions in §2.4. Command is transient | FC01 readback, accepted command values, and broadcast permissions |
| HIL model parameters τ, θ, K | Holding registers, FC03 read with FC06 or FC10 writes by field width | Task_Comm publishes a parameter snapshot. TIM6 adopts it at the next model tick (§3.1) | Encoding, bounds, startup values, persistence, and write permissions |
| HIL current fault injection | FC05 command coil | HIL model, transient diagnostic command (§3.1) | Enable conditions, duration, FC01 readback, and broadcast permissions |
| Current loop calibration | Holding registers | Task_Control consumes the calibration. Task_Storage persists the coefficients in the parameter area (§3.2) | Writable representation, authorized mode, and range checks |
| Process safe opening and enable | Configuration candidate | Task_Control enforces §2.4. Movement to a configured opening requires explicit enable and process confirmation | Whether to expose a Modbus write, authorized mode, encoding, and persistence |
| Station address and serial settings | Configuration candidate | Task_Comm / RS485 configuration (§3.3) | Configuration interface, application timing, and persistence |

## Access rules for review

- Coils, holding registers, and input registers have separate address spaces. Address and access validation must use the function code's space.
- Successful single or multiple writes follow validation of the full request and application to RAM. Any persistent save follows via Task_Storage (§3.3).
- For FC10, the proposed rule is to validate every destination and value before applying any writes. For a 32-bit writable entry, propose requiring both words in one FC10 request, with the high word first.
- Validate broadcast writes through the applicable access rules while keeping the response silent. Command-specific broadcast permissions are a review item.

Do not assign addresses until the parameter ownership, persistence policy, and
read/write behavior have been reviewed against the system specification.
