#!/usr/bin/env python3
"""M1 reference model, Stage 05-B.4.4.3.

Integer-only analytical simulator. Not part of the Core build.
Compact lifecycle is the primary Snapshot-v3-compatible reference.

Model id: M1-REF-1.3
"""
from __future__ import annotations

import csv
import os
from dataclasses import dataclass
from typing import List, Optional

CYCLE = 6000
OUTDIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "results")


def delta(phase: int, amplitude: int) -> int:
    if CYCLE == 1:
        return 0
    half = CYCLE // 2
    if phase <= half:
        return -amplitude + (2 * amplitude * phase) // half
    return amplitude - (2 * amplitude * (phase - half)) // (CYCLE - half)


def suitable(tick: int) -> bool:
    phase = tick % CYCLE
    temperature = 18000 + delta(phase, 5000)
    humidity = 550 + delta(phase, 150)
    return 14000 <= temperature <= 22000 and humidity >= 450


@dataclass
class Seg:
    kind: str          # R, S, L, E (empty stable slot)
    tissue: int
    cap: int
    alive: bool = True
    sid: int = 0
    tomb: bool = False


@dataclass
class Metrics:
    attempts: int = 0
    successful: int = 0
    partial_bites: int = 0
    noop: int = 0
    consumed: int = 0
    growth_inv: int = 0
    growth_pos: int = 0
    growth_added: int = 0
    regen_inv: int = 0
    regen_seg: int = 0
    regen_b: int = 0
    regen_t: int = 0
    new_segments: int = 0
    new_tissue: int = 0
    suitable: int = 0
    removed_zero: int = 0
    removed_zero_tissue: int = 0
    max_u: int = 0
    sum_u: int = 0
    alive_ticks: int = 0

    @property
    def avg_u(self) -> int:
        return self.sum_u // self.alive_ticks if self.alive_ticks else 0


class Plant:
    def __init__(self, species: str, lifecycle: str) -> None:
        self.species = species
        self.lifecycle = lifecycle
        if species == "A":
            self.maxb, self.maxt, self.growth, self.regen = 24000, 6000, 8, 40
            self.bio = 12000
            init = [("R", 0, 0), ("S", 6000, 6000), ("L", 6000, 6000)]
        elif species == "B":
            self.maxb, self.maxt, self.growth, self.regen = 63000, 9000, 4, 20
            self.bio = 27000
            init = [("R", 0, 0), ("S", 9000, 9000),
                    ("L", 9000, 9000), ("L", 9000, 9000)]
        else:
            raise ValueError(species)
        self.segs: List[Seg] = []
        self.next_id = 0
        if lifecycle == "compact":
            for kind, tissue, cap in init:
                self.segs.append(Seg(kind, tissue, cap, True, self.next_id))
                self.next_id += 1
        elif lifecycle == "stable":
            self.segs = [Seg("E", 0, 0, False, i) for i in range(8)]
            for i, (kind, tissue, cap) in enumerate(init):
                self.segs[i] = Seg(kind, tissue, cap, True, i)
            self.next_id = len(init)
        else:
            raise ValueError(lifecycle)
        self.initial_stem = next(s.sid for s in self.segs
                                 if s.alive and s.kind == "S")
        self.initial_leaf = next(s.sid for s in self.segs
                                 if s.alive and s.kind == "L")

    def active(self) -> List[Seg]:
        return [s for s in self.segs if s.alive and s.kind != "E"]

    def edible(self) -> List[Seg]:
        return [s for s in self.active() if s.kind != "R"]

    def sumt(self) -> int:
        return sum(s.tissue for s in self.active() if s.kind != "R")

    def stems(self) -> List[Seg]:
        return [s for s in self.active() if s.kind == "S"]

    def leaves(self) -> List[Seg]:
        return [s for s in self.active() if s.kind == "L"]

    def alive_plant(self) -> bool:
        return bool(self.stems())

    def find_sid(self, sid: int) -> Optional[Seg]:
        for s in self.segs:
            if s.alive and s.sid == sid:
                return s
        return None

    def invariants(self) -> None:
        assert 0 <= self.bio <= self.maxb
        assert self.sumt() <= self.bio
        for s in self.segs:
            if s.alive and s.kind != "E":
                if s.kind == "R":
                    assert s.tissue == 0
                else:
                    assert 0 < s.tissue <= self.maxt

    def remove_zero(self) -> int:
        removed = 0
        if self.lifecycle == "compact":
            kept = []
            for s in self.segs:
                if (s.alive and s.kind in ("S", "L") and s.tissue == 0):
                    s.alive = False
                    s.tomb = True
                    removed += 1
                else:
                    kept.append(s)
            self.segs = kept
        else:
            for s in self.segs:
                if (s.alive and s.kind in ("S", "L") and s.tissue == 0):
                    s.alive = False
                    s.tomb = True
                    removed += 1
        return removed

    def add_segment(self, kind: str, tissue: int) -> Optional[Seg]:
        if self.lifecycle == "compact":
            if len(self.active()) >= 8:
                return None
            seg = Seg(kind, tissue, self.maxt, True, self.next_id)
            self.next_id += 1
            self.segs.append(seg)
            return seg
        if sum(1 for s in self.segs if not s.alive) == 0:
            return None
        for i, s in enumerate(self.segs):
            if not s.alive:
                seg = Seg(kind, tissue, self.maxt, True, self.next_id)
                self.next_id += 1
                self.segs[i] = seg
                return seg
        return None


