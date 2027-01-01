# iec104

A lightweight, work-in-progress **IEC 60870-5-104 (IEC 104)** multi-RTU TCP client, backend server, and web monitor written in C++23 using Boost.Asio, Boost.Interprocess, and Crow.

It loads RTU configurations from a TOML file, spawns a worker thread per RTU in the IEC 104 engine, manages TCP connections, APCI framing (`I`, `S`, and `U` frames), sequence number tracking, and IEC 104 link timers (`t1`, `t2`, `t3`), bridges ASDU payloads and link events over POSIX/Boost interprocess message queues to a Crow HTTP/WebSocket backend, and streams parsed ASDUs and connection status to a browser UI.

![Client Screenshot](./assets/current_screenshot.png)

## Architecture & Workflow

```text
  web/index.html (Browser UI)
        │  HTTP GET / , GET /api/rtus
        │  Binary WebSocket /ws (SEND_GI, SEND_ASDU / RECV_ASDU, CONN_UP, CONN_FAIL, PROT_ERR)
        ▼
  build/server (src/server.cpp — Crow HTTP/WS Server on :5000)
        │  1. Cleans stale /dev/shm/iec_* queues & forks ./iec104
        │  2. Inbound MQ (iec_server_default_in): receives ASDU_RECV, CONN_UP, CONN_FAIL, PROT_ERR
        │  3. Parses ASDUs (src/asdu.cpp), runs GI state machine (GI_SENT → GI_ACKED → GI_TERM)
        │  4. Outbound MQs (iec_<pid><connection_id>): sends SEND_ASDU commands
        ▼
  build/iec104 (src/main.cpp — IEC 104 Client Engine)
        │  Spawns one std::jthread + boost::asio::io_context + Connection per [[rtu]]
        ▼
  RTU / Slave Devices (TCP :2404)
```

1. **Startup**: `server` cleans up stale `/dev/shm/iec_*` message queues, loads the TOML configuration, maps each RTU's `connection_id`, forks `./iec104`, and waits for the engine to signal readiness on `iec_server_default_in`.
2. **Engine (`iec104`)**: Spawns a `std::jthread` per `[[rtu]]` entry, connects over TCP, sends `STARTDT-act`, handles `U`/`S`/`I` frames and timers (`t1`, `t2`, `t3`), and forwards `ASDU_RECV`, `CONN_UP`, `CONN_FAIL`, and `PROT_ERR` events to `server`.
3. **Backend (`server`)**: Consumes events from `iec_server_default_in`, parses incoming ASDUs into `HandlerMessageData`, routes General Interrogation (`C_IC_NA_1`) responses through a lock-free SPSC queue per active GI request, and broadcasts binary `MessageWebSocket` frames to connected WebSocket clients.
4. **Web UI (`web/index.html`)**: Served at `http://localhost:5000/`. Fetches `/api/rtus`, connects to `/ws`, displays live RTU connection status, lets you trigger General Interrogation (`Send GI`) or send custom hex ASDUs, and logs decoded ASDUs and events.

## Features

- **Multi-RTU TOML configuration** via `toml++` (`default.toml`), supporting multiple `[[rtu]]` entries with `common_address`, per-RTU `k`, `w`, `t1`, `t2`, `t3`, and ASDU field size settings.
- **Threaded per-RTU engine** using `std::jthread`, each running its own `boost::asio::io_context` and `Connection`.
- **Async TCP transport** via `boost::asio` with a lock-free SPSC receive ring buffer (`boost::lockfree::spsc_queue`, 4096 bytes) and mutex-protected queued async writes.
- **Interprocess message queues** via `boost::interprocess::message_queue` (`MessageQueueData`, capacity 100 messages):
  - Shared outbound queue (`server_mq_id`, default `iec_server_default_in`) receiving `ASDU_RECV`, `CONN_UP`, `CONN_FAIL`, and `PROT_ERR` payloads from all connections.
  - Per-connection inbound queues (`iec_<process_id><connection_id>`) accepting `SEND_ASDU` (and `SEND_STOPDT` / `SEND_STARTDT`) commands.
  - Deterministic `connection_id` generation from IPv4 (exact 32-bit integer) or IPv6 (folded `boost::hash_range`).
- **APCI frame parsing & generation** for:
  - **U-frames**: sends `STARTDT-act` on connect, handles `STARTDT-con`, `TESTFR-act` (replies with `TESTFR-con`), and `TESTFR-con`.
  - **S-frames**: tracks `k` / `w` window parameters and sends S-frame acknowledgements when `w` unacknowledged I-frames are reached or when `t2` expires.
  - **I-frames**: parses APCI control fields, checks sequence numbers (`ssn`, `rsn`, `updt_s`, `updt_r`), forwards received ASDUs to the outbound message queue, and crafts/sends outbound I-frames from `SEND_ASDU` queue messages.
- **IEC 104 timers** using `boost::asio::steady_timer` (configurable per RTU):
  - `t1` (default `15`s): acknowledgement/response timeout — closes socket and resets connection state on expiry.
  - `t2` (default `10`s): delayed acknowledgement timeout — sends an S-frame.
  - `t3` (default `20`s): idle connection test timeout — sends `TESTFR-act` and starts `t1`.
