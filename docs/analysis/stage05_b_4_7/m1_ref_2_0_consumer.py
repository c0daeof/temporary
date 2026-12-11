#!/usr/bin/env python3
"""M1-REF-2.0 consumer matrix wrapper for Stage 05-B.4.7.

The B.4.5 reference model is imported and not modified. This wrapper only adds
the consumer loop and diagnostics outside the source model.
"""
from __future__ import annotations

import csv
import os
import sys
from dataclasses import dataclass, field
from typing import Dict, List, Optional

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "stage05_b_4_5"))
import m1_ref_2_0 as ref  # noqa: E402

OUTDIR = os.path.join(HERE, "results")
CYCLE = 6000
HORIZON = 60000


def suitable(tick: int) -> bool:
    phase = tick % CYCLE
    if phase <= CYCLE // 2:
        dtemp = -5000 + (2 * 5000 * phase) // (CYCLE // 2)
        dhum = -150 + (2 * 150 * phase) // (CYCLE // 2)
    else:
        dtemp = 5000 - (2 * 5000 * (phase - CYCLE // 2)) // (CYCLE // 2)
        dhum = 150 - (2 * 150 * (phase - CYCLE // 2)) // (CYCLE // 2)
    temperature = 18000 + dtemp
    humidity = 550 + dhum
    return 14000 <= temperature <= 22000 and humidity >= 450


def make_initial(species: str):
    if species == "A":
        specs = [("R", 0, ref.idx(2, 2)),
                 ("S", 6000, ref.idx(2, 3)),
                 ("L", 6000, ref.idx(1, 3))]
        bio = 12000
        maxb, maxt, growth, regen = 24000, 6000, 8, 40
    elif species == "B":
        specs = [("R", 0, ref.idx(2, 2)),
                 ("S", 9000, ref.idx(2, 3)),
                 ("L", 9000, ref.idx(1, 3)),
                 ("L", 9000, ref.idx(3, 3))]
        bio = 27000
        maxb, maxt, growth, regen = 63000, 9000, 4, 20
    else:
        raise ValueError(species)
    world = ref.World(16, 16)
    plant = ref.make_plant(0, specs, bio, maxb, maxt, growth, regen)
    world.add_plant(plant)
    return world, [plant], ref.Stats(initial_bio=bio, initial_tissue=bio), plant


@dataclass
class Diag:
    regen_selected: int = 0
    regen_no_repair: int = 0
    regen_rate_zero: int = 0
    no_bio_headroom: int = 0
    partial_current: int = 0
    completed_repair: int = 0
    blocked_next: int = 0
    maxbio_damaged_ticks: int = 0
    maxbio_damaged_events: int = 0
    reserve_damaged_ticks: int = 0
    reserve_damaged_events: int = 0
    max_unalloc: int = 0
    sum_unalloc: int = 0
    alive_ticks: int = 0


def target(p: ref.Plant, policy: str, organism_slot: int, counter: int,
           initial_stem, initial_leaf):
    if policy == "stem":
        return initial_stem if any(s is initial_stem for s in p.segs) else None
    if policy == "leaf":
        return initial_leaf if any(s is initial_leaf for s in p.segs) else None
    if policy == "uniform":
        edible = [s for s in p.segs if s.kind != "R"]
        if not edible:
            return None
        return edible[(counter + organism_slot) % len(edible)]
    raise ValueError(policy)


def run(species: str, organisms: int, interval: int, start: int, policy: str,
        bite: int, horizon: int = HORIZON):
    world, plants, stats, plant = make_initial(species)
    initial_stem = plant.stems()[0]
    initial_leaf = plant.leaves()[0]
    counters = [0] * organisms
    d = Diag()
    attempts = successful = partial = noop = 0
    death = None
    last = None
    prev_maxbio_damaged = False
    prev_reserve_damaged = False

    for tick in range(horizon):
        # Interaction
        for slot in range(organisms):
            if tick >= start and (tick - start) % interval == 0:
                attempts += 1
                seg = target(plant, policy, slot, counters[slot],
                             initial_stem, initial_leaf)
                counters[slot] += 1
                if seg is not None and any(s is seg for s in plant.segs):
                    if seg.tissue > 0 and plant.bio > 0:
                        idx = next(i for i, s in enumerate(plant.segs) if s is seg)
                        actual = ref.damage(plant, idx, bite, stats, plants)
                        successful += 1
                        if actual < bite:
                            partial += 1
                    else:
                        noop += 1
                else:
                    noop += 1

        # Diagnostics are based on actual source-model counters and post-state.
        before_bio = plant.bio if plant.active else 0
        bio_headroom_before = plant.maxb - plant.bio if plant.active else 0
        reg_t_before = stats.regen_t
        reg_inv_before = stats.regen_inv
        growth_inv_before = stats.growth_inv

        ref.process(world, plants, stats, suitable=suitable(tick))

        if not plant.active:
            death = tick
            break

        reg_delta = stats.regen_inv - reg_inv_before
        growth_delta = stats.growth_inv - growth_inv_before
        assert not (reg_delta > 0 and growth_delta > 0), \
            "Growth and Regeneration selected in same Flora call"
        made_repair = stats.regen_t > reg_t_before
        damaged_after_list = [
            s for s in plant.segs
            if s.kind in ("S", "L") and s.tissue < s.cap
        ]
        if reg_delta > 0:
            d.regen_selected += reg_delta
            if not made_repair:
                d.regen_no_repair += 1
                if plant.regen == 0:
                    d.regen_rate_zero += 1
                if bio_headroom_before == 0:
                    d.no_bio_headroom += 1
            if made_repair:
                if damaged_after_list:
                    d.partial_current += 1
                else:
                    d.completed_repair += 1
            # Stem-first, then Leaf, in current Compact order.
            ordered_damaged = ([s for s in damaged_after_list if s.kind == "S"] +
                                [s for s in damaged_after_list if s.kind == "L"])
            if len(ordered_damaged) >= 2:
                first = ordered_damaged[0]
                if first.tissue < first.cap and any(
                        s.tissue < s.cap for s in ordered_damaged[1:]):
                    d.blocked_next += 1

        damaged_after = bool(damaged_after_list)
        reserve_after = plant.bio - plant.sumt()
        if damaged_after:
            if plant.bio == plant.maxb:
                d.maxbio_damaged_ticks += 1
                if not prev_maxbio_damaged:
                    d.maxbio_damaged_events += 1
                prev_maxbio_damaged = True
            else:
                prev_maxbio_damaged = False
            if reserve_after > 0:
                d.reserve_damaged_ticks += 1
                if not prev_reserve_damaged:
                    d.reserve_damaged_events += 1
                prev_reserve_damaged = True
            else:
                prev_reserve_damaged = False
        else:
            prev_maxbio_damaged = False
            prev_reserve_damaged = False
        unalloc = reserve_after
        d.max_unalloc = max(d.max_unalloc, unalloc)
        d.sum_unalloc += unalloc
        d.alive_ticks += 1
        last = (tick, plant.bio, plant.sumt(), list(plant.segs))

    outcome = "alive" if death is None else "dead"
    tick = horizon - 1 if death is None else death
    final_bio = plant.bio if plant.active else 0
    final_tissue = plant.sumt() if plant.active else 0
    counts = {
        "R": sum(1 for s in plant.segs if s.kind == "R"),
        "S": sum(1 for s in plant.segs if s.kind == "S" and s.tissue > 0),
        "L": sum(1 for s in plant.segs if s.kind == "L" and s.tissue > 0),
    }
    assert d.regen_selected == stats.regen_inv
    assert d.regen_no_repair <= d.regen_selected
    assert d.partial_current + d.completed_repair <= d.regen_selected
    assert d.regen_rate_zero <= d.regen_selected
    assert d.no_bio_headroom <= d.regen_selected
    assert d.blocked_next <= d.regen_selected

    return {
        "scenario_id": f"{species}-m{organisms}-N{interval}-s{start}-{policy}-b{bite}",
        "model_id": "M1-REF-2.0",
        "species": species, "organisms": organisms, "interval": interval,
        "start": start, "policy": policy, "bite": bite,
        "outcome": outcome, "tick": tick,
        "final_bio": final_bio, "final_tissue": final_tissue,
        "root_count": counts["R"], "stem_count": counts["S"],
        "leaf_count": counts["L"],
        "eat_attempts": attempts, "successful_eat": successful,
        "partial_bites": partial, "no_op_attempts": noop,
        "consumed_biomass": stats.consumed,
        "consumed_tissue": stats.consumed,
        "growth_invocations": stats.growth_inv,
        "positive_growth": stats.growth_pos,
        "growth_biomass": stats.growth_added,
        "regen_invocations": stats.regen_inv,
        "regen_segment_ops": stats.regen_seg,
        "regen_biomass": stats.regen_b,
        "regen_tissue": stats.regen_t,
        "new_segments": stats.new_segments,
        "new_tissue": stats.new_tissue,
        "removed_zero_segments": stats.remove_zero_segments,
        "removed_zero_tissue": stats.removed_zero_tissue,
        "discarded_biomass": stats.discarded_bio,
        "discarded_tissue": stats.discarded_tissue,
        "max_unallocated": d.max_unalloc,
        "avg_unallocated": d.sum_unalloc // d.alive_ticks if d.alive_ticks else 0,
        "regen_selected": d.regen_selected,
        "regen_no_repair": d.regen_no_repair,
        "regen_rate_zero": d.regen_rate_zero,
        "regen_no_biomass_headroom": d.no_bio_headroom,
        "regen_partial_current": d.partial_current,
        "regen_completed": d.completed_repair,
        "regen_blocked_next": d.blocked_next,
        "maxbio_damaged_ticks": d.maxbio_damaged_ticks,
        "maxbio_damaged_events": d.maxbio_damaged_events,
        "reserve_damaged_ticks": d.reserve_damaged_ticks,
        "reserve_damaged_events": d.reserve_damaged_events,
    }


def all_consumers():
    rows = []
    for species in ("A", "B"):
        for organisms in (1, 4, 8):
            for interval in (5, 10, 15):
                for start in (0, 500):
                    for policy in ("stem", "leaf", "uniform"):
                        for bite in (250, 500):
                            rows.append(run(species, organisms, interval, start,
                                            policy, bite))
    return rows


def no_consumers():
    rows = []
    for species in ("A", "B"):
        for start in (0, 500):
            for bite in (250, 500):
                rows.append(run(species, 0, 1, start, "uniform", bite))
    return rows


def write_csv(path, rows):
    with open(path, "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0]),
                                lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def main():
    os.makedirs(OUTDIR, exist_ok=True)
    scenarios = all_consumers()
    write_csv(os.path.join(OUTDIR, "consumer_scenarios.csv"), scenarios)
    write_csv(os.path.join(OUTDIR, "no_consumer_baselines.csv"), no_consumers())
    # Aggregates, computed from the scenario rows.
    aggregates = []
    for bite in (250, 500):
        for species in ("A", "B"):
            rs = [r for r in scenarios if r["bite"] == bite and r["species"] == species]
            aggregates.append({
                "bite": bite, "species": species, "scenarios": len(rs),
                "dead": sum(r["outcome"] == "dead" for r in rs),
                "alive": sum(r["outcome"] == "alive" for r in rs),
                "successful_eat": sum(r["successful_eat"] for r in rs),
                "partial_bites": sum(r["partial_bites"] for r in rs),
                "no_op_attempts": sum(r["no_op_attempts"] for r in rs),
                "consumed_biomass": sum(r["consumed_biomass"] for r in rs),
                "growth_biomass": sum(r["growth_biomass"] for r in rs),
                "regen_biomass": sum(r["regen_biomass"] for r in rs),
                "regen_tissue": sum(r["regen_tissue"] for r in rs),
                "new_segments": sum(r["new_segments"] for r in rs),
            })
    write_csv(os.path.join(OUTDIR, "consumer_aggregates.csv"), aggregates)
    diag = []
    for bite in (250, 500):
        for species in ("A", "B"):
            rs = [r for r in scenarios if r["bite"] == bite and r["species"] == species]
            diag.append({
                "bite": bite, "species": species,
                "scenarios": len(rs),
                "regen_selected": sum(r["regen_selected"] for r in rs),
                "regen_no_repair": sum(r["regen_no_repair"] for r in rs),
                "regen_rate_zero": sum(r["regen_rate_zero"] for r in rs),
                "regen_no_biomass_headroom": sum(r["regen_no_biomass_headroom"] for r in rs),
                "regen_partial_current": sum(r["regen_partial_current"] for r in rs),
                "regen_completed": sum(r["regen_completed"] for r in rs),
                "regen_blocked_next": sum(r["regen_blocked_next"] for r in rs),
                "maxbio_damaged_ticks": sum(r["maxbio_damaged_ticks"] for r in rs),
                "maxbio_damaged_events": sum(r["maxbio_damaged_events"] for r in rs),
                "reserve_damaged_ticks": sum(r["reserve_damaged_ticks"] for r in rs),
                "reserve_damaged_events": sum(r["reserve_damaged_events"] for r in rs),
            })
    write_csv(os.path.join(OUTDIR, "regeneration_diagnostics.csv"), diag)
    print("wrote", len(scenarios), "consumer scenarios")
    print("aggregates", len(aggregates), "diagnostics", len(diag))


if __name__ == "__main__":
    main()
