# BOOT HUB Resource Budget and Optimization Policy

This document defines implementation guardrails for ATS Mini ESP32-S3 hardware.
These are engineering constraints and measurement targets, not claims that the
current firmware already meets every target.

## Hardware profiles

- Target: ESP32-S3.
- Display: 320 x 170, RGB565-capable parallel 8-bit panel.
- Board profiles: OSPI and QSPI remain separate build targets.
- Flash build profile must be treated as 8 MiB until the build configuration
  and physical device are independently verified. Do not infer free capacity
  from an assumed 16 MiB flash chip.
- PSRAM availability and mode are profile-specific; internal RAM remains the
  constrained resource for DMA-capable buffers, task stacks and critical paths.

## Runtime rules

1. No heap allocation in the steady-state display render path.
2. Do not allocate a full-screen framebuffer by default. A 320 x 170 RGB565
   framebuffer costs 108,800 bytes; double buffering costs 217,600 bytes.
3. Prefer bounded stack/static scratch buffers and direct panel drawing.
   Any stack buffer must have a documented upper bound and fit the task stack.
4. Avoid repeated String/std::string construction, concatenation and
   std::to_string in high-frequency UI, encoder and timer paths.
5. Wi-Fi scan, connect, download, hashing and flash writes must run outside the
   UI input/render task. Report progress through bounded messages/events.
6. Reuse buffers for network and file I/O. Enforce maximum manifest, SSID,
   project metadata and download chunk sizes before allocation.
7. Keep optional features and fonts out of builds unless selected or required.
   Prefer compile-time feature flags for board-specific code.
8. Do not log credentials, signed payload secrets or raw key material.

## Measurement gates

For each hardware build, record:
- application and bootloader binary sizes;
- static RAM/DRAM and IRAM use;
- minimum free internal heap and largest free internal block;
- PSRAM free/peak use, when enabled;
- task stack high-water marks;
- cold boot duration and UI input-to-paint latency;
- display transfer time and Wi-Fi operation peak memory.

Initial acceptance gates:
- no unbounded allocations in UI/render/input loops;
- no full-screen framebuffer unless a measured feature requires it;
- no blocking network operation in the UI task;
- no unexplained regression in binary size, heap headroom or stack margin;
- both OSPI and QSPI profiles must be built and measured independently.

## Verification status

Host tests can validate logic and bounded-buffer behavior, but cannot prove
ESP-IDF linker placement, DMA-capable memory suitability, actual heap headroom,
panel timing, or board-level performance. Those require ESP-IDF builds and
hardware measurements on each supported ATS Mini profile.
