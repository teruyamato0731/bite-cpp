# MCU-to-host UART payload

This is a transport-independent **payload** example for a small MCU/Linux or
ROS 2 application, with a runnable host file/pipe demonstration. It does not
implement a serial driver, packet framing, CRC, link recovery or a motor command
application. No physical board is needed to reproduce the wire check.

Use one shared schema like [uart_payload.cpp](uart_payload.cpp). With binary32
floats and a one-byte mode, the buffer is exactly nine bytes even if the C++
struct has alignment padding.

| Field | C++ type | Example | Wire (hex) |
| --- | --- | --- | --- |
| velocity | float | 1.0 | 00 00 80 3f |
| torque | float | 0.5 | 00 00 00 3f |
| mode | std::uint8_t | 2 | 02 |

On an MCU, call `bite::encode(command, payload)` into a fixed
`std::array<std::byte, bite::fixed_encoded_size_v<MotorCommand>>` and check the
returned byte count. Pass that payload to your transport adapter. On the
receiving side, collect a complete frame, verify its framing/integrity checks,
then call `bite::decode<MotorCommand>(payload)` and check the result before using
the values. Short and trailing payloads are rejected. Decoding does not validate
application-specific range, finite-value, mode, or freshness constraints; check
those independently before commanding any hardware.

## Try it on the host

From the repository root (GCC 15 or the supported Clang toolchain):

```sh
cmake -S . -B build/examples -DCMAKE_CXX_COMPILER=g++-15 \
  -DBITE_BUILD_EXAMPLES=ON -DBITE_BUILD_TESTS=OFF
cmake --build build/examples --target bite_uart_payload_example
demo=build/examples/examples/bite_uart_payload_example
"$demo"                          # self-test: golden bytes and malformed payloads
"$demo" --encode > packet.bin     # nine raw bytes (Linux)
od -An -tx1 packet.bin
"$demo" --decode < packet.bin
```

Expected output: `00 00 80 3f 00 00 00 3f 02` and
`velocity=1.000 torque=0.500 mode=2`.

Python's standard-library `struct` supplies an independent wire-format
reference, without requiring bite on the receiving host:

```sh
python3 - <<'PY'
import struct
from pathlib import Path
payload = Path("packet.bin").read_bytes()
assert payload == struct.pack("<ffB", 1.0, 0.5, 2)
print(struct.unpack("<ffB", payload))
Path("host.bin").write_bytes(struct.pack("<ffB", -2.5, 0.75, 7))
PY
"$demo" --decode < host.bin
```

Expected decoded output: `velocity=-2.500 torque=0.750 mode=7`.

A UART is a byte stream, not a packet transport. Never assume one read
returns a complete nine-byte payload. In a robust link, use a framing scheme
and a bounded receiver (e.g. length/delimiter, timeout, integrity check and
resynchronization) above bite. This host adapter uses EOF as a file/pipe
boundary and is **not** a serial receiver; do not direct it at a live tty and
expect EOF or recovery. A board-specific transport and hardware validation
are separate follow-up work.

The demonstration's file I/O runs on a host; only the caller-provided buffer
and schema/codec operations are intended for an embedded target. See
[wire format](../docs/wire-format.md) and [embedded toolchain
requirements](../docs/installation.md#embedded-projects).
