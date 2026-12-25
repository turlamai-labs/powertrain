# Powertrain

Open source automotive SoC base software stack in C: execution management, service-oriented communication (SOME/IP and service discovery), inter-process communication, persistency, logging, diagnostics, cybersecurity (crypto, key management, secure boot, SecOC) and software update (OTA). Organized in the functional clusters and naming of the Adaptive Platform so that it can replace a commercial AP middleware module by module, without depending on an AUTOSAR tool chain. It is the companion of `chassis`, the Classic-Pattern stack for the MCUs of the same ECU.

**Status: stage 1 with most of stages 2 to 4 in place (host tests on macOS and Linux; nothing ported to a target yet).** Nothing in here is production ready yet. See `docs/roadmap.md`.

Licensed under the Apache License, Version 2.0; see `LICENSE`. You may use, modify and distribute this software under the terms of that licence. It is provided without warranty of any kind.

## Layout

| Path | Content |
| --- | --- |
| `include/` | Public header of every module (`<Module>.h`, `<Module>_Types.h`) |
| `src/core/` | Core: the error codes shared by every module |
| `src/osal/` | `Osal` interface and its ports (`posix` now, `freertos` to come) |
| `src/exec/` | `Exec`: machine state and function group states |
| `src/com/`, `src/service/`, `src/security/`, `src/update/`, `src/cloud/` | Communication, services (incl. SOVD and remote diagnostic sessions), cybersecurity, update (incl. the OTA client), backend connectivity (to come) |
| `ports/` | Host and target ports (`ports/host/Bridge_Udp.c`, the UDP link to the MCU; `ports/host/Dds_Udp.c`, the UDP transport of the DDS binding) |
| `test/` | Host unit tests; `test/config` is sample output of `machining` |
| `tools/` | `check-headers.rkt`, the comment standard checker |
| `docs/` | Coding standard, architecture, requirements, roadmap, agent rules |

## Architecture

```
 Application (per project; service proxies and skeletons are generated)
 ───────────────────────────────────────────────────────────────
 Ucm (OTA)  Crypto  SecOC  KeyM  SecBoot  Iam  IdsM
 E2E  Sched  ExecDet  TimeSync  Dm  Phm  Persistency  Log
 Sm  SomeIp  SomeIpSd  Ipc  Dds  Gw  Net  Bridge
 Exec  Sched  Core  Crc  Osal
 ───────────────────────────────────────────────────────────────
 Linux / QNX (POSIX), FreeRTOS on AM261x; lwIP as a source dependency
```

Dependencies point downwards only. `machining` (Racket, to come) reads one textual configuration with the service interfaces and the process list, and generates `<Module>_Cfg.h`, `<Module>_Cfg.c` and the proxy and skeleton code of every service.

## Build and test

Requirements: CMake 3.20 or later, a C99 compiler with pthreads, Racket (only for the comment checker).

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
racket tools/check-headers.rkt .
```

## Related repositories

- `chassis` (open source, C): the base software stack of the MCUs (CAN, LIN, Ethernet, diagnostics, NvM, bootloader). The two stacks share the cybersecurity and update design; see `docs/architecture.md`.
- `casting` (open source, Racket): the configuration tool of `chassis`; `machining` will be its counterpart for this stack.
