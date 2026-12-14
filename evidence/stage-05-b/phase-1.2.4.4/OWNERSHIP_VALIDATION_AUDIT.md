# Phase 1.2.4.4 — Ownership Validation Audit

Ownership is validated across the parsed WORLD, ITEMS and SIMULATION staging
state using the actual Core representation. No new ownership model was
introduced.

## Body-to-Organism

`validate_ownership_v3` (internal, `core/src/snapshot.cpp`):

- For each Active organism slot:
  - `body.slot < kMaxBodies` and `body.generation != 0`.
  - The referenced World body is Active with the same generation.
  - The body footprint is `3×3` (the Core organism body invariant).
  - No two Active organisms reference the same body slot.
- For every Active World body slot: it must be owned by exactly one Active
  organism.
- Free/Retired organisms cannot own: `organism_is_canonical()` requires the
  invalid body id (`{0xFFFFFFFF, 0}`) and is enforced by the SIMULATION parser
  and writer preflight.

Failure mapping: `SnapshotError::InvalidOrganism` (existing v2 precedent).

## Item-to-Inventory

`validate_ownership_v3` / `Simulation::inventory_ownership_is_consistent()`:

- Inventory capacity is 4; empty entries must be canonical
  `{slot=0xFFFFFFFF, generation=0}`. Noncanonical empty entries are rejected.
- Each non-empty Inventory `ItemId` must:
  - have `slot < kMaxItems (256)` and `generation != 0`;
  - resolve to an Active Item with the same slot and generation;
  - be carried (`item_is_carried`);
  - not be claimed by another Inventory slot (no duplicates).
- Every Active carried Item must be claimed by exactly one Inventory entry.
- Every Active ground Item must not be claimed.
- The carried flag and Inventory claim must agree.
- Free/Retired Items with `carried=1` are already rejected by the ITEMS parser.

Failure mapping: `SnapshotError::InvalidOrganism` (existing v2 precedent).

## Where it runs

- SIMULATION writer preflight: `validate_simulation_state_v3` calls
  `validate_ownership_v3` before writing any byte.
- Full-prefix pipeline: after SIMULATION parse, before Plant/tuning validation
  and overlay rebuild.
- WORLD+ITEMS+PLANTS (Phase 1.2.4.3) helper is unchanged and still accepts a
  carried Item without an Inventory owner; that deferred boundary is preserved
  for the earlier prefix, while the new SIMULATION prefix rejects it.

## Evidence (tests)

- U1 valid body + carried Inventory Item.
- U2 missing Body owner.
- U3/U4 stale Body generation, invalid body slot.
- U5 duplicate Body owner.
- U6 carried Item without Inventory owner → `InvalidOrganism`.
- U7/U8 missing Item / stale Item generation.
- U9 duplicate Inventory ItemId.
- U10 ground Item incorrectly present in Inventory.
- U11 noncanonical empty Inventory entry.
- U12 Free/Retired Organism with a non-canonical payload rejected.
- U13 valid multiple organisms / multiple carried Items round trip.
- U14 joint Inventory/body mutations after all sections parse; output unchanged.
