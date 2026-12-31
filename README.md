# iec104

A lightweight, work-in-progress **IEC 60870-5-104 (IEC 104)** multi-RTU TCP client written in C++23 using Boost.Asio and Boost.Interprocess.

It loads RTU configurations from a TOML file, spawns a worker thread per RTU, manages TCP connections, APCI framing (`I`, `S`, and `U` frames), sequence number tracking, and IEC 104 link timers (`t1`, `t2`, `t3`), and bridges raw ASDU payloads over POSIX/Boost interprocess message queues for a separate backend/frontend process.

## Features

- **Multi-RTU TOML configuration** via `toml++` (`default.toml`), supporting multiple `[[rtu]]` entries with per-RTU `k`, `w`, `t1`, `t2`, `t3`, and ASDU field size settings.
- **Threaded per-RTU engine** using `std::jthread`, each running its own `boost::asio::io_context` and `Connection`.
- **Async TCP transport** via `boost::asio` with a lock-free SPSC receive ring buffer (`boost::lockfree::spsc_queue`, 4096 bytes) and mutex-protected queued async writes.
- **Interprocess message queues** via `boost::interprocess::message_queue` (`MessageQueueData`, capacity 100 messages):
  - Shared outbound queue (`server_mq_id`) receiving `ASDU_RECV` payloads from all connections.
  - Per-connection inbound queues (`iec_<process_id><connection_id>`) accepting `SEND_ASDU` commands to transmit as I-frames.
  - Deterministic `connection_id` generation from IPv4 (exact 32-bit integer) or IPv6 (folded `boost::hash_range`).
- **APCI frame parsing & generation** for:
  - **U-frames**: sends `STARTDT-act` on connect, handles `STARTDT-con`, `TESTFR-act` (replies with `TESTFR-con`), and `TESTFR-con`.
  - **S-frames**: tracks `k` / `w` window parameters and sends S-frame acknowledgements when `w` unacknowledged I-frames are reached or when `t2` expires.
  - **I-frames**: parses APCI control fields, checks sequence numbers (`ssn`, `rsn`, `updt_s`, `updt_r`), dumps raw ASDU bytes in hex, forwards received ASDUs to the outbound message queue, and crafts/sends outbound I-frames from `SEND_ASDU` queue messages.
- **IEC 104 timers** using `boost::asio::steady_timer` (configurable per RTU):
  - `t1` (default `15`s): acknowledgement/response timeout — closes socket and resets connection state on expiry.
  - `t2` (default `10`s): delayed acknowledgement timeout — sends an S-frame.
  - `t3` (default `20`s): idle connection test timeout — sends `TESTFR-act` and starts `t1`.

## Dependencies

- **CMake** >= 3.20
- **C++23 compiler** (GCC or Clang)
- **Boost** (`boost::asio`, `boost::lockfree`, `boost::interprocess`, `boost::container_hash`, `boost::beast`, `boost::system`)
- **toml++ (`tomlplusplus` v3.5.2)** — fetched automatically by CMake via `FetchContent`
- **Threads** & **`rt`** (linked automatically on Linux / non-Apple UNIX for message queues)

## Build

```bash
cmake -B build
cmake --build build
```

This builds two targets:

- `build/iec104` — the IEC 104 client engine.
- `build/server` — placeholder backend server executable (currently cleans up stale `/dev/shm/iec_*` message queues).

## Configuration

RTUs are configured in TOML (see [default.toml](default.toml)):

```toml
[[rtu]]
ip_addr = "127.0.0.1"
port = 2404
k = 12
w = 8
t1 = 15
t2 = 10
t3 = 20

[rtu.asdu]
ioa_sz = 3
cot_sz = 2
ca_sz = 2
vsq_sz = 1
tid_sz = 1
```

All fields have defaults in `src/manage-configuration.cpp` matching the values above. Multiple `[[rtu]]` tables can be added to connect to several RTUs concurrently.

## Usage

```bash
./build/iec104 [config_file] [server_mq_id] [process_id]
```

Defaults when omitted:

- `config_file`: `default.toml`
- `server_mq_id`: `iec_server_default_in`
- `process_id`: current PID (`getpid()`)

Example:

```bash
./build/iec104 default.toml iec_server_default_in my_client
```

To clear stale message queues left in `/dev/shm` matching the `iec_` prefix:

```bash
./build/server
```

## Project Structure

```text
.
├── CMakeLists.txt
├── LICENSE.txt
├── default.toml                        # Default TOML RTU configuration
├── include/
│   ├── iec104_engine/
│   │   ├── connection.hpp              # Connection state machine, async I/O, timers, APCI parser, IPC
│   │   └── packet-proc.hpp             # APCI structs and constant U-frame byte definitions
│   └── shared/
│       ├── definitions.hpp             # Shared constants (max_messages)
│       ├── manage-configuration.hpp    # TOML config structs and loader declaration
│       └── message_structs.hpp         # IPC MessageType / MessageQueueData and helper declarations
└── src/
    ├── main.cpp                        # CLI entry point, message queue setup, per-RTU worker threads
    ├── manage-configuration.cpp        # TOML config loader using toml++
    ├── message_structs.cpp             # Timestamp and connection ID helper implementations
    └── server.cpp                      # Backend server stub (stale queue cleanup; WebSocket planned)
```

## Status & Planned Work

This project is an early prototype. Completed and planned items:

- [x] TOML configuration loading with `toml++` (`default.toml`).
- [x] Make `k`, `w`, and timer values (`t1`, `t2`, `t3`) configurable per RTU.
- [x] Multi-RTU threaded execution with Boost.Interprocess message queues.
- [x] Remove unused `iec104class.cpp` stub.
- [ ] Implement WebSocket backend in `src/server.cpp` using `boost::beast` and pair with a separate frontend.
- [ ] Full ASDU decoding (currently dumps raw hex bytes and forwards raw bytes over IPC).
- [ ] Implement general interrogation command helper (`craft_and_send_gi_act`).
- [ ] Add graceful `STOPDT` handling, automatic reconnection logic, and clean message queue teardown on exit.
- [ ] Use `[client]` config table and configured ASDU field sizes (`ioa_sz`, `cot_sz`, `ca_sz`, `vsq_sz`, `tid_sz`) in frame handling.
- [ ] Under GI implementation in server, set up schema to send back message to the frontend application.
- [x] Write a few ASDU parser methods.
- [ ] Setup a new Messaging struct to pass messages to the "handlers" 

## License

Licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [LICENSE.txt](LICENSE.txt) for details.
