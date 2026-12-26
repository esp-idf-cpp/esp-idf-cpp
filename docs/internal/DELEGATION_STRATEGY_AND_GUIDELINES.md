# Multi-Agent Delegation Strategy & Guidelines (`esp-idf-cpp`)

> [!IMPORTANT]
> **Governing Orchestration Standard (Phases 0–6 & Fast-Track Stage 1A/1B — Updated `2026-12-27`).**
> Updated with sibling empirical **`Gemini Helium`** and explicit **`Model="Gemini Neon (High)"`** routing verification (`2026-12-20`) and cross-checked against live Antigravity documentation (`antigravity.google/docs/models.md`, `subagents.md`). **`Gemini Helium` supersedes `Gemini Hydrogen`** as the primary workhorse and default `Orchestrator` executor. This document establishes how any primary Coordinator (**Option 1A: `Gemini 4 Neon (Medium)` default spawning explicit `Model="Gemini Neon (High)"` Tier-1 audits**, standalone **`Gemini 4 Neon (High)`** when hands-off execution is preferred, or **`Orchestrator`** for direct implementation waves) decomposes work, selects Antigravity execution primitives and model tiers, isolates or preserves context, escalates unresolved decisions, and packages instructions across `${WORKSPACE_ROOT}`. It complements [`AGENTS.md`](../../AGENTS.md) and [`docs/DECISIONS.md`](../DECISIONS.md) (`ADR-004`–`ADR-007`, `ADR-011`–`ADR-015`).

---

## 1. Grounded Antigravity Execution Model & Tier Mapping

Official Antigravity documentation and workspace tool contracts separate **orchestration topology** (standalone coordinator vs. `Orchestrator` plan↔execute turns vs. `invoke_subagent` vs. `run_workflow` vs. `swarm`) from **model/effort granularity**. Effective delegation requires matching the right mechanism to the constraint that dominates the task:

| Mechanism | Model / Effort Control (Verified `2026-12-20` + Live Docs `2026-12-27`) | Context & Visibility Behavior | Primary Fit in `esp-idf-cpp` |
| :--- | :--- | :--- | :--- |
| **Option 1A Coordinator (`Gemini 4 Neon (Medium)` default + explicit `Model="Gemini Neon (High)"` audits)** *(Recommended default for quota-optimized `/goal` waves)* | `gemini-4-neon-medium` (`2026-11-29` baseline: `1.00×` per-token rate, ~`1.8×–2.6×` fewer thinking tokens/turn than `High`), spawning Tier-1 Audits / Arbiters / Leg-4 Parity Audits directly with **`Model="Gemini Neon (High)"`** (verified `gemini-4-neon-high`) when explicitly authorized by the user prompt. *(Fallback: pause for a UI flip to `Neon (High)` and launch `Model="inherit"` if explicit named models are unavailable.)* | Holds unified session history with zero plan↔execute handoff friction and **no manual UI selector toggles** when the prompt authorizes explicit model names. | **Fast-Track Stage 1A/1B (`ADR-015`)** and multi-wave delegated goals (Phases 2–6) where Coordinator turns are frequent and high-stakes `Neon (High)` audits batch cleanly at checkpoint boundaries. |
| **Standalone Coordinator (`Gemini 4 Neon (High)`)** *(Hands-off variant)* | Fixed single model (`gemini-4-neon-high`). Every `Model="inherit"` subagent is unconditionally `gemini-4-neon-high` with zero user selector toggles. | Holds unified session history with zero plan↔execute handoff friction. | Unattended overnight `/goal` runs where zero manual UI interaction is prioritized over Coordinator thinking-token savings. |
| **Orchestrator Direct** (`Orchestrator`) | **Customizable pairing (confirmed by live `models.md`):** Planner defaults to **Gemini 4 Neon** (also supports `Gemini Carbon`, `Claude Opus 5.5`); Executor defaults to **`Gemini Helium`** (`gemini-helium-high`, superseding `Gemini Hydrogen` fallback; configurable in App **Settings > Models > Orchestrator Settings** or CLI `/model`). Standalone `/effort` does not apply. | Holds full session history across plan↔execute handoffs. **Critical rule:** `'inherit'` snapshots whichever half issues the call! | Single-conversation implementation waves where the main agent writes substantial `.cpp`/test code directly rather than delegating bulk edits. |
| **`invoke_subagent` / `define_subagent`** | Exposes 4 coarse aliases (`'inherit'`, `'pro'`, `'flash'`, `'flash_lite'`) **plus explicit named model+effort options** including **`Gemini Neon (Low|Medium|High|XHigh)`**, **`Gemini Carbon (Low|Medium|High)`**, **`Gemini Helium (Low|Medium|High|XHigh)`** (and legacy `Gemini Hydrogen`). *Per tool schema: use explicit named entries only when explicitly requested/authorized by the user.* | **Strictly isolated** clean context (zero parent history). Reports privately to parent. Supports boolean least-privilege sandboxing (`EnableWriteTools`, `EnableMCPTools`, `EnableSubagentTools`). | Blind analysts (`Leg 1`/`Leg 2`), pre-Phase 6 `espp` discovery/digests, Independent Red-Team Audits, Arbiters, Blind Test Mirroring (`Leg 3`), Parity Audits (`Leg 4`), clean-room judgment delegation. |
| **`run_workflow`** | Accepts coarse aliases (`'inherit'`, `'pro'`, `'flash'`, `'flash_lite'`) **and** explicit named model strings (**`model="Gemini Helium (High)"` verified working `2026-12-20`** alongside `model="flash"` → Hydrogen), plus direct deterministic `call_tool()` orchestration in Python (`python3` on `PATH` verified as Python 3.14.4). | Isolated per-agent context with enforced JSON `finish` schema. One `parallel()` failure cancels sibling branches. | Deterministic multi-item sweeps with uniform JSON extraction schemas where retry isolation per item is unnecessary. *(Use `invoke_subagent` when independent checkpointed retry is preferred per `ADR-004`.)* |
| **`swarm`** | Exposes exact model IDs + explicit effort variants (`low`, `medium`, `high`, `xhigh`). **`Gemini Helium` supersedes `Gemini Hydrogen`**; verify live model IDs via `swarm(action="models")` before launching an explicitly requested `/swarm`. | **Shared public message board** (`@mentions`) visible to all swarm members (unless `fork`ed from an already-polluted history). Workers cannot be blind-isolated from one another and lack `EnableWriteTools=False` read-only sandboxing. | Collaborative interface convergence where shared visibility is beneficial — specifically **Phase 4 Option 4A Seam-Only Council** (`ADR-005`). |