def target(p: Plant, policy: str, organism_slot: int, counter: int,
           leaf_mode: str) -> Optional[Seg]:
    if policy == "stem":
        return p.stems()[0] if p.stems() else None
    if policy == "leaf":
        if leaf_mode == "fixed":
            return p.find_sid(p.initial_leaf)
        if leaf_mode == "same_kind":
            return p.leaves()[0] if p.leaves() else None
        if leaf_mode == "any_edible":
            leaves = p.leaves()
            if leaves:
                return leaves[0]
            edible = p.edible()
            return edible[0] if edible else None
        raise ValueError(leaf_mode)
    if policy == "uniform":
        edible = p.edible()
        if not edible:
            return None
        return edible[(counter + organism_slot) % len(edible)]
    raise ValueError(policy)


def run(species: str, organisms: int, interval: int, start: int, policy: str,
        bite: int = 250, horizon: int = 60000, lifecycle: str = "compact",
        free_mode: str = "always", free_tick: int = 0,
        leaf_mode: str = "fixed"):
    plant = Plant(species, lifecycle)
    metrics = Metrics()
    # Initial organisms occupy Registry slots 0..organisms-1.
    # organism_slot is the persistent Registry slot index, not active ordinal.
    counters = [0] * organisms
    last = None
    death = None
    death_state = None
    max_tick = None

    def free_ok(tick: int) -> bool:
        if free_mode == "always":
            return True
        if free_mode == "never":
            return False
        if free_mode == "from":
            return tick >= free_tick
        raise ValueError(free_mode)

    for tick in range(horizon):
        for organism_slot in range(organisms):
            if tick >= start and (tick - start) % interval == 0:
                metrics.attempts += 1
                seg = target(plant, policy, organism_slot, counters[organism_slot],
                             leaf_mode)
                counters[organism_slot] += 1
                if seg is not None and seg.alive and seg.kind != "R" \
                        and seg.tissue > 0 and plant.bio > 0:
                    actual = min(bite, seg.tissue, plant.bio)
                    seg.tissue -= actual
                    plant.bio -= actual
                    metrics.successful += 1
                    metrics.consumed += actual
                    if actual < bite:
                        metrics.partial_bites += 1
                else:
                    metrics.noop += 1

        metrics.removed_zero += plant.remove_zero()
        if not plant.alive_plant():
            death = tick
            death_state = (
                plant.bio, plant.sumt(),
                [(s.kind, s.tissue, s.alive) for s in plant.segs if s.kind != "E"]
            )
            break

        damaged = any(s.alive and s.kind in ("S", "L") and s.tissue < s.cap
                      for s in plant.segs)
        if suitable(tick):
            metrics.suitable += 1
            if damaged:
                metrics.regen_inv += 1
                budget = plant.regen
                order = ([s for s in plant.active() if s.kind == "S"] +
                         [s for s in plant.active() if s.kind == "L"])
                for seg in order:
                    if seg.tissue >= seg.cap:
                        continue
                    add_t = min(budget, seg.cap - seg.tissue,
                                plant.maxb - plant.sumt())
                    if add_t > 0:
                        add_b = min(add_t, plant.maxb - plant.bio)
                        seg.tissue += add_t
                        plant.bio += add_b
                        budget -= add_t
                        metrics.regen_seg += 1
                        metrics.regen_t += add_t
                        metrics.regen_b += add_b
            else:
                metrics.growth_inv += 1
                old = plant.bio
                plant.bio = min(plant.maxb, plant.bio + plant.growth)
                delta_b = plant.bio - old
                metrics.growth_added += delta_b
                if delta_b > 0:
                    metrics.growth_pos += 1
                if max_tick is None and plant.bio == plant.maxb:
                    max_tick = tick
                if free_ok(tick) and len(plant.active()) < 8 \
                        and (plant.bio - plant.sumt()) >= plant.maxt:
                    kind = "S" if len(plant.stems()) < 2 and len(plant.leaves()) >= 2 else "L"
                    if plant.add_segment(kind, plant.maxt) is not None:
                        metrics.new_segments += 1
                        metrics.new_tissue += plant.maxt

        plant.invariants()
        unalloc = plant.bio - plant.sumt()
        metrics.max_u = max(metrics.max_u, unalloc)
        metrics.sum_u += unalloc
        metrics.alive_ticks += 1
        last = (tick, plant.bio, plant.sumt(),
                [(s.kind, s.tissue, s.alive) for s in plant.segs if s.kind != "E"],
                metrics.attempts, metrics.successful, metrics.noop,
                metrics.suitable, metrics.growth_inv, metrics.growth_pos,
                metrics.growth_added, metrics.regen_inv, metrics.regen_b,
                metrics.regen_t, metrics.new_segments, unalloc)

    if death is None:
        outcome = "alive"
        outcome_tick = horizon - 1
        final_bio = plant.bio
        final_tissue = plant.sumt()
        final_segs = [(s.kind, s.tissue, s.alive) for s in plant.segs
                      if s.kind != "E"]
    else:
        outcome = "dead"
        outcome_tick = death
        final_bio, final_tissue, final_segs = death_state

    initial_b = 12000 if species == "A" else 27000
    initial_t = initial_b
    assert initial_b + metrics.growth_added + metrics.regen_b - metrics.consumed == final_bio
    assert initial_t + metrics.regen_t + metrics.new_tissue - metrics.consumed \
        - metrics.removed_zero_tissue == final_tissue

    counts = {k: sum(1 for kk, _, alive in final_segs
                     if alive and kk == k) for k in ("R", "S", "L")}
    return {
        "model_id": "M1-REF-1.3",
        "species": species,
        "organisms": organisms,
        "interval": interval,
        "start": start,
        "policy": policy,
        "leaf_mode": leaf_mode,
        "bite": bite,
        "lifecycle": lifecycle,
        "free_mode": free_mode,
        "free_tick": free_tick,
        "outcome": outcome,
        "tick": outcome_tick,
        "final_bio": final_bio,
        "final_tissue": final_tissue,
        "segments": counts,
        "eat_attempts": metrics.attempts,
        "successful_eat_attempts": metrics.successful,
        "partial_bites": metrics.partial_bites,
        "no_op_attempts": metrics.noop,
        "consumed_biomass_total": metrics.consumed,
        "growth_biomass_added": metrics.growth_added,
        "regeneration_biomass_added": metrics.regen_b,
        "regeneration_tissue_added": metrics.regen_t,
        "growth_invocations": metrics.growth_inv,
        "positive_growth_invocations": metrics.growth_pos,
        "regeneration_invocations": metrics.regen_inv,
        "regeneration_segment_ops": metrics.regen_seg,
        "new_segments": metrics.new_segments,
        "new_segment_tissue": metrics.new_tissue,
        "suitable_ticks": metrics.suitable,
        "removed_zero_segments": metrics.removed_zero,
        "removed_zero_tissue": metrics.removed_zero_tissue,
        "max_unallocated": metrics.max_u,
        "avg_unallocated": metrics.avg_u,
        "max_biomass_tick": max_tick,
        "last": last,
    }


