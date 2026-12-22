# iec104

A lightweight, work-in-progress **IEC 60870-5-104 (IEC 104)** TCP client written in C++23 using Boost.Asio.

It currently handles the TCP connection, asynchronous frame I/O, APCI framing (`I`, `S`, and `U` frames), sequence number tracking, and IEC 104 link timers (`t1`, `t2`, `t3`), printing received ASDU payloads as hex to stdout.

## Features

- **Async TCP transport** via `boost::asio` with a lock-free SPSC receive ring buffer (`boost::lockfree::spsc_queue`, 4096 bytes) and queued async writes.
- **APCI frame parsing & generation** for:
  - **U-frames**: sends `STARTDT-act` on connect, handles `STARTDT-con`, `TESTFR-act` (replies with `TESTFR-con`), and `TESTFR-con`.
  - **S-frames**: tracks `k` (12) / `w` (8) window parameters and sends S-frame acknowledgements when `w` unacknowledged I-frames are reached or when `t2` expires.
  - **I-frames**: parses APCI control fields, checks send/receive sequence numbers (`ssn`, `rsn`, `updt_s`, `updt_r`), and dumps raw ASDU bytes in hex.
- **IEC 104 timers** using `boost::asio::steady_timer`:
  - `t1` (15s): acknowledgement/response timeout — closes socket and resets connection state on expiry.
  - `t2` (10s): delayed acknowledgement timeout — sends an S-frame.
  - `t3` (20s): idle connection test timeout — sends `TESTFR-act` and starts `t1`.

## Dependencies

- **CMake** >= 3.20
- **C++23 compiler** (GCC or Clang)
- **Boost** (`boost::asio`, `boost::lockfree`, `boost::system`)
- **FTXUI v7.0.3** — fetched automatically by CMake via `FetchContent` (expected to handle UI using this but this is something I will do later)
- **Glaze** *(not yet enabled in the build)* — will use to load configs when i get to it later `src/manage-configuration.cpp`

## Build

```bash
cmake -B build
cmake --build build
```

## Usage

```bash
./build/iec104 [host] [port]
```

If omitted, `host` defaults to `127.0.0.1` and `port` defaults to `2404`.

Example:

```bash
./build/iec104 192.168.1.10 2404
```

## Project Structure

```text
.
├── CMakeLists.txt
├── LICENSE.txt
├── iec104class.cpp              # Unused stub
├── include/
│   ├── connection.hpp           # Connection state machine, async I/O, timers, APCI parser
│   ├── manage-configuration.hpp # Config structs (in progress)
│   └── packet-proc.hpp          # APCI structs and constant U-frame byte definitions
└── src/
    ├── main.cpp                 # CLI entry point and event loop
    └── manage-configuration.cpp # JSON config loader using Glaze (not yet linked in CMake)
```

## Status & Planned Work

This project is an early prototype. A few things are still in progress or stubbed out:

- [ ] Full ASDU decoding (currently dumps raw hex bytes).
- [ ] Integrate `src/manage-configuration.cpp` (JSON config loading & Glaze dependency) into `CMakeLists.txt`.
- [ ] Build terminal UI with the already-linked FTXUI dependency.
- [ ] Add graceful `STOPDT` handling and automatic reconnection logic.
- [ ] Make `k`, `w`, and timer values (`t1`, `t2`, `t3`) configurable via CLI or config file.
- [ ] Clean up unused stub (`iec104class.cpp`).

## License

Licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [LICENSE.txt](LICENSE.txt) for details.