- **ASDU parsing & General Interrogation** (`src/asdu.cpp`):
  - Decodes ASDU headers (`type_id`, `vsq`, `sq`, `count`, `cot`, `orig`, `coa`) and information objects for `M_SP_NA_1` (1), `M_SP_TB_1` (30), `M_ME_NC_1` (13), and `M_ME_TF_1` (36) including `CP56Time2a` timestamps.
  - Crafts `C_IC_NA_1` General Interrogation ASDUs (`craft_gi_asdu`) and tracks `GI_SENT` → `GI_ACKED` → `GI_TERM` states with timeouts.
- **Crow HTTP & WebSocket Backend + Web Monitor** (`src/server.cpp`, `web/index.html`):
  - Serves `web/index.html` at `/` and RTU metadata/status at `GET /api/rtus`.
  - Streams binary `MessageWebSocket` packets over `/ws` on port `5000`.

## Dependencies

- **CMake** >= 3.20
- **C++23 compiler** (GCC or Clang)
- **Boost** (`boost::asio`, `boost::lockfree`, `boost::interprocess`, `boost::container_hash`, `boost::system`)
- **Crow** (`Crow::Crow`) — HTTP and WebSocket framework for `server`
- **toml++ (`tomlplusplus` v3.5.2)** — fetched automatically by CMake via `FetchContent`
- **Threads** & **`rt`** (linked automatically on Linux / non-Apple UNIX for message queues)

## Build

```bash
cmake -B build
cmake --build build
```

This builds two targets:

- `build/iec104` — the IEC 104 client engine.
- `build/server` — the Crow HTTP/WebSocket backend server (launches `./iec104` automatically).

## Configuration

RTUs are configured in TOML (see [default.toml](default.toml)):

```toml
[[rtu]]
ip_addr = "127.0.0.1" # Change to the Test Harness machine's IP if running remotely
port = 2404
common_address = 3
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

Defaults in `src/manage-configuration.cpp` match the values above (with `common_address` defaulting to `1` if omitted). Multiple `[[rtu]]` tables can be added to connect to several RTUs concurrently.

## Usage

### Full Stack (Server + Engine + Web UI)

Run `server` from the `build/` directory so it can locate `./iec104` and `../web/index.html`:

```bash
cd build
./server ../default.toml
```

Then open [http://localhost:5000](http://localhost:5000) in a browser to monitor RTU status, trigger General Interrogation (`Send GI`), send custom hex ASDUs, and view decoded ASDU logs.

If `config_file` is omitted, `server` defaults to `default.toml` in the current working directory.

### Standalone Engine

You can also run `iec104` directly:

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
│   ├── server/
│   │   └── message_struct_server.hpp   # Binary WebSocket protocol structs (MessageWebSocket)
│   └── shared/
│       ├── asdu.hpp                    # ASDU / info object structs and parser/crafter declarations
│       ├── definitions.hpp             # Shared queue constants and IEC 104 APCI / TypeID / COT constants
│       ├── handler_message.hpp         # Parsed ASDU handler message struct (HandlerMessageData)
│       ├── manage-configuration.hpp    # TOML config structs and loader declaration
│       ├── managed_states.hpp          # General Interrogation state enum (GI_STATES)
│       └── message_structs.hpp         # IPC MessageType / MessageQueueData and helper declarations
├── src/
│   ├── asdu.cpp                        # ASDU parser and GI ASDU crafter
│   ├── main.cpp                        # Engine CLI entry point, MQ setup, per-RTU worker threads
│   ├── manage-configuration.cpp        # TOML config loader using toml++
│   ├── message_structs.cpp             # Timestamp and connection ID helper implementations
│   └── server.cpp                      # Crow HTTP/WebSocket backend, IPC consumer, and GI handler
└── web/
    └── index.html                      # Single-page WebSocket monitor UI
```

## Status & Planned Work

This project is an active prototype. Completed and planned items:

- [x] TOML configuration loading with `toml++` (`default.toml`).
- [x] Make `k`, `w`, `common_address`, and timer values (`t1`, `t2`, `t3`) configurable per RTU.
- [x] Multi-RTU threaded execution with Boost.Interprocess message queues.
- [x] Crow HTTP & WebSocket backend in `src/server.cpp` (`/` , `/api/rtus`, `/ws`).
- [x] Web monitor frontend in `web/index.html` with live status, GI trigger, custom hex ASDU sender, and log viewer.
- [x] General Interrogation command helper (`craft_gi_asdu`) and GI state machine (`GI_SENT` → `GI_ACKED` → `GI_TERM`).
- [x] `HandlerMessageData` and `MessageWebSocket` binary schemas for handler and frontend messaging.
- [x] ASDU parsing for `M_SP_NA_1`, `M_SP_TB_1`, `M_ME_NC_1`, and `M_ME_TF_1`.
- [ ] Expand ASDU decoding to additional IEC 104 TypeIDs (e.g. `M_DP_NA_1`, `M_ME_NA_1`, `M_ME_NB_1`, control commands).
- [ ] Add graceful `STOPDT` handling, automatic reconnection logic, and clean message queue teardown on exit.
- [ ] Use `[client]` config table in frame/connection handling.

## License

Licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [LICENSE.txt](LICENSE.txt) for details.