def all_consumers(bite: int):
    rows = []
    for species in ("A", "B"):
        for organisms in (1, 4, 8):
            for interval in (5, 10, 15):
                for start in (0, 500):
                    for policy in ("stem", "leaf", "uniform"):
                        rows.append(run(species, organisms, interval, start,
                                        policy, bite))
    return rows


def focus_variants():
    rows = []
    for species in ("A", "B"):
        for organisms in (1, 4, 8):
            for interval in (5, 10, 15):
                for start in (0, 500):
                    for leaf_mode in ("fixed", "same_kind", "any_edible"):
                        rows.append(run(species, organisms, interval, start,
                                        "leaf", 250, leaf_mode=leaf_mode))
    return rows


def lifecycle_comparison():
    rows = []
    for species in ("A", "B"):
        for organisms in (1, 4, 8):
            for interval in (5, 10, 15):
                for start in (0, 500):
                    for lifecycle in ("compact", "stable"):
                        rows.append(run(species, organisms, interval, start,
                                        "uniform", 250, lifecycle=lifecycle))
    return rows


def no_consumers():
    rows = []
    for species in ("A", "B"):
        for start in (0, 500):
            for free_mode, free_tick in (("always", 0), ("never", 0),
                                         ("from", 30000)):
                rows.append(run(species, 0, 1, start, "uniform", 250,
                                free_mode=free_mode, free_tick=free_tick))
    return rows


