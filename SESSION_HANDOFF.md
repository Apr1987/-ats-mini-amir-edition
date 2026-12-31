# Session Handoff

This file is the single carry-over note between sessions. Replace the current-session section at the end of each session; preserve older history only when it explains an important decision.

## Current session

- Date: 2026-12-31
- Branch: `amir-boot-hub`
- Starting HEAD: `666c1e8b5aee1931926605c7290bc996591839a6`
- Final HEAD: pending verification after this handoff update.
- Goal: continue semantic branch audit and refresh stale continuity records.
- Completed: compared all 19 non-integration branches (20 total including `amir-boot-hub`); confirmed the current backup GUI supersedes the old GUI branch; identified the streaming PersianText path as a possible receiver optimization gap; identified SAML/SAMU as a potentially valuable but old/incompatible feature candidate; classified the EEPROM branch as obsolete for current storage; confirmed the bootloader-hook CI guard already exists; sampled large BOOT HUB branches and found several key files identical to or older than current integration; refreshed branch counts and CI evidence.
- Files changed: `.github/workflows/project-continuity.yml`, `PROJECT_STATE.md`, `TASKS.md`, `SESSION_HANDOFF.md`.
- Firmware source changed: no.
- Firmware compiled: no.
- Hardware accessed/modified: no.
- Destructive operations: none.
- Branches merged, deleted, reset, or rewritten: none.

## Evidence and limitations

- PR #12 was squash-merged: https://github.com/Apr1987/-ats-mini-amir-edition/pull/12
- Merge commit: https://github.com/Apr1987/-ats-mini-amir-edition/commit/b87ba04996df5ea7b5964886243b4d11300e1293
- Project Continuity Check run 52996942926 succeeded on PR head `2197d16a0f1c53e04a4040665985ea94156375b4`.
- Lint Codebase run 52996935267 succeeded on that same PR head.
- Project Continuity Check run 53000173573 completed successfully on starting HEAD `666c1e8b5aee1931926605c7290bc996591839a6`: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000173573
- Lint Codebase run 53000173601 completed successfully on the same HEAD: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53000173601
- Previous reference `52996935209` is unverified and has been removed from the continuity record.
- Branch comparisons are first-pass ancestry and file-change metadata. They do not constitute line-by-line semantic review or approval to merge.

## Candidate branch findings

- amir-boot-hub-usb-backup-gui: current integration already contains a newer GUI and launcher; no transplant needed.
- boot-hub-streaming-shape: current PersianText already contains the low-stack path behind AMIR_PERSIAN_TEXT_LOW_STACK. The historical branch has a distinct glyph mapping and differing test expectations; do not replace current code. Receiver Makefile/workflow do not define the macro, while BOOT HUB CMake does. Candidate: evaluate enabling the existing path with current tests and output/stack equivalence review.
- samu-saml-modes: adds SAML/SAMU synchronous AM, but old implementation requires mode arrays, AGC/AVC, DSP patch lifecycle and storage changes. Current squelch persistence packs four modes into 32 bits; six-mode support requires a deliberate schema migration. No cherry-pick.
- eeprom: legacy EEPROM implementation is incompatible with current Preferences/NVS storage; do not transplant.
- boot-hub-hook-ci-guard: current BOOT HUB CI already checks hook symbols and marker.
- Sampled BOOT HUB branches: key boot selector, boot policy, catalog repository, and boot-chain design files match current; sampled installer and USB backup files are older. Large branches remain only partially reviewed.
- main: five unique commits reviewed and judged superseded/equivalent on integration branch; no cherry-pick.

## Latest verification

- On commit 9502fa1e2eb842282298b87a5ad698bb725d8603, Project Continuity Check run 53001184591 succeeded: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53001184591
- Lint Codebase run 53001184658 succeeded, including Prek: https://github.com/Apr1987/-ats-mini-amir-edition/actions/runs/53001184658
- No firmware build, unit-test execution, flashing, partition/eFuse operation, or hardware change was performed.

## Next action

1. Finish the semantic review of unique files in large BOOT HUB branches, prioritizing trust, storage, bootloader, recovery, and update paths.
2. Prepare a no-change design note for enabling the existing low-stack PersianText path in the receiver, with risks and existing test coverage.
3. Prepare a separate SAML/SAMU port design covering settings migration and SI4732 hardware validation.
4. Do not merge or delete branches without owner approval. Do not compile firmware or alter hardware/partitions without explicit authorization.

## Handoff template

- Date:
- Branch and exact HEAD SHA:
- Goal:
- Completed:
- Files changed:
- Commit:
- Checks run and results:
- Hardware actions (if any, with explicit authorization):
- Open blocker:
- Exact next action:
