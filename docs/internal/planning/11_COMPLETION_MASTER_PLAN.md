# 11 — Project Completion Master Plan (`v0.3.3` → `v0.5.x` Cumulative S1 + Option 1)

> [!IMPORTANT]
> **Master Overseer Governing Plan (Created `2026-12-27`).**
> This document is the authoritative, high-level roadmap and governance plan for completing **`esp-idf-cpp`** from its current **`v0.3.3`** shipped baseline (`13` link-complete components) through the full **Cumulative S1 (`esp32`, `esp32s2`, `esp32s3`) + Layer-C Option 1 (`ADR-008`, `ADR-009`, `ADR-010`) + optional Layer-2 `idf_cpp::async` (`ADR-003`)** target (`v0.5.x` per [`docs/ROADMAP.md`](../../ROADMAP.md)).
>
> **Operating Model — Overseer vs. Fresh Execution Conversations:**
> - **Master Overseer Conversation** *(this overseeing session)* owns this plan, phase-level sequencing, drafting/updating phase execution plans (`12_PHASE_3_EXECUTION_PLAN.md`, `13_PHASE_4_5_PLAN.md`, `14_PHASE_6_IMPL_PLAN.md`), auditing phase-exit handoff packets, approving ADR amendments, coordinating branch promotions (`wip/mode-b-contracts` → `main`), and authorizing public `v0.4.x`/`v0.5.x` releases.
> - **Fresh Execution Conversations** execute **one bounded phase or implementation wave** each in clean, unpolluted context, strictly following [`AGENTS.md`](../../../AGENTS.md), [`DELEGATION_STRATEGY_AND_GUIDELINES.md`](../DELEGATION_STRATEGY_AND_GUIDELINES.md) (`2026-12-27`), and that phase's self-contained execution plan, returning a standardized **Phase-Exit Handoff Packet** to the Overseer.

---

## 1. Current Baseline (`v0.3.3` Ground Truth — `2026-12-27`)

### 1.1 Already Shipped & Verified on `main` (`f2ad92b`, tag `v0.3.3`)
- **13 link-complete, registry-packable components:** `idf_cpp` (umbrella) + `idf_cpp_core`, `idf_cpp_event`, `idf_cpp_timer`, `idf_cpp_sec`, `idf_cpp_tls`, `idf_cpp_partition`, `idf_cpp_http`, `idf_cpp_ota`, `idf_cpp_ip`, `idf_cpp_mdns`, `idf_cpp_nimble` (host lifecycle/GAP/mbuf/bonds), `idf_cpp_prov` (Middle Way 1 + self-contained `"prov-ctrl"`).
- **Verification & Footprint:** `15` mirrored Unity suites (`272 Tests, 0 Failures`) **`HIL-verified [S0]`** (`esp32`), **`QEMU-verified`** (`esp32` + partial `esp32s3`), **`Compile-verified [S1]`** (`esp32s2`, `esp32s3`, `-std=gnu++26 -Wall -Wextra -Werror`); `~87.4 KiB` Flash / `+201 B` IRAM combined; `2` runnable registry examples (`examples/core_timer_events`, `examples/ota_mdns_check`); `.github/workflows/ci.yml` passing.
- **Cross-Domain Seams & Polyfills Already Shipped:**
  - **Locked Seams:** **Seam #2** (`idf_cpp::event`, zero `rtos` dependency), **Seam #3 Micro-Slice** (`idf_cpp::net::IpAddress` in `idf_cpp_ip`), **Seam #4 Micro-Slice** (`idf_cpp::storage::Partition` in `idf_cpp_partition`), **Seam #5** (`idf_cpp::sec` + `idf_cpp::tls`).
  - **Shipped Polyfills (`1` of `7`):** **Polyfill #6** (`idf_cpp::sec::Signer` / `MacEngine`).

### 1.2 Pre-Existing Phase 2 Assets Already in Repo
- **Preserved on `main`:** WS 2.0 tooling (`tools/phase2/{prepare_phase2_inputs.py,verify_phase2_gates.py}`, `tools/lint_charter.py --compile-commands`), all `20` segregated input manifests (`docs/internal/phase2/inputs/*.json`), `5` completed Leg-1 test ledgers (`C01_rem`, `C02A`, `C02B`, `C03`, `C04` in `docs/internal/phase2/ledgers/`), and `3` completed Wave 2A Neon arbitrations (`C01_rem`, `C02A`, `C02B` in `docs/internal/phase2/audits/`).
- **Parked on Branch `wip/phase2-wave2a-contracts` (commit `8f02d80`):** `27` header-only draft files covering `idf_cpp_sys`, `idf_cpp_efuse`, `idf_cpp_console` (with `CMakeLists.txt`, headers, `docs/api/{sys,efuse,console}.md`, `C01_rem_design_report.md`) and `6` partial `idf_cpp_rtos` headers (`config`, `ipc`, `queue`, `sync`, `task`, `time`).

