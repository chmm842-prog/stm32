# Modbus RTU Register Map

Status: W1 flow setpoint approved. All other device addresses remain open.

## Protocol baseline

- Transport: RS485, USART2.
- Default serial settings: 115200 bit/s, 8N1 (configurable). This project uses
  one stop bit by default. The Modbus no-parity convention uses two (§3.3).
- Default slave address is 1. Valid configurable slave addresses are 1–247.
- Supported function codes: 0x01, 0x03, 0x04, 0x05, 0x06, 0x10.
- Exception codes: 0x01 (illegal function), 0x02 (illegal data address), 0x03 (illegal data value).
- Multi-register values: 16-bit big-endian; 32-bit values use high word first.
- Broadcast station 0 only applies writes explicitly permitted for every destination. Always check the original ADU station byte and stay silent, including on parse errors and reads.

## Approved W1 holding register

| Zero-based address | Entry | Access | Encoding | Ownership and persistence |
|---|---|---|---|---|
| `0x0000` | Flow setpoint (SP) | FC03 read, authorized **unicast only** FC06 or FC10 write | u16, 0.01% per count, 0–10000 inclusive | Application supplies initial RAM value. Task_Comm publishes accepted SP to Task_Control. No Flash save. |

- The station byte and register address are separate. Station 1 may write holding address zero. Station 0 cannot change SP and receives no reply.
- FC10 must target exactly this one word in the W1 map. Crossing its end or writing without permission returns exception 02 on unicast. An out-of-range value returns 03. Rejection leaves SP unchanged.
- Call `mb_registers_init_sp` with the current application authorization and a valid RAM word before processing requests. Refresh the view when permission changes. A failed initialization leaves the supplied map empty. No control mode or startup value is inferred.
- `mb_registers_process` accepts one complete ADU. The caller owns the RAM snapshot exclusively during processing. Transmit only a nonzero response length. Publish only accepted writes (`write_applied`). The protocol layer does not operate the actuator or change controller state.

### Example at station 1

Hex bytes below omit the two CRC bytes. Append CRC16 low byte first on the wire.

| Request | Expected response | Effect |
|---|---|---|
| `01 06 00 00 17 70` | `01 06 00 00 17 70` | Authorized write sets SP to 60.00% |
| `01 03 00 00 00 01` | `01 03 02 17 70` | Read back that value |
| `00 06 00 00 00 01` | Silent | SP remains 60.00% |

## Proposed input registers

The [system design baseline](00_system_design_spec.md) defines the data and fault behavior in §§2.3, 2.4, and 3.1–3.3. These entries are not enabled by the W1 map.

| Address | Entry | Access | Data owner | Proposed wire type, scale, and range | Default / persistence |
|---|---|---|---|---|---|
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

## Access rules

- Coils, holding registers, and input registers have separate address spaces. Address and access validation must use the function code's space.
- Successful single or multiple writes follow validation of the full request and application to RAM. Any persistent save follows via Task_Storage (§3.3).
- FC10 validates every destination and value before applying any writes. For a future 32-bit writable entry, propose requiring both words in one FC10 request, with the high word first.
- Validate broadcast writes through the applicable access rules while keeping the response silent. Command-specific broadcast permissions are a review item.

Do not assign further addresses until the parameter ownership, persistence policy, and
read/write behavior have been reviewed against the system specification.