### Measured `invoke_subagent` & `run_workflow` Tier Mapping (Sibling `2026-12-20` Probe + Live Docs Confirmation)

Cross-referenced from sibling `esp-wireless-functions-components` `2026-12-20` `transcript_full.jsonl` probes (superseding the `2026-11-29` `Hydrogen`-only baseline in [`tools/calibration/SUBAGENT_MODEL_PROBE.md`](../../tools/calibration/SUBAGENT_MODEL_PROBE.md)) and live Antigravity documentation (`antigravity.google/docs/models.md`, `subagents.md`):

| Caller & `Model` / `model` Value | Concrete Model ID (`2026-12-20`) | Status vs. Legacy Hydrogen Baseline (`2026-11-29`) & Live Docs |
| :--- | :--- | :--- |
| **`'inherit'`** *(under `Neon (High)` / `Neon (Medium)` / Exec)* | Active parent model+effort (`gemini-4-neon-high`, `gemini-4-neon-medium`, or `gemini-helium-high` post-`exit_plan_mode`) | Snapshots the **exact concrete model + effort active at launch time** and keeps it for life. |
| **`'pro'`** *(`invoke_subagent`)* | **`gemini-helium-tiered-xhigh`** | **Switched to Helium** *(previously `gemini-4-hydrogen-tiered-xhigh`)*. |
| **`'flash'`** *(`invoke_subagent` **and** `run_workflow`)* | **`gemini-4-hydrogen-tiered-high`** | **Still routes to legacy Hydrogen** *(alias has NOT flipped to Helium yet; pass `"Gemini Helium (High)"` explicitly to run Helium `high`)*. |
| **`'flash_lite'`** | `gemini-3.5-flash-lite` *(historical `2026-11-29` baseline)* | Single-shot trivial checks only. |
| **`"Gemini Helium (Low)"`** *(`invoke_subagent`)* | **`gemini-helium-low`** | **Verified working** (replaces legacy Hydrogen `low`). |
| **`"Gemini Helium (Medium)"`** *(`invoke_subagent`)* | **`gemini-helium-medium`** | **Verified working** (tightly bounded mechanical/discovery sweeps). |
| **`"Gemini Helium (High)"`** *(`invoke_subagent` & `run_workflow`)* | **`gemini-helium-high`** | **Verified working** (**recommended default workhorse**, replacing `'flash'` Hydrogen). Confirmed by `models.md` as built for focused execution & parallel subagents. |
| **`"Gemini Helium (XHigh)"`** *(`invoke_subagent`)* | **`gemini-helium-xhigh`** | **Verified working** (explicit non-tiered equivalent to `'pro'`/`xhigh` class; `--model gemini-helium-xhigh` confirmed in `models.md`). |
| **`"Gemini Neon (High)"`** *(`invoke_subagent`)* | **`gemini-4-neon-high`** | **Verified working** (removes need for Option 1A manual UI toggles when explicitly authorized in the prompt). |
| **Post-`exit_plan_mode` Execution Turn** *(Orchestrator)* | **`gemini-helium-high`** | **Switched to Helium** *(confirmed by `models.md`: Gemini Helium is now the default Orchestrator executor, with Hydrogen as fallback)*. |