def free_consumers():
    rows = []
    for species in ("A", "B"):
        for start in (0, 500):
            for interval in (5, 10, 15):
                for policy in ("stem", "leaf", "uniform"):
                    for free_mode, free_tick in (("never", 0), ("from", 30000)):
                        rows.append(run(species, 1, interval, start, policy, 250,
                                        free_mode=free_mode,
                                        free_tick=free_tick))
    return rows


def write_csv(name: str, rows) -> str:
    os.makedirs(OUTDIR, exist_ok=True)
    path = os.path.join(OUTDIR, name)
    with open(path, "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=[k for k in rows[0] if k != "last"])
        writer.writeheader()
        for row in rows:
            writer.writerow({k: v for k, v in row.items() if k != "last"})
    return path


def main() -> None:
    import sys
    if "--all" in sys.argv:
        for bite in (250, 500):
            rows = all_consumers(bite)
            path = write_csv(f"consumers_bite{bite}.csv", rows)
            dead = sum(r["outcome"] == "dead" for r in rows)
            print(f"bite={bite} rows={len(rows)} dead={dead} alive={len(rows)-dead} -> {path}")
    elif "--focus" in sys.argv:
        print(write_csv("focus_variants.csv", focus_variants()))
    elif "--lifecycle" in sys.argv:
        print(write_csv("uniform_lifecycle.csv", lifecycle_comparison()))
    elif "--noorg" in sys.argv:
        print(write_csv("no_consumers.csv", no_consumers()))
    elif "--free" in sys.argv:
        print(write_csv("free_consumers.csv", free_consumers()))
    else:
        print("suitable_count", sum(1 for t in range(6000) if suitable(t)))
        print(run("A", 1, 5, 500, "uniform"))
        print(run("B", 1, 5, 500, "uniform"))


if __name__ == "__main__":
    main()
