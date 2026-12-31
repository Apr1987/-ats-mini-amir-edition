# Session Handoff

This is the single current carry-over note. Historical session details and decisions remain available in Git history and in the decision summary in [PROJECT_STATE.md](PROJECT_STATE.md). Replace this handoff at the end of each session instead of appending another competing snapshot.

## Current session

### Verified repository state

- Branch: `amir-boot-hub`
- Verified HEAD: `dc7ddf6d7ab3d06410a15e644b67319acebf77b7`
- Commit: https://github.com/Apr1987/-ats-mini-amir-edition/commit/dc7ddf6d7ab3d06410a15e644b67319acebf77b7
- Project Continuity Check: run `53010868440`, success on this exact HEAD.
- Lint Codebase: run `53010868901`, success on this exact HEAD.
- These checks validate continuity structure and lint only. They do not prove firmware build, full functional regression, production trust readiness or hardware acceptance.

## Work completed in the latest management pass

- Re-fetched and verified the live branch and the exact HEAD.
- Re-read the continuity records, project documents, repository README and AGENTS instructions.
- Rechecked active receiver, BOOT HUB, RADIO RESCUE and Windows Backup GUI workflows.
- Re-reviewed RADIO RESCUE backup/manifest/restore code and existing regression tests. The source rejects short reads, validates exact image length and SHA-256, binds the manifest to filename/MAC/capacity, and requires explicit confirmation before restore.
- Confirmed two remaining RADIO RESCUE implementation/acceptance gaps: backup is a single device read with no independent consistency capture; restore has no separate post-write full-image read-back.
- Confirmed project-image USB backup and full-flash RADIO RESCUE are distinct protocols and products.
- Identified that the continuity documents had accumulated contradictory historical snapshots. The current pass is consolidating them into one authoritative state, one actionable task register and one handoff. Verify the resulting commits and CI before treating that consolidation as complete.

## Project readiness snapshot

| Project | Existing evidence | Still open |
|---|---|---|
| AMIR EDITION | Native tests and OSPI/QSPI/T-Embed build profiles passed in run `52825687754` on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754` | Physical LCD/RTL, RF/scanner, persistence and antenna acceptance |
| AMIR BOOT HUB | Partition audit and ESP-IDF OSPI/QSPI/rollback profiles passed in run `52825687650` on source commit `4c7bc3acb0bee8b92cac24ddf4cc9c1c10425754` | Production trust provisioning, partition/recovery gates and physical fault testing |
| AMIR RADIO RESCUE | Windows portable package and smoke tests passed in run `52847830238`; project-image Backup GUI passed in run `52847830349` | Independent full-flash read consistency, post-write verification, USB interruption and controlled restore on hardware |

## Handoff template

- Branch and exact HEAD SHA:
- Completed:
- Commit:
- Checks run and results:
- Hardware actions (if any, with explicit authorization):
- Open blocker:

## Constraints for the next session

- Do not compile firmware unless explicitly requested.
- Do not create new unit tests unless explicitly requested.
- Do not flash, erase, repartition, write eFuses or modify hardware without explicit authorization.
- Do not merge, rebase, reset, delete or retarget branches, and do not change branch protection or merge policy, without explicit approval.
- Reuse existing code and tests; avoid parallel implementations.
- Keep source presence, CI evidence and physical acceptance clearly separated.

## Next action

Continue the repository management/readiness pass by verifying these rewritten documents, their blob SHAs, the new branch HEAD and push-triggered CI. Then close the management review at the owner-decision threshold and ask the owner which project(s) should continue or pause. Do not begin feature implementation or device operations before that direction and any separate required authorization.