> [!NOTE]
> **Documentation vs. Empirical Scope & Billing Note:**
> - **Confirmed by live Antigravity docs (`models.md`, `subagents.md`):** `Gemini Helium` (`Low`/`Medium`/`High` default/`Extra` `xhigh`, 512K context) is built for focused execution and parallel subagents and is the default `Orchestrator` executor; Orchestrator planner/executor models are customizable in App Settings and CLI `/model`; static `.agents/agents/*.md` `tools:` frontmatter has a documented hang bug on unmapped/misspelled tool names.
> - **Verified empirically (`2026-12-20` sibling probe, not documented in public `subagents.md`):** `'pro'` → `gemini-helium-tiered-xhigh`, `'flash'` still → `gemini-4-hydrogen-tiered-high`, and explicit named strings work in `invoke_subagent` and `run_workflow`.
> - **Quota & Billing:** The `2026-11-29` billing audit measured `Neon` at `1.00×` and legacy `Hydrogen` (`'flash'`/`'pro'`) at `0.50×` Neon's per-token rate (`Neon (Medium)` saving ~`40%–62%` thinking tokens vs `High`). Per-token multipliers for explicitly named `Gemini Helium (...)` and `Gemini Neon (High)` subagent calls were **not** re-measured in the `2026-12-20` probes and are not published in `models.md`; treat the table above as routing/availability guidance.

**Consequences for delegation & quota preservation:**

1. **Option 1A (`Neon (Medium)` Coordinator + Explicit `Model="Gemini Neon (High)"` Audits):**
   - Run the Coordinator on **`Gemini 4 Neon (Medium)`** by default. When the user prompt explicitly authorizes `Model="Gemini Neon (High)"` (per the `invoke_subagent` schema rule), spawn **Tier-1 Red-Team Audits / Arbiters** (`nimble`, `prov`, `sec`/`tls`, `ota`, `rtos`, `dma`, `pm`, `sys`/`efuse`), **Phase 5 Global Audits**, and **Leg-4 Parity Audits** directly with **`Model="Gemini Neon (High)"`** — **no manual UI selector toggle required**. *(Fallback: if a future update rejects explicit model names, pause for a UI flip to `Gemini 4 Neon (High)` and launch with `Model="inherit"`.)*
   - Routine Tier-2 sanity reviews, bounded matrix determinations (pre-Phase 6 `espp` discovery Step D2), or pre-arbitrated compliance checks may run directly on `'inherit'` under `Neon (Medium)`.
