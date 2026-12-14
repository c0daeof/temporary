# Phase 1.2.4.4 — Uniform Counter Audit

## Representation

- Persistent per-Organism-Registry-slot field `Organism::uniform_attempt_counter`.
- Serialized as unsigned 32-bit little-endian at organism-record offset **+87**
  (section offset `192 + slot*91 + 87`).
- Active slots: any `uint32_t` value.
- Free/Retired slots: strictly `0`.
- New/reused Organisms start at `0`; removing an Organism destroys the counter.

## Runtime semantics preserved (not modified)

- Every processed Eat attempt increments exactly once, including no-op and
  empty-edible-list attempts.
- Target selection uses the pre-increment counter.
- Unsigned wraparound is intentional (`0xFFFFFFFF` used, then becomes `0`).
- Eat priority and biological costs are unchanged.
- Move/Pickup/Drop/Rest do not increment the counter.

## Serialization / restore behavior

- Writer: writes `organism.uniform_attempt_counter` for Active slots and an
  explicit `0` for Free/Retired slots.
- Writer validation: `organism_is_canonical()` rejects nonzero counters for
  Free/Retired, so validation fails before any sink call.
- Parser: reads the u32 value for every slot, stores it exactly, and
  `organism_is_canonical()` rejects nonzero counters for Free/Retired.
- No normalization, clamping, resetting or RNG is applied.
- `state_hash_v3` composition is unchanged; it already mixes the Active counter.

## Evidence (tests)

- `snapshot_v3_simulation_uniform_counter_round_trip` — Active counters
  `0, 1, 12345, 0x7FFFFFFF, 0xFFFFFFFF` at `+87` and after round trip.
- `snapshot_v3_simulation_inactive_counter_rejected` — Free and Retired
  nonzero counters rejected by writer and parser (`InvalidOrganism`).
- `snapshot_v3_simulation_single_organism_exact_offsets` — exact `+87` offset.
- `snapshot_v3_full_prefix_invalid_inactive_counter` — nonzero Free-slot counter
  in the full-prefix parse leaves output unchanged.
- `snapshot_v3_full_prefix_round_trip` — `0xFFFFFFFF` active counter restored
  exactly in a full WORLD+ITEMS+PLANTS+SIMULATION round trip.

No counter behavior, offset, range or wraparound rule was changed.
