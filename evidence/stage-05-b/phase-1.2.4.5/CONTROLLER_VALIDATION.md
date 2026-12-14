# Phase 1.2.4.5 — CONTROLLER Validation

Validation is implemented in `validate_controller_state_v3` and enforced by the
writer preflight (before any sink write) and by the parser before returning.

## Slot rules

- `state <= 2`, otherwise `InvalidBinding`.
- **Empty**: `organism={0,0}`, counts/revision zero, schema `(1,1)`, canonical
  neuron/synapse arrays.
- **Failed**: `organism.slot == controller slot`, `generation >= 1`, counts and
  revision zero, schema `(1,1)`, canonical arrays. Stale bindings are allowed.
- **Bound**: `organism.slot == controller slot`, `generation >= 1`, schema
  `(2,2)` or `(3,3)`, `Network::validate()` succeeds. Counts, IDs, kinds,
  activations, channels, flags, weights, endpoints and duplicate connections
  follow the runtime invariants. Stale organism bindings are allowed (owner
  decision: no Active-organism cross-check).

## Neuron/synapse rules

- Active neuron: slot equals array index, generation != 0, bias ∈ [−1024,1024],
  kind ∈ {Input,Hidden,Output}, activation ∈ {Identity,Relu}, channel valid for
  kind/schema, flags 0. `output_q8_8` is runtime state and is preserved without
  extra range checks.
- Active synapse: slot equals array index, generation != 0, from/to resolve to
  active neurons, `to` is not Input, weight ∈ [−1024,1024], flags only bit0,
  reserved 0, no duplicate `(from,to)`.
- Counts must equal the number of active records (`CounterMismatch` →
  `InvalidNetwork`).

## Error mapping

| Failure | Error |
|---|---|
| Invalid slot state / organism binding | `InvalidBinding` |
| Invalid counts/records/schema pair | `InvalidNetwork` |
| Unsupported factory kind | `UnsupportedFactory` |
| Wrong section size | `SchemaMismatch` |
| Null source | `InvalidSource` |
| Source EOS / short read | `Truncated` |
| Source I/O error | `IoError` |
| Sink failure | `IoError` |
| Invalid argument (null sink) | `InvalidArgument` |

No new error value was introduced.

## Tests

`snapshot_v3_controller_empty_round_trip`,
`..._failed_slot_round_trip`, `..._bound_schemas`, `..._schema1_bound_rejected`,
`..._max_capacity`, `..._unused_generation_history`, `..._invalid_bindings`,
`..._invalid_records`, `..._invalid_schema_pair_and_factory`,
`..._parser_errors`, `..._writer_sink_and_determinism`,
`..._stale_binding_allowed`.

Invalid-state writer preflight is verified to emit zero sink bytes and zero sink
calls; sink failure returns `IoError`.