2. **Mandatory `Orchestrator` safeguard (when using `'inherit'`):** If an `Orchestrator` parent has called `exit_plan_mode` and relies on `Model="inherit"` rather than explicit `Model="Gemini Neon (High)"`, it **MUST** call `enter_plan_mode` first — otherwise `'inherit'` snapshots the execution model (`gemini-helium-high`).
3. **`"Gemini Helium (High)"` as Default Workhorse + Selective `'pro'` / `"Gemini Helium (XHigh)"` + Right-Sized `Helium (Medium/Low)`:**
   - Because `'flash'` still resolves to legacy `gemini-4-hydrogen-tiered-high`, pass **`Model="Gemini Helium (High)"`** explicitly for default worker tasks (harness/gate Python scripts, blind `Leg-1` extraction, bottom-up completeness inventories, pre-arbitrated or Tier-2 `Leg-2` contracts/implementations, pre-Phase 6 per-component `espp` digests, and standard `Leg-3` mirrored test suites where deterministic GCC/`clang-tidy`/gate scripts + independent Neon audits verify correctness). Legacy `'flash'` remains available only as a fallback if Helium hits quota/availability issues.
   - Use **`"Gemini Helium (Medium)"`** (or **`(Low)`**) for tightly scoped mechanical sweeps, shallow broad discovery (pre-Phase 6 `espp` discovery Step D1), formatting, link checks, or single-file diffs.
   - Reserve **`'pro'`** (`gemini-helium-tiered-xhigh`) or **`"Gemini Helium (XHigh)"`** selectively where upfront `xhigh` reasoning yields net quota savings by preventing multi-turn rework cascades: (a) initial **Tier-1 `Leg-2` safety/typestate/concurrency/crypto architecture & tricky `.cpp` state machines** (`C01_rem`, `C02A`/`C02B` `rtos`, `C03` `mem`/`dma`, `C04` `pm`/`ulp`/`diag`, `nimble`, `prov`, `sec`/`tls`, `ota`), (b) unusually dense multi-state/crypto `Leg-3` test suites where `Helium (High)` would churn, or (c) **1-step escalation** when a `Helium (High)` worker fails to resolve a subtle C++26/ISR/DMA/lifetime defect after 1 bounded retry.
4. **`define_subagent` Is Verified Free of the `4.00×` Custom-Agent CLI Penalty (`#1890` & `#1886`):**
   - Static `.agents/agents/*.md` custom agents invoked via `agy --agent` billed at **`4.00×`** standard quota (`#1890`), and `subagents.md` officially confirms that unmapped/misspelled `tools:` frontmatter names can hang the subagent process.
   - Runtime **`define_subagent` + `invoke_subagent`** inside Antigravity Desktop bills at **`1.00×`** standard rate. Always use runtime `define_subagent` with clean functional role names (`ft-*`, `p2-*`, `phase2-*`) and never create `.agents/agents/*.md` files.
5. **`'flash_lite'` stays strictly restricted** to trivial single-shot formatting/schema checks, consistent with official Flash-Lite warnings on premature tool termination.

**Task-class assignment (updated `2026-12-27`):**

| `Model` | Approved task classes | Prohibited |
| :--- | :--- | :--- |
| **`"Gemini Neon (High)"`** *(verified `gemini-4-neon-high`; fallback: `'inherit'` under `Neon (High)`)* | **Tier-1 critical judgments:** Tier-1 Red-Team Audits & Arbiters (`C01_rem`, `C02A`/`C02B`, `C03`, `C04`, `nimble`, `prov`, `sec`/`tls`, `ota`), cross-domain seam arbitration, Phase 5 Global Audits, and Leg-4 Parity Audits. | High-volume mechanical scans; using explicit string without user authorization; launching `'inherit'` during an Orchestrator execution phase without `enter_plan_mode`. |
| **`'inherit'` (`Neon Medium` direct under Option 1A)** | Pre-arbitrated contract-compliance checks, bounded pre-Phase 6 `espp` discovery-matrix ratification, and bounded Tier-2 Red-Team reviews (`C05`–`C08`, `C18`, `ip`, `partition`, `http`, `mdns`) — escalating to **`"Gemini Neon (High)"`** if any non-trivial lifetime/ISR/DMA/concurrency hazard surfaces. | Unaudited sole sign-off on Tier-1 ISR/DMA/crypto/BLE-lifecycle architecture. |
| **`'pro'` (`gemini-helium-tiered-xhigh`) / `"Gemini Helium (XHigh)"` (`gemini-helium-xhigh`)** | **Selective / High-ROI only:** Tier-1 `Leg-2` design & `.cpp` state machines (`C01_rem`–`C04`, `nimble`, `prov`, `sec`/`tls`, `ota`), dense stateful/crypto `Leg-3` suites if needed, or 1-step escalation after a `Helium (High)` compiler/lifetime stall. | Routine scripts, mechanical Leg-1 JSON extraction, header/symbol tallying, straightforward Tier-2 wrappers, or final arbitration. |
| **`"Gemini Helium (High)"` (`gemini-helium-high` — Default Workhorse)** | **Default worker tier:** Harness/gate Python scripts (`phase2-systems-engineer`, `ft-systems-engineer`), blind `Leg-1` test ledger extraction, bottom-up header/Kconfig completeness inventories, pre-Phase 6 per-component `espp` lessons digests, Tier-2 (`C05`–`C08`, `C18`, `http`, `partition`, `ip`, `mdns`) `Leg-2` contracts/implementations, and standard `Leg-3` mirrored test suites. *(Legacy fallback: `'flash'` → `gemini-4-hydrogen-tiered-high`.)* | Sole unreviewed judge of subtle UB/ISR/DMA/PSRAM lifetime invariants without downstream GCC + Neon audit gates. |
| **`"Gemini Helium (Medium)"` / `"Gemini Helium (Low)"`** | Broad shallow discovery sweeps (pre-Phase 6 `espp` Step D1), tightly scoped mechanical edits, formatting/string sweeps, log extraction, link checks, single-file diffs. | Multi-file C++26 architecture, concurrency/lifetime reasoning, or Red-Team audits. |
| **`'flash_lite'`** *(Gemini 3.5 Flash-Lite)* | Single-shot trivial work only: schema/link/format checks. | Any multi-step tool loop, C/C++ semantics, code generation. |


> [!WARNING]
> **Static `.agents/agents/*.md` Prohibition (`tools:` Hang Bug + `4.00×` Quota Multiplier):** Static `.agents/agents/<name>.md` files both risk process hangs on unmapped `tools:` frontmatter names and incur a verified `4.00×` quota multiplier under `agy --agent` (`#1890`). Always define task subagents dynamically at runtime via **`define_subagent`** using boolean capability flags (`EnableWriteTools`, `EnableMCPTools`, `EnableSubagentTools`) and neutral domain role names.

---

## 2. Guideline 1 — Right-Sized Cognitive Allocation & ROI-Gated Escalation

1. **Default to `"Gemini Helium (High)"`; earn `'pro'` / `"Gemini Helium (XHigh)"` via Rework-Avoidance ROI.** Whenever output correctness is already guarded by deterministic gates (`xtensa-esp32*-elf-g++ -Wall -Wextra -Werror`, `lint_charter.py`, `verify_*_gates.py`, `gate2` test-count parity) plus an independent `Neon` audit, `"Gemini Helium (High)"` delivers focused Helium execution without `xhigh` thinking-token inflation. *(Remember: coarse `'flash'` still resolves to legacy `gemini-4-hydrogen-tiered-high` until the platform switches that alias.)*
2. **Deploy `'pro'` / `"Gemini Helium (XHigh)"` Strategically Where First-Pass Architectural Precision Saves Multi-Turn Cascades.** Step up deliberately when designing or implementing tightly coupled state machines, ISR/IRAM/PSRAM ownership invariants, multi-cycle BLE/protocomm teardown, or PSA/TLS/OTA lifecycles where a flawed first draft would waste far more quota across compiler retries, re-stripping headers, Leg-3 rewrites, and re-audits than a single `xhigh` pass costs.
3. **1-Step Upward Escalation on Genuine Reasoning Stalls.** If a `"Gemini Helium (High)"` worker fails to converge after **1 bounded retry** on a non-trivial C++26 constraint, lifetime proof, or subtle test mirror edge case (or if uncertainty exists at a Tier-1 safety boundary), promote that specific shard to `'pro'` (`gemini-helium-tiered-xhigh`) or `"Gemini Helium (XHigh)"` (or escalate an ambiguous Tier-2 `Neon (Medium)` review to **`"Gemini Neon (High)"`**, falling back to a `Neon (High)` UI toggle if needed) rather than burning multiple retry turns or inflating prompts with brittle heuristics.
4. **Hard Prohibition on Swarm for Blind Roles.** Because `swarm` shares one public board across members and lacks `EnableWriteTools=False` read-only enforcement, **never** use `swarm` for Blind Analysts, Red-Team Auditors, Arbiters, Blind Test Mirror Authors (`Leg 3`), or Parity Auditors (`Leg 4`) — even to chase explicit `low`/`medium`/`high`/`xhigh` effort flags. Blindness and quarantine are non-negotiable (`ADR-004`, `ADR-007`).

---

## 3. Guideline 2 — Decision Sovereignty & Upward Escalation Protocol

Unconstrained subagents either annoy the parent with trivial questions or hallucinate policy decisions when specs have gaps. Resolve this tension by distinguishing **factual uncertainty** from **normative ambiguity**:

### A. What Subagents MUST Resolve Locally (Zero Escalation)
Subagents must resolve all factual questions using `codebase-memory-mcp`, `beruang-lsp-mcp`, filesystem inspection, or compiler probes before reporting back:
- Exact C signatures, preprocessor `#ifdef` guards, `SOC_*_SUPPORTED` flags, or `typedef` definitions.
- Which ESP-IDF components or `motivating-firmware-project` files include/call a symbol.
- Exact command syntax, header paths, line counts, or syntax-check compiler errors.

### B. What Subagents MUST Escalate (Mandatory Stop & Ask Parent)
Lower-tier worker subagents (`Helium`, legacy `Hydrogen`/`'flash'`, `'pro'`) are **strictly forbidden** from silently guessing on **normative, architectural, or scope-boundary questions** not explicitly settled by [`AGENTS.md`](../../AGENTS.md), [`docs/DECISIONS.md`](../DECISIONS.md), their playbook rubric, or their task prompt—specifically:
- Contradictions between two authoritative docs or between a doc assumption and newly observed ESP-IDF v6.1 headers.
- Borderline classification cases (e.g., whether an unexpected header affects `network_provisioning`, breaches a chunk 12K LOC cap, or alters `ADR-009`/`ADR-010`).
- Repeated tool/environment failures (after 1 bounded retry) or unexpected host resource contention.

**Escalation Behavior:** Complete all remaining *unblocked* items in the assigned shard cleanly, record blockers in a structured `ESCALATION_REQUIRED` section (stating: exact item/path, conflicting rules/evidence observed, 2–3 concrete options with trade-offs, and recommendation), and let the Orchestrator decide (or delegate cleanly).

### C. Decisions Strictly Retained at Orchestrator Level
Never delegate the following to `'flash'` or unguarded `'pro'` workers:
1. Path A vs. Concurrency-Cap / Path B (`lspmux`) runtime concurrency policy (`ADR-013`).
2. Re-balancing or splitting any `C01`–`C18` chunk whose empirical LOC exceeds the 12K hard cap.
3. Amending or interpreting `ADR-001`–`ADR-014` boundaries and resolving `ESCALATION_REQUIRED` conflicts.
4. Resolving disagreements between Authors/Analysts and Red-Team Auditors (resolved directly by Orchestrator or via a clean-room `'inherit'` Arbiter).
5. Presenting final Milestone / Layer C User Approval Gates.

---

## 4. Guideline 3 — Context Sufficiency & Context-Pollution Isolation

Context quality has **two opposing failure modes**:

1. **Context Starvation (Missing Required Context):** A subagent lacking relevant ADRs, rubric criteria, reference-repo constraints, or chip-scope boundaries produces locally plausible but globally incompatible outputs.
   - *Rule:* Supply every agent with the exact governance rules, schema requirements, and upstream dependencies it needs to make sound judgments without guessing.
2. **Context Pollution (Extraneous or Biasing Context):** Including unrelated domain artifacts, verbose tool logs, prior failed attempts, or the author's persuasive rationale degrades attention and creates anchoring/confirmation bias.
   - *Rule:* Enforce **Minimum Sufficient Context** via targeted sharding and zero history leakage. Never load BLE NimBLE context into a FatFS worker or paste unrelated planning history into an extraction brief.

### The Clean-Room Decision Pattern ("Context Subtraction")
Parent agents accumulate sunk-cost framing, hypothesis attachment, and noisy trajectory tokens. Therefore:
> **Rule:** Even when the Orchestrator itself runs a frontier model, if a judgment or tie-break can be evaluated **more objectively with a clean, curated subset of context** than with the Orchestrator's noisy conversation history, **delegate that decision to a fresh clean-room `'inherit'` subagent** seeded *strictly* with the neutral problem statement, raw evidence, and governing ADRs.

---

## 5. Guideline 4 — Subagent Lifecycle: Stateful Reuse vs. Fresh Spawn

An idle `invoke_subagent` conversation consumes **zero active tokens** once its turn ends. Choose between `send_message` (reuse) and `invoke_subagent` (fresh spawn) using this matrix:

| Scenario | Action | Why |
| :--- | :--- | :--- |
| Follow-up questions or edge-case additions within the **same component shard** after an Orchestrator ruling | **Reuse (`send_message`)** | Worker already holds the domain's headers, symbols, and graph structure in warm context; avoids redundant tool sweeps. |
| Iterating on a script or artifact after a failed compiler/verification check where the same author made the bug | **Reuse (`send_message`)** (max 2 iterations) | Author sees exact failure delta immediately. *(If still stuck after 2 tries, spawn fresh or escalate.)* |
| Switching from one component domain / shard / workstream to another | **Spawn Fresh (`invoke_subagent`)** | Prevents prior domain macros, structs, or assumptions from polluting the new domain. |
| Context window bloated by noisy failed commands or unrelated explorations | **Spawn Fresh (`invoke_subagent`)** | Resets signal-to-noise ratio cleanly. |
| **Any Review, Red-Team Audit, Arbiter, Blind Test Extractor (`Leg 1`), Blind Test Mirror (`Leg 3`), or Parity Audit (`Leg 4`)** | **ALWAYS Spawn Fresh (`invoke_subagent`)** | **Non-negotiable invariant (`AGENTS.md` §6):** shared history destroys independence and invalidates audit/parity guarantees. |

*(RAM hygiene note: While idle subagents use zero tokens, never leave unneeded background OS processes running; kill subagents only if finished permanently and not needed for close follow-ups.)*

---

## 6. Guideline 5 — Modular 3-Layer Instruction Constellation (DRY Prompts)

Pasting long boilerplate MCP usage manuals, Windows shell quirks, or C++26 rules verbatim into every `invoke_subagent` prompt wastes parent output tokens, risks prompt drift across waves, and clutters task focus. Instead, assemble every delegation from **3 concise composable layers**:

1. **Layer 1 — Shared Playbooks (Referenced by File Path, Never Inlined):**
   - Point subagents to `read_file` **only** the modular playbooks in [`docs/playbooks/`](playbooks/MCP_TOOLING_PLAYBOOK.md) relevant to their role before starting work:
     - [`MCP_TOOLING_PLAYBOOK.md`](playbooks/MCP_TOOLING_PLAYBOOK.md) — MCP-first tool decision tree, query recipes, coordinate rules.
     - [`ENVIRONMENT_AND_SHELL_PLAYBOOK.md`](playbooks/ENVIRONMENT_AND_SHELL_PLAYBOOK.md) — Windows/PowerShell paths, watchdogs, RAM limits, read-only boundaries (only for agents running shell/compiler tools).
     - [`LAYER_C_AUDIT_RUBRIC.md`](playbooks/LAYER_C_AUDIT_RUBRIC.md) — Phase 0 `ADR-010` per-header classification rubric & schema (only for Layer C analysts/auditors).
     - [`INDEPENDENT_AUDIT_PLAYBOOK.md`](playbooks/INDEPENDENT_AUDIT_PLAYBOOK.md) — Blind audit ordering (`raw headers before author draft`) & severity rubric (only for reviewers/auditors).
2. **Layer 2 — Reusable Role Contracts (`define_subagent` `SystemPrompt`):**
   - Encodes stable role identity, tool permissions (`EnableMCPTools`, `EnableWriteTools`), output schema expectations, and the mandatory `ESCALATION_REQUIRED` clause.
3. **Layer 3 — Task-Specific Delta (`invoke_subagent` `Prompt`):**
   - Supplies **only** what varies per invocation: exact input files/shard slice, any deliberate rule overrides or edge-case notes for that specific component, exact output file path(s), and completion criteria.

*Balance Rule:* Modularity exists to allow clean overrides. Whenever one shard has unique constraints (e.g., Shard L2 tagging `openthread` as `Out-of-S1`, or Classic BT in `C16` being S0-only), state that explicit **Shard Delta** prominently in Layer 3 rather than bloating shared Layer 1 playbooks with single-shard exceptions.

---

## 7. Guideline 6 — Host Resource & MCP Concurrency Discipline

Because this host runs **7.7 GB total RAM**:
- All parallel execution waves must obey the **empirical `clangd` concurrency cap** verified in Phase 0 Workstream 0.3 (`docs/phase0/01_MCP_CONCURRENCY_AND_QEMU_REPORT.md` once generated).
- Whenever parallel fan-out is needed without multiplying `clangd` instances, give parallel analysts `codebase-memory-mcp` (and stateless `xtensa-esp32*-elf-g++ -fsyntax-only` where shell execution is enabled) and reserve concurrent `beruang-lsp-mcp` access within the verified RAM ceiling.
- Every background shell command must pair with a `schedule` watchdog timer (`DurationSeconds` + `TimerCondition="<taskId>"`) so neither Orchestrator nor subagent stalls silently.