### 1.3 Remaining Scope to Reach `v0.5.x` Completion
- **Remaining S1 + Layer-C Option 1 Surface:** `25` lower-stack components from Phase 2 (`27` planned minus `event` & `timer` already shipped) + upper-stack remainder (`C09_rem`, `C11`, `C12_rem`, `C13_rem`, `C14`–`C17B_rem`) + optional Layer-2 `idf_cpp_async`.
- **Remaining Open Seams (`4` of `6`):** **Seam #1** (`DMA/Cache`), **Seam #3 Full** (`Netif/Eth/Sockets`), **Seam #4 Full** (`NVS/VFS/FatFS/SPIFFS/SDMMC/Flash`), **Seam #6** (`PM/Sleep/Intr/Coex`).
- **Remaining Cross-Chip Polyfills (`6` of `7`):** `PinBundle` (#1), `SignalRoute` (#2), `ParallelTxStream` (#3), `AnalogOutput` (#4), `AsyncMemcpy` (#5), `RmtProtocolEncoder` (#7).
- **Explicitly Deferred Beyond `v0.5.x`:** RISC-V & newer targets (`S2`–`S4`: `esp32c2/c3/c5/c6/h2/h4/p4/s31`), target-exclusive peripherals (ETM, PARLIO HW, CAM/ISP/JPEG, MIPI_DSI, LP-Core, OpenThread/802.15.4, BLE Audio/ISO), and external third-party sensor/BSP/LVGL drivers (explicit non-goals).

---

## 2. Branching, Release & Governance Invariants

### 2.1 Dual-Branch & No-Stub-Release Architecture

```mermaid
flowchart LR
    M0["main (v0.3.3 — 13 shipped components)"] --> B0["Branch: wip/mode-b-contracts (untagged)"]
    B0 --> P2["Phase 2: Lower-Stack Contracts + Leg-1 Ledgers"]
    P2 --> P3["Phase 3: Upper-Stack Contracts + Leg-1 Ledgers"]
    P3 --> P4["Phase 4: Bounded /swarm Seam Freeze (Seams #1,#3,#4,#6)"]
    P4 --> P5["Phase 5: Out-of-Swarm Dual Global Audit (Blueprint Freeze)"]
    P5 --> P6D["Pre-Phase 6: Unified espp Discovery & Quarantined Digests"]
    P6D --> W6A["Wave 6A -> main (v0.4.0): Sys/RTOS/Mem/DMA/PM"]
    W6A --> W6B["Wave 6B -> main (v0.4.1): Storage & VFS"]
    W6B --> W6C["Wave 6C -> main (v0.4.2): GPIO/Analog/Buses"]
    W6C --> W6D["Wave 6D -> main (v0.5.0): Timers/PWM/RMT/Media"]
    W6D --> W6E["Wave 6E -> main (v0.5.1): Wi-Fi/Net/Protocols"]
    W6E --> W6F["Wave 6F -> main (v0.5.2): BT/BLE/Mesh Completion"]
    W6F --> W6G["Wave 6G -> main (v0.5.3): Optional idf_cpp_async + Closure"]
```

1. **`wip/mode-b-contracts` (Dedicated Contracts Branch — Phases 2–5):**
   - Created from `main` after Pre-Flight housekeeping, with `wip/phase2-wave2a-contracts` (`8f02d80`) rebased/cherry-picked onto it.
   - Holds all header-only `.hpp` contracts, `Contract-Verified [Mode B+]` Tier-B docs, Leg-1 ledgers, audit/arbiter reports, and seam freeze reports.
   - **Zero `v*` release tags, zero `idf_component.yml` on unimplemented stubs, zero merging of unimplemented stubs onto `main`.**
2. **`main` (Always 100% Link-Complete, Packable & Releasable):**
   - Only **implementation-complete, link-complete, 3-Leg test-verified components** merge to `main`, receive `idf_component.yml` manifests, join `components/idf_cpp/include/idf_cpp/idf_cpp.hpp`, and receive GPG-signed public `v0.4.x`/`v0.5.x` release tags + ESP Component Registry uploads.

### 2.2 Standing Rules Every Fresh Conversation Must Enforce
- **Delegation & Model Policy ([`DELEGATION_STRATEGY_AND_GUIDELINES.md`](../DELEGATION_STRATEGY_AND_GUIDELINES.md), `2026-12-27`):**
  - Default Coordinator: Option 1A **`Gemini 4 Neon (Medium)`** (or standalone `Neon (High)` for unattended runs).
  - Workhorse workers (`systems-engineer`, `leg1-extractor`, `blind-completeness`, Tier-2 `leg2-architect`/implementer, standard `leg3-mirror-author`, `espp` D3 digests): **`"Gemini Helium (High)"`** *(never `'flash'`, which still aliases legacy Hydrogen)*.
  - Shallow discovery / mechanical sweeps (`espp` D1, simple diffs): **`"Gemini Helium (Medium)"`** / **`(Low)`**.
  - Selective High-ROI Tier-1 architecture / complex `.cpp` state machines / 1-step escalation: **`'pro'`** (`gemini-helium-tiered-xhigh`) or **`"Gemini Helium (XHigh)"`**.
  - Tier-1 Red-Team Audits, Arbiters, Phase 5 Global Audits, Leg-4 Parity Audits: **`"Gemini Neon (High)"`** *(authorized explicitly in every launch prompt; UI flip + `'inherit'` fallback)*. Bounded Tier-2 reviews & `espp` D2 ratification: **`'inherit'`** (`Neon (Medium)`).
  - Never create `.agents/agents/*.md` files (`define_subagent` runtime only); never use `/swarm` for blind roles.
- **Affiliation Disclaimer (`AGENTS.md` §2):** Every new component `README.md` created during Phase 6 **MUST** carry the identical one-line disclaimer at line 1 (above the `#` title):
  ```markdown
  > *Disclaimer: This project, its author(s), and its published components are independent and have no official affiliation with or endorsement by Espressif Systems.*
  ```
- **3-Tier Verification Honesty (`ADR-008`):** Strictly label every component/test as `HIL-verified [S0]`, `QEMU-verified`, `Compile-verified [S1]`, or `Contract-Verified [Mode B+]`.
- **Host RAM & Hardware Discipline (`ADR-013`, `AGENTS.md` §6):** 7.7 GB RAM host → `Path A` shared single `clangd.exe`, cap active parallel subagents at `<= 3–4`; verify `<serial-port>` exclusivity before any physical `esp32` HIL run.
- **Signed Commits Only (`AGENTS.md` §6):** Every commit and release tag is GPG-signed; never use `--no-gpg-sign` and never amend/rebase commits pushed to `origin`.
- **Charter & Binary Hygiene (`ADR-003`):** `-std=gnu++26 -fno-exceptions -fno-rtti`, `0` `<iostream>` / default `<format>` / `.value()` / C99 VLAs, `0` `_ZTV` or Flash relocations in IRAM (`lint_charter.py --profile repo --check-elf`), strict `FreeRTOS.h // IWYU pragma: keep` ordering, and strict `espp` quarantine (zero `espp` usage during Phases 2–5; neutral fact digests only in Phase 6).

---

## 3. Phase-by-Phase Execution Roadmap

### Stage 0 — Pre-Flight Housekeeping *(Master Overseer + User, on `main`)*
- **Objective:** Lock clean governance baseline on `main` and initialize `wip/mode-b-contracts`.
- **Actions:**
  1. User reviews and approves GPG-signed commit on `main` for pending governance/doc updates (`AGENTS.md`, `README.md`, 13× `components/idf_cpp*/README.md`, `docs/ROADMAP.md`, `docs/internal/DELEGATION_STRATEGY_AND_GUIDELINES.md`, `docs/internal/planning/09_PHASE_2_EXECUTION_PLAN.md`, and this `11_COMPLETION_MASTER_PLAN.md`).
  2. Cut branch `wip/mode-b-contracts` from `main` and cherry-pick `8f02d80` (`wip/phase2-wave2a-contracts`), verifying `tools/phase2/prepare_phase2_inputs.py` and `verify_phase2_gates.py` align with the `docs/internal/phase2/` path layout and skip already-shipped `idf_cpp_event`/`idf_cpp_timer` cleanly.
- **Exit Gate:** `main` clean and CI-green (`v0.3.3`); `wip/mode-b-contracts` created and ready for Phase 2 fresh session.

---

### Phase 2 — Lower-Stack Mode B+ Contracts, Tier-B Guides & Leg-1 Ledgers
- **Branch / Tag:** `wip/mode-b-contracts` (**untagged** — no `v*` release).
- **Execution Plan:** [`docs/internal/planning/09_PHASE_2_EXECUTION_PLAN.md`](09_PHASE_2_EXECUTION_PLAN.md) *(already updated `2026-12-27` with `Gemini Helium`/`Neon (High)` designations, dedicated branch policy, and `espp` deferred to pre-Phase 6)*.
- **Fresh Conversations:** Recommended **2 bounded sessions** (or 1 Option 1A `/goal` session if context stays compact):
  - **Session 2-I (Tier-1 Lower Stack — Waves 2A + 2B):** Reconcile parked `C01_rem` (`sys`, `efuse`, `console`), complete `C02A`/`C02B` (`rtos` + `esp_pthread.h`; skip shipped `event`/`timer`), and execute `C03` (`mem`, `dma` + Polyfill #5 `AsyncMemcpy`) + `C04` (`pm` + Polyfill #2 `SignalRoute`, `ulp`, `diag`). *(Note: `C01_rem`–`C04` Leg-1 ledgers and `C01_rem`/`C02A`/`C02B` Neon arbitrations already exist on disk.)*
  - **Session 2-II (Tier-2 Peripherals & Media — Waves 2C + 2D + WS 2.5):** Execute `C05` (`gpio` + Polyfill #1 `PinBundle`, `analog` + Polyfill #4 `AnalogOutput`, `sens`), `C06` (`uart`, `i2c`, `spi`, `twai`, `usb_serial`), `C07` (`gptimer`, `pwm`, `pcnt`, `rmt` + Polyfill #7 `ProtocolEncoder`), `C08` (`parlio` + Polyfill #3 `ParallelTxStream`, `i2s`, `lcd`), `C18` (`test` + legacy `driver/*` deprecation ledger), and `WS 2.5` master synthesis.
- **Exit Gates:** All 7 gates of `tools/phase2/verify_phase2_gates.py --wave all` (`esp32`, `esp32s2`, `esp32s3` strict GCC `-Werror`, Charter lint repo+consumer, `esp-clangd` IWYU, `strip_hpp_bodies.py`, Phase 1/Stage 1B `main` non-regression), `0` open `BLOCKER`/`MAJOR` findings, `docs/internal/phase2/00_PHASE_2_MASTER_SUMMARY_AND_SEAM_INPUTS.md`, GPG-signed commit on `wip/mode-b-contracts`.

---

### Phase 3 — Upper-Stack Mode B+ Contracts, Tier-B Guides & Leg-1 Ledgers
- **Branch / Tag:** `wip/mode-b-contracts` (**untagged** — no `v*` release).
- **Pre-Launch Action (Master Overseer):** Author `docs/internal/planning/12_PHASE_3_EXECUTION_PLAN.md` immediately after Phase 2 exit review, subtracting all Stage 1A/1B already-shipped surfaces (`sec`, `tls`, `partition`, `http`, `ota`, `ip`, `mdns`, `nimble` host/GAP/bonds, `prov`) from `idf_v61_header_manifest.json` and `layer_c_decisions.json`.
- **Fresh Conversations:** Recommended **2 bounded sessions**:
  - **Session 3-I (Storage, Wi-Fi, Networking & Protocols — Waves 3A + 3B):**
    - `C09_rem` (Tier 1): `idf_cpp_nvs`, `idf_cpp_vfs`, `idf_cpp_fatfs` (`esp_vfs_fat.h`), `idf_cpp_spiffs`, `idf_cpp_sdmmc`, `idf_cpp_flash` (SPI flash / blockdev / wear levelling) — composing with shipped `idf_cpp_partition` (Seam #4).
    - `C11` (Tier 1): `idf_cpp_wifi` (STA/AP, Mesh, ESP-NOW, NAN/DPP/SmartConfig).
    - `C12_rem` (Tier 1): `idf_cpp_net` (`esp_netif`, `esp_eth`, LwIP RAII sockets / `SockAddr` / `netdb` / `TcpipCoreLock`, `esp_sntp`, `ping_sock`) — re-exporting shipped `idf_cpp_ip` (Seam #3).
    - `C13_rem` (Tier 2): `idf_cpp_mqtt` (`espressif/mqtt v1.1.0` direct C wrap), `idf_cpp_modbus` (`espressif/esp-modbus v2.1.4`), `idf_cpp_local_ctrl`.
  - **Session 3-II (Bluetooth Stack Completion — Wave 3C + WS 3.5):**
    - `C14`–`C17B_rem` (Tier 1/2): `idf_cpp_bt_common`, `idf_cpp_bt_classic` (Classic BT/HID, S0-gated), `idf_cpp_bluedroid` (Bluedroid BLE), `idf_cpp_ble_mesh` (ESP-BLE-Mesh v1.0/v1.1), and deferred `idf_cpp_nimble` GATT server/client builders (extending shipped `idf_cpp_nimble` without breaking existing `0.3.x` APIs).
    - `WS 3.5`: `docs/internal/phase3/00_PHASE_3_MASTER_SUMMARY_AND_SEAM_INPUTS.md`.
- **Exit Gates:** `tools/phase3/verify_phase3_gates.py --wave all` (exact 7-gate parity with Phase 2), 100% accounting of remaining S1 + approved Layer-C Option 1 headers & active `TEST_CASE`s, `0` open `BLOCKER`/`MAJOR` findings, GPG-signed commit on `wip/mode-b-contracts`.

---

### Phase 4 — Bounded Seam-Only `/swarm` Council (`ADR-005`)
- **Branch / Tag:** `wip/mode-b-contracts` (**untagged**).
- **Pre-Launch Action (Master Overseer):** Author `docs/internal/planning/13_PHASE_4_AND_5_EXECUTION_PLAN.md` consolidating seam collision inputs from `00_PHASE_2_MASTER_SUMMARY_AND_SEAM_INPUTS.md` and `00_PHASE_3_MASTER_SUMMARY_AND_SEAM_INPUTS.md`.
- **Fresh Conversation (1 dedicated `/swarm` session):**
  - Strictly bounded Option 4A Council (`4` domain leads + `1` seam editor; verify live swarm models via `swarm(action="models")` before launch).
  - Locks the **4 open cross-domain seams** and verifies zero breaking drift against already-shipped **Seam #2** (`idf_cpp_event`), **Seam #5** (`idf_cpp_sec`/`idf_cpp_tls`), and micro-slices (`idf_cpp_ip`, `idf_cpp_partition`):
    1. **Seam #1 (`DMA / Cache / Buffer Alignment`):** `idf_cpp_mem`/`idf_cpp_dma` ↔ `spi`, `i2s`, `lcd`, `adc`, `parlio`, `sdmmc`.
    2. **Seam #3 Full (`Netif / Transport / Sockets`):** `idf_cpp_ip` → `idf_cpp_net` ↔ `wifi`, `eth`, `http`, `mqtt`, `mdns`.
    3. **Seam #4 Full (`Storage / VFS / BlockDev`):** `idf_cpp_partition` → `nvs`, `vfs`, `fatfs`, `spiffs`, `sdmmc`, `wl`, `ota`.
    4. **Seam #6 (`PM / Sleep / Intr / Coex`):** `idf_cpp_pm` ↔ `gpio`, `uart`, `i2c`, `spi`, `wifi`, `bt`, `ulp`.
- **Exit Gates:** All 6 seam headers locked, acyclic `REQUIRES` DAG verified across all components, full S0+S1 GCC `-Werror` + `lint_charter.py` + `esp-clangd` IWYU pass across the entire `C01`–`C18` header corpus, `docs/internal/phase4/00_PHASE_4_SEAM_FREEZE_REPORT.md`, GPG-signed commit on `wip/mode-b-contracts`.

---

### Phase 5 — Out-of-Swarm Dual Global Audit (`ADR-005`)
- **Branch / Tag:** `wip/mode-b-contracts` (**untagged** — **Blueprint Freeze**).
- **Fresh Conversation (1 clean-room session, strictly outside Phase 4 `/swarm`):**
  - Spawns **2 independent zero-context `"Gemini Neon (High)"` Global Auditors** (reading raw ESP-IDF headers & `soc_caps.h` before Phase 2–4 artifacts):
    - **Global Auditor A (Safety & Runtime Invariants):** Cross-domain ISR/IRAM/Flash-vtable safety, Anti-COMDAT rules, DMA lifetime pinning, `ParentAnchor`/`ChildHandle` teardown ordering, `-fno-exceptions -fno-rtti` compliance, and Flash/IRAM footprint risks.
    - **Global Auditor B (Surface & Architecture Integrity):** 100% S1 + Layer-C Option 1 header accounting, 7 cross-chip polyfill consistency, `IDF_CPP_EXPORT` module-readiness, Tier-A/Tier-B doc completeness, and non-regression against shipped `v0.3.3` APIs.
  - Any disagreement between Auditors and Seam Freeze is resolved via a fresh clean-room `"Gemini Neon (High)"` Arbiter.
- **Exit Gates:** `0` unresolved `BLOCKER`/`MAJOR` findings, full 3-chip syntax/lint/IWYU/`strip_hpp_bodies.py` green across the complete S1 corpus, `docs/internal/phase5/00_PHASE_5_GLOBAL_AUDIT_SIGN_OFF.md`, GPG-signed Blueprint Freeze commit on `wip/mode-b-contracts`.

---

### Pre-Phase 6 Gate — Unified `espp` Discovery & Quarantined Lessons Digests
- **Branch / Tag:** `wip/mode-b-contracts` (**untagged**; outputs under `docs/internal/phase6/espp_discovery/`).
- **Fresh Conversation (1 lightweight session):** Executes the deferred hook specified in [`09_PHASE_2_EXECUTION_PLAN.md`](09_PHASE_2_EXECUTION_PLAN.md) (`WS 2.5`) across **all** Phase 2 + Phase 3 components entering Phase 6 implementation in a single unified pass:
  1. **Step D1 (`"Gemini Helium (Medium)"`):** Pin `esp-cpp/espp` to one commit/tag, confirm MIT license, skim READMEs/headers/manifests/Kconfig/CI across all remaining components → `01_DISCOVERY_MATRIX.md`.
  2. **Step D2 (fresh clean-room `'inherit'` `Neon (Medium)`, escalating to `"Gemini Neon (High)"` only on ADR ambiguity):** Matrix-only ratification (default `SKIP`) → `00_DISCOVERY_DECISION.md` (`FINAL`).
  3. **Step D3 (`"Gemini Helium (High)"`, 1-step escalation to `'pro'`/`"Gemini Helium (XHigh)"`):** Emit ≤1-page neutral ESP-IDF/hardware fact sheets (`digests/<component>_lessons.md`, zero `espp` code/identifiers/API shapes; provenance isolated in `digests/<component>_provenance.md`), spot-checked by a fresh reviewer before release.
- **Quarantine Rule:** Digests go **only** as an unverified Shard Delta to Phase 6 `.cpp` implementers and as a post-checklist omission cross-check to Leg-4 Parity Auditors. Leg 1 and Leg 3 remain strictly blind to `espp`, and zero `espp` code is ever copied.

---

### Phase 6 — Vertical Implementation Waves, 3-Leg Mirrored Tests & Public Releases (`v0.4.x` → `v0.5.x`)
- **Pre-Launch Action (Master Overseer):** Author `docs/internal/planning/14_PHASE_6_IMPLEMENTATION_PLAN.md` locking exact wave order, Flash/IRAM budgets per wave, and HIL test plans.
- **Branch / Tag:** Each wave cherry-picks/promotes its locked headers from `wip/mode-b-contracts` onto a wave branch (or directly onto **`main`** via verified PR/commit), completes full vertical implementation, and tags a **public GPG-signed `v0.4.x`/`v0.5.x` release** + ESP Component Registry publish **only after all wave gates pass**.
- **Mandatory Per-Wave Vertical Definition of Done (Every Component Promoted to `main`):**
  1. Out-of-line `src/*.cpp` implementation + finalized `CMakeLists.txt` + `idf_component.yml` + component `README.md` (with mandatory line-1 affiliation disclaimer).
  2. Tier-B `docs/api/<domain>.md` updated from `Contract-Verified [Mode B+]` to actual verification labels (`HIL-verified [S0]`, `QEMU-verified`, `Compile-verified [S1]`).
  3. Stripped-header **Leg-3 independent mirrored Unity tests** (`main/test_<domain>_mirrored.cpp`) covering 100% of Leg-1 active S0+S1 `TEST_CASE`s (plus `static_assert(!requires{...})` negative compile-time proofs).
  4. Fresh **`"Gemini Neon (High)"` Leg-4 Parity Audit** (`0` open `BLOCKER`/`MAJOR`).
  5. Full gate pass: `esp32`/`esp32s2`/`esp32s3` strict GCC `-Werror`, `lint_charter.py --profile repo --check-elf` (`0` `_ZTV`/Flash-reloc in IRAM) & `--profile consumer`, `esp-clangd` IWYU, `compote` component pack on all shipped components, `idf.py size-components` Flash/IRAM delta log, QEMU (`esp32` + `esp32s3` where emulated), and **S0 physical `esp32` HIL run** (`<serial-port>` exclusive).
  6. Umbrella `components/idf_cpp/` + `CHANGELOG.md` + `README.md` + `docs/ROADMAP.md` updated and GPG-signed commit + release tag cut.

#### Recommended Release Wave Schedule *(Re-orderable by Overseer After Phase 4 Seam Freeze)*

> Because Phase 4 locks all 6 cross-domain seams before Phase 6 starts, waves below can be re-sequenced (for example, promoting `idf_cpp_nvs` or `idf_cpp_wifi` earlier if `motivating-firmware-project` needs them first) without causing cascading rework.

| Wave | Fresh Session(s) | Target Release | Promoted Components (`.cpp` + Mirrored Tests + Registry) | Key Polyfills / Seams Realized |
| :--- | :---: | :---: | :--- | :--- |
| **Wave 6A** | 1–2 sessions | **`v0.4.0`** | `idf_cpp_sys`, `idf_cpp_efuse`, `idf_cpp_console`, `idf_cpp_rtos`, `idf_cpp_mem`, `idf_cpp_dma`, `idf_cpp_pm`, `idf_cpp_ulp`, `idf_cpp_diag`, `idf_cpp_test` | Seam #1 (`DMA/Cache`), Seam #6 (`PM/Intr`), Polyfill #2 (`SignalRoute`), Polyfill #5 (`AsyncMemcpy`) |
| **Wave 6B** | 1 session | **`v0.4.1`** | `idf_cpp_nvs`, `idf_cpp_vfs`, `idf_cpp_fatfs`, `idf_cpp_spiffs`, `idf_cpp_sdmmc`, `idf_cpp_flash` | Seam #4 Full (`Storage/VFS`, extending `idf_cpp_partition`) |
| **Wave 6C** | 1 session | **`v0.4.2`** | `idf_cpp_gpio`, `idf_cpp_analog`, `idf_cpp_sens`, `idf_cpp_uart`, `idf_cpp_i2c`, `idf_cpp_spi`, `idf_cpp_twai`, `idf_cpp_usb_serial` | Polyfill #1 (`PinBundle`), Polyfill #4 (`AnalogOutput`) |
| **Wave 6D** | 1 session | **`v0.5.0`** | `idf_cpp_gptimer`, `idf_cpp_pwm` (`LEDC`/`MCPWM`), `idf_cpp_pcnt`, `idf_cpp_rmt`, `idf_cpp_parlio`, `idf_cpp_i2s`, `idf_cpp_lcd` | Polyfill #3 (`ParallelTxStream`), Polyfill #7 (`ProtocolEncoder`) |
| **Wave 6E** | 1–2 sessions | **`v0.5.1`** | `idf_cpp_wifi`, `idf_cpp_net` (`esp_netif`/`esp_eth`/LwIP sockets/`sntp`/`ping`), `idf_cpp_mqtt`, `idf_cpp_modbus`, `idf_cpp_local_ctrl` | Seam #3 Full (`Netif/Sockets`, re-exporting `idf_cpp_ip`) |
| **Wave 6F** | 1–2 sessions | **`v0.5.2`** | `idf_cpp_nimble` (GATT builders), `idf_cpp_bt_common`, `idf_cpp_bt_classic` (`S0`), `idf_cpp_bluedroid`, `idf_cpp_ble_mesh` | Complete S0/S1 BT/BLE/Mesh coverage |
| **Wave 6G** | 1 session | **`v0.5.3`** *(0.5.x Closure)* | Optional Layer-2 `idf_cpp_async` coroutine/sender facade (`ADR-003`), end-to-end integration examples, full-repo ELF/size/CI audit, retire `wip/mode-b-contracts` | Full `v0.5.x` Roadmap complete; `1.0` stabilization ready |

---

## 4. Overseer ↔ Fresh-Conversation Protocol

### 4.1 Fresh-Conversation Launch Brief Template (Issued by Master Overseer)
Every time the Overseer hands a phase or wave to a fresh conversation, provide a concise launch prompt containing:
1. **Explicit Target Branch & Commit Base:** Exact git branch (`wip/mode-b-contracts` for Phases 2–5 & Pre-Phase 6; `main` / wave branch for Phase 6) and expected `HEAD` SHA.
2. **Authoritative Plan Pointer:** Exact path to the phase execution plan (e.g., `docs/internal/planning/09_PHASE_2_EXECUTION_PLAN.md`) plus `AGENTS.md` and `docs/internal/DELEGATION_STRATEGY_AND_GUIDELINES.md`.
3. **Explicit Model Authorization Clause:** Explicitly authorize `"Gemini Helium (High)"`, `"Gemini Helium (Medium)"`, `"Gemini Helium (XHigh)"`, and `"Gemini Neon (High)"` in the prompt so `invoke_subagent` can use explicit named models directly without manual UI toggles.
4. **Scope Slice & Hard Stop Boundary:** Exact chunks/waves assigned to that session, what **not** to start, and whether a GPG-signed commit (and/or release tag — Phase 6 only!) is authorized at exit.
5. **Required Handoff Packet:** Instruct the session to end with the §4.2 structured summary so the Master Overseer can verify and update the §5 tracker.

### 4.2 Mandatory Phase-Exit Handoff Packet (Returned to Master Overseer)
Every completed fresh conversation must report:
1. **Git State:** Branch name, GPG-signed commit SHA(s), tag (Phase 6 only), and confirmation that `main` was untouched (for Phases 2–5) or stays 100% link-complete (for Phase 6).
2. **Accounting & Parity Summary:** Headers covered, components added/updated, Tier-B `docs/api/*.md` added/updated, Leg-1 `TEST_CASE`s ledgered or Leg-3 mirrored tests passed (`HIL [S0]` / `QEMU` / `Compile [S1]`).
3. **Automated Gate Results:** Exact pass/fail summary for GCC 3-chip syntax/build, `lint_charter.py` (`--profile repo` + `--profile consumer` + `--check-elf`), `esp-clangd` IWYU, `strip_hpp_bodies.py`, `compote` pack (Phase 6), and `idf.py size-components` Flash/IRAM delta (Phase 6).
4. **Audit & Escalation Status:** Links to all `audits/*.md` reports, confirming `0` open `BLOCKER`/`MAJOR` findings, plus any cross-domain seam collision inputs or ADR amendments requiring Overseer decision.
5. **Next-Step Readiness:** Explicit confirmation of whether the next phase/wave is unblocked.

---

## 5. Live Master Progress Tracker *(Maintained by Master Overseer)*

| Stage / Wave | Target Branch & Tag | Plan Document | Status | Session / Commit | Gate Verdict |
| :--- | :--- | :--- | :---: | :--- | :--- |
| **Phase 0 + Phase 1** | `main` (`v0.1.0`) | [`07`](07_PHASE_0_EXECUTION_PLAN.md), [`08`](08_PHASE_1_EXECUTION_PLAN.md) | **Done** | `d07064d` | `PASS` (`idf_cpp_core` shipped) |
| **Stage 1A + 1B Fast-Track** | `main` (`v0.2.0`–`v0.3.3`) | [`10_STAGE_1A_1B_FAST_TRACK_PLAN.md`](10_STAGE_1A_1B_FAST_TRACK_PLAN.md) | **Done** | `f2ad92b` (`v0.3.3`) | `PASS` (`13` components, `272/272` tests) |
| **Stage 0: Pre-Flight** | `main` → cut `wip/mode-b-contracts` | This doc §3 | **In Progress** | Uncommitted governance updates | Pending user commit approval |
| **Phase 2: Lower-Stack Contracts** | `wip/mode-b-contracts` *(untagged)* | [`09_PHASE_2_EXECUTION_PLAN.md`](09_PHASE_2_EXECUTION_PLAN.md) | **Ready Next** | Wave 2A partial parked (`8f02d80`) | Pending Sessions 2-I / 2-II |
| **Phase 3: Upper-Stack Contracts** | `wip/mode-b-contracts` *(untagged)* | `12_PHASE_3_EXECUTION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Phase 2 |
| **Phase 4: Seam `/swarm` Freeze** | `wip/mode-b-contracts` *(untagged)* | `13_PHASE_4_AND_5_EXECUTION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Phase 3 |
| **Phase 5: Dual Global Audit** | `wip/mode-b-contracts` *(untagged)* | `13_PHASE_4_AND_5_EXECUTION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Phase 4 |
| **Pre-Phase 6: `espp` Discovery** | `wip/mode-b-contracts` *(untagged)* | Hook in [`09`](09_PHASE_2_EXECUTION_PLAN.md) `WS 2.5` | **Pending** | — | Blocked on Phase 5 |
| **Wave 6A: Sys/RTOS/Mem/DMA/PM** | `main` (`v0.4.0`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Pre-Phase 6 |
| **Wave 6B: Storage & VFS** | `main` (`v0.4.1`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Wave 6A |
| **Wave 6C: GPIO/Analog/Buses** | `main` (`v0.4.2`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Wave 6A |
| **Wave 6D: Timers/PWM/RMT/Media** | `main` (`v0.5.0`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Wave 6A/6C |
| **Wave 6E: Wi-Fi/Net/Protocols** | `main` (`v0.5.1`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Wave 6A/6B |
| **Wave 6F: BT/BLE/Mesh Complete** | `main` (`v0.5.2`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Wave 6A/6B |
| **Wave 6G: `idf_cpp_async` & Closure** | `main` (`v0.5.3`) | `14_PHASE_6_IMPLEMENTATION_PLAN.md` *(TBD)* | **Pending** | — | Blocked on Waves 6A–6F |
