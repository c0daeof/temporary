#!/usr/bin/env python3
"""M1-REF-2.0 analytical reference model for Stage 05-B.4.5.

Integer-only. Not part of Core build.
"""
from __future__ import annotations

import csv
import os
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

OUTDIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "results")
WIDTH = 16
HEIGHT = 16
MAX_SEGMENTS = 8


def idx(x: int, y: int, width: int = WIDTH) -> int:
    return y * width + x


@dataclass
class Seg:
    kind: str
    tissue: int
    cell: int
    cap: int


@dataclass
class Plant:
    slot: int
    maxb: int
    maxt: int
    growth: int
    regen: int
    bio: int
    segs: List[Seg] = field(default_factory=list)
    active: bool = True

    def sumt(self) -> int:
        return sum(s.tissue for s in self.segs if s.kind != "R")

    def stems(self) -> List[Seg]:
        return [s for s in self.segs if s.kind == "S"]

    def leaves(self) -> List[Seg]:
        return [s for s in self.segs if s.kind == "L"]

    def root_count(self) -> int:
        return sum(1 for s in self.segs if s.kind == "R")

    def alive_plant(self) -> bool:
        return self.root_count() >= 1 and len(self.stems()) >= 1

    def invariants(self) -> None:
        assert 0 <= self.bio <= self.maxb
        assert self.sumt() <= self.bio
        for s in self.segs:
            if s.kind == "R":
                assert s.tissue == 0
            else:
                assert 0 <= s.tissue <= s.cap <= self.maxt
        assert len({s.cell for s in self.segs}) == len(self.segs)


class World:
    def __init__(self, width: int = WIDTH, height: int = HEIGHT):
        self.width = width
        self.height = height
        self.cells: Dict[int, Plant] = {}

    def in_bounds(self, cell: int) -> bool:
        return 0 <= cell < self.width * self.height

    def add_plant(self, plant: Plant) -> None:
        assert plant.active
        for s in plant.segs:
            assert self.in_bounds(s.cell)
            assert s.cell not in self.cells, ("overlap", s.cell, self.cells[s.cell].slot)
            self.cells[s.cell] = plant

    def release(self, seg: Seg, plant: Plant) -> None:
        assert self.cells.get(seg.cell) is plant
        del self.cells[seg.cell]

    def neighbor_cells(self, plant: Plant) -> List[int]:
        result = set()
        for s in plant.segs:
            x = s.cell % self.width
            y = s.cell // self.width
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    if dx == 0 and dy == 0:
                        continue
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < self.width and 0 <= ny < self.height:
                        result.add(idx(nx, ny, self.width))
        return sorted(result)


@dataclass
class Stats:
    initial_bio: int = 0
    initial_tissue: int = 0
    growth_added: int = 0
    regen_b: int = 0
    regen_t: int = 0
    consumed: int = 0
    discarded_bio: int = 0
    discarded_tissue: int = 0
    removed_zero_tissue: int = 0
    new_tissue: int = 0
    growth_inv: int = 0
    growth_pos: int = 0
    regen_inv: int = 0
    regen_seg: int = 0
    new_segments: int = 0
    handled_plants: int = 0
    remove_zero_segments: int = 0
    process_count: Dict[int, int] = field(default_factory=dict)


def total_bio(plants: List[Plant]) -> int:
    return sum(p.bio for p in plants if p.active)


def total_tissue(plants: List[Plant]) -> int:
    return sum(p.sumt() for p in plants if p.active)


def check_mass(plants: List[Plant], stats: Stats) -> None:
    assert stats.initial_bio + stats.growth_added + stats.regen_b \
        - stats.consumed - stats.discarded_bio == total_bio(plants)
    assert stats.initial_tissue + stats.regen_t + stats.new_tissue \
        - stats.consumed - stats.removed_zero_tissue - stats.discarded_tissue \
        == total_tissue(plants)


def damage(plant: Plant, seg_index: int, amount: int, stats: Stats,
           all_plants: Optional[List[Plant]] = None) -> int:
    assert plant.active and 0 <= seg_index < len(plant.segs)
    s = plant.segs[seg_index]
    assert s.kind in ("S", "L")
    actual = min(amount, s.tissue, plant.bio)
    s.tissue -= actual
    plant.bio -= actual
    stats.consumed += actual
    plant.invariants()
    check_mass([plant] if all_plants is None else all_plants, stats)
    return actual


def remove_zero(world: World, plant: Plant, stats: Stats, all_plants: List[Plant]) -> None:
    kept = []
    for s in plant.segs:
        if s.kind in ("S", "L") and s.tissue == 0:
            world.release(s, plant)
            stats.remove_zero_segments += 1
        else:
            kept.append(s)
    plant.segs = kept
    plant.invariants()
    check_mass(all_plants, stats)


def discard_dead(world: World, plant: Plant, stats: Stats, all_plants: List[Plant]) -> None:
    stats.discarded_tissue += plant.sumt()
    stats.discarded_bio += plant.bio
    for s in plant.segs:
        world.release(s, plant)
    plant.segs.clear()
    plant.bio = 0
    plant.active = False
    post_death_invariants(world, plant)
    check_mass(all_plants, stats)


def post_death_invariants(world: World, plant: Plant) -> None:
    assert not plant.active
    assert plant.bio == 0
    assert plant.sumt() == 0
    assert len(plant.segs) == 0
    assert plant.root_count() == 0
    assert len(plant.stems()) == 0 and len(plant.leaves()) == 0
    assert all(owner is not plant for owner in world.cells.values())


def choose_cell(world: World, plant: Plant) -> Optional[int]:
    for cell in world.neighbor_cells(plant):
        if cell not in world.cells:
            return cell
    return None


def regenerate(world: World, plant: Plant, stats: Stats, all_plants: List[Plant]) -> None:
    stats.regen_inv += 1
    budget = plant.regen
    order = ([s for s in plant.segs if s.kind == "S"] +
             [s for s in plant.segs if s.kind == "L"])
    for seg in order:
        if seg.tissue >= seg.cap:
            continue
        if budget <= 0:
            break
        add = min(budget, seg.cap - seg.tissue, plant.maxb - plant.bio)
        if add > 0:
            seg.tissue += add
            plant.bio += add
            budget -= add
            stats.regen_seg += 1
            stats.regen_t += add
            stats.regen_b += add
        if seg.tissue < seg.cap:
            break
    plant.invariants()
    check_mass(all_plants, stats)
    # Growth is deliberately not run in this tick.


def grow(world: World, plant: Plant, stats: Stats, all_plants: List[Plant]) -> None:
    stats.growth_inv += 1
    new_bio = min(plant.growth, plant.maxb - plant.bio)
    plant.bio += new_bio
    stats.growth_added += new_bio
    if new_bio > 0:
        stats.growth_pos += 1
    reserve = plant.bio - plant.sumt()
    if len(plant.segs) < MAX_SEGMENTS and reserve >= plant.maxt:
        cell = choose_cell(world, plant)
        if cell is not None:
            kind = "S" if len(plant.stems()) < 2 and len(plant.leaves()) >= 2 else "L"
            plant.segs.append(Seg(kind, plant.maxt, cell, plant.maxt))
            world.cells[cell] = plant
            stats.new_segments += 1
            stats.new_tissue += plant.maxt
    plant.invariants()
    check_mass(all_plants, stats)


def process(world: World, plants: List[Plant], stats: Stats, suitable: bool = True) -> None:
    seen = set()
    for plant in sorted(plants, key=lambda p: p.slot):
        if not plant.active:
            continue
        assert plant.slot not in seen, ("plant processed twice in one Flora pass", plant.slot)
        seen.add(plant.slot)
        stats.process_count[plant.slot] = stats.process_count.get(plant.slot, 0) + 1
        remove_zero(world, plant, stats, plants)
        if not plant.alive_plant():
            discard_dead(world, plant, stats, plants)
            continue
        if not suitable:
            continue
        stats.handled_plants += 1
        if any(s.kind in ("S", "L") and s.tissue < s.cap for s in plant.segs):
            regenerate(world, plant, stats, plants)
        else:
            grow(world, plant, stats, plants)
        plant.invariants()
        check_mass(plants, stats)
    assert stats.initial_bio + stats.growth_added + stats.regen_b - stats.consumed \
        - stats.discarded_bio == total_bio(plants)
    assert stats.initial_tissue + stats.regen_t + stats.new_tissue - stats.consumed \
        - stats.removed_zero_tissue - stats.discarded_tissue == total_tissue(plants)


def make_plant(slot: int, specs: List[Tuple[str, int, int]], bio: Optional[int] = None,
               maxb: int = 1000, maxt: int = 500, growth: int = 0,
               regen: int = 0) -> Plant:
    segs = [Seg(kind, tissue, cell, 0 if kind == "R" else maxt)
            for kind, tissue, cell in specs]
    plant = Plant(slot, maxb, maxt, growth, regen,
                  sum(s.tissue for s in segs if s.kind != "R") if bio is None else bio,
                  segs)
    plant.invariants()
    return plant


def setup(specs: List[Tuple[int, List[Tuple[str, int, int]], int]], width: int = WIDTH,
          height: int = HEIGHT, maxb: int = 1000, maxt: int = 500,
          growth: int = 0, regen: int = 0, bio: Optional[int] = None):
    world = World(width, height)
    plants = []
    for slot, seg_specs, this_bio in specs:
        p = make_plant(slot, seg_specs, this_bio, maxb, maxt, growth, regen)
        world.add_plant(p)
        plants.append(p)
    stats = Stats(initial_bio=sum(p.bio for p in plants),
                  initial_tissue=sum(p.sumt() for p in plants))
    return world, plants, stats


def one_plant(seg_specs, bio=None, maxb=1000, maxt=500, growth=0, regen=0,
              width=WIDTH, height=HEIGHT):
    return setup([(0, seg_specs, bio if bio is not None else sum(t for k, t, c in seg_specs if k != "R"))],
                 width, height, maxb, maxt, growth, regen)


def row(name: str, stats: Stats, plants: List[Plant], world: World,
        ok: bool = True, checks: str = "", kind: str = "scenario"):
    return {
        "test": name,
        "kind": kind,
        "checks": checks,
        "ok": int(ok),
        "initial_bio": stats.initial_bio,
        "initial_tissue": stats.initial_tissue,
        "growth_added": stats.growth_added,
        "regen_bio": stats.regen_b,
        "regen_tissue": stats.regen_t,
        "consumed": stats.consumed,
        "discarded_bio": stats.discarded_bio,
        "discarded_tissue": stats.discarded_tissue,
        "new_tissue": stats.new_tissue,
        "growth_inv": stats.growth_inv,
        "growth_pos": stats.growth_pos,
        "regen_inv": stats.regen_inv,
        "regen_seg": stats.regen_seg,
        "new_segments": stats.new_segments,
        "active_plants": sum(1 for p in plants if p.active),
        "occupancy": len(world.cells),
        "final_bio": total_bio(plants),
        "final_tissue": total_tissue(plants),
        "process_counts": ";".join(f"{k}:{v}" for k,v in sorted(stats.process_count.items())),
    }


def main() -> None:
    os.makedirs(OUTDIR, exist_ok=True)
    rows = []

    # 1: full restore one Stem
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3))],
                          bio=100, maxb=1000, maxt=500, regen=500)
    process(w, ps, st)
    assert ps[0].segs[1].tissue == 500 and ps[0].bio == 500
    assert st.growth_inv == 0 and st.regen_b == 400 and st.regen_t == 400
    rows.append(row("1_full_restore_one_stem", st, ps, w))

    # 2: full restore two Stems
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3)),
                           ("S", 100, idx(1, 3))], bio=200, maxb=1000, maxt=500,
                          regen=800)
    process(w, ps, st)
    assert [s.tissue for s in ps[0].stems()] == [500, 500]
    assert st.regen_b == st.regen_t == 800
    rows.append(row("2_full_restore_two_stems", st, ps, w))

    # 3: Stem-first then Leaf, full restored
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3)),
                           ("L", 100, idx(1, 3))], bio=200, maxb=1000, maxt=500,
                          regen=800)
    process(w, ps, st)
    assert ps[0].segs[1].tissue == 500 and ps[0].segs[2].tissue == 500
    assert st.regen_b == st.regen_t == 800
    rows.append(row("3_multiple_stem_leaf_priority", st, ps, w))

    # 4: partial first Stem stops processing
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3)),
                           ("S", 100, idx(1, 3))], bio=900, maxb=1000, maxt=500,
                          regen=300)
    process(w, ps, st)
    assert ps[0].segs[1].tissue == 200 and ps[0].segs[2].tissue == 100
    assert st.regen_t == 100
    rows.append(row("4_partial_first_stem_stop", st, ps, w,
                    checks="first Stem partial at biomass headroom; later Stem untouched"
                    ))

    # 5: zero regen
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3))],
                          bio=100, maxb=1000, maxt=500, regen=0)
    process(w, ps, st)
    assert ps[0].segs[1].tissue == 100 and st.regen_inv == 1 and st.growth_inv == 0
    rows.append(row("5_zero_regen", st, ps, w))

    # 6: zero biomass headroom
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3))],
                          bio=1000, maxb=1000, maxt=500, regen=500)
    process(w, ps, st)
    assert ps[0].segs[1].tissue == 100 and st.regen_inv == 1 and st.growth_inv == 0
    rows.append(row("6_zero_bio_headroom", st, ps, w))

    # 7: biomass=max with reserve but damage
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3))],
                          bio=1000, maxb=1000, maxt=500, regen=500)
    process(w, ps, st)
    assert ps[0].bio == 1000 and ps[0].segs[1].tissue == 100
    rows.append(row("7_max_bio_with_reserve", st, ps, w))

    # 8: full restore, no Growth same tick
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3)),
                           ("L", 100, idx(1, 3))], bio=200, maxb=2000, maxt=500,
                          regen=800, growth=100)
    process(w, ps, st)
    assert st.growth_inv == 0 and st.new_segments == 0
    assert ps[0].segs[1].tissue == 500 and ps[0].segs[2].tissue == 500
    rows.append(row("8_full_restore_no_growth_same_tick", st, ps, w))

    # 9: independent full plant allows Growth on next suitable Flora tick
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3)),
                           ("L", 500, idx(1, 3))], bio=1000, maxb=2000,
                          maxt=500, growth=100, regen=100)
    process(w, ps, st)
    assert st.growth_inv == 1 and st.regen_inv == 0
    rows.append(row("9_growth_after_full_state", st, ps, w,
                    checks="full undamaged plant runs Growth, not Regeneration"))

    # 10: Regeneration does not consume Growth reserve
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 100, idx(2, 3))],
                          bio=200, maxb=1000, maxt=500, regen=100)
    reserve_before = ps[0].bio - ps[0].sumt()
    process(w, ps, st)
    assert ps[0].bio - ps[0].sumt() == reserve_before
    assert st.regen_t == st.regen_b
    rows.append(row("10_regen_reserve_independence_add_equal", st, ps, w,
                    checks="regen does not use reserve; add_t==add_b"))

    # 12: zero reserve accumulates
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=500, maxb=2000, maxt=500, growth=50)
    process(w, ps, st)
    assert st.new_segments == 0 and ps[0].bio == 550
    rows.append(row("12_zero_reserve_accumulate", st, ps, w))

    # 13: threshold reached in current tick
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=500, maxb=2000, maxt=500, growth=500)
    process(w, ps, st)
    assert st.new_segments == 1 and ps[0].bio == 1000
    rows.append(row("13_threshold_same_tick", st, ps, w))

    # 15: growth_rate=0, reserve sufficient
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=1000, maxb=2000, maxt=500, growth=0)
    process(w, ps, st)
    assert st.new_segments == 1 and ps[0].bio == 1000
    rows.append(row("15_zero_growth_with_reserve", st, ps, w))

    # 16: biomass=max, reserve sufficient
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=1000, maxb=1000, maxt=500, growth=0)
    process(w, ps, st)
    assert st.new_segments == 1 and ps[0].bio == 1000
    rows.append(row("16_max_bio_reserve_segment", st, ps, w))

    # 17: insufficient reserve
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=500, maxb=1000, maxt=500, growth=100)
    process(w, ps, st)
    assert st.new_segments == 0 and ps[0].bio == 600
    rows.append(row("17_insufficient_reserve", st, ps, w))

    # 18: no free adjacent cell
    w, ps, st = setup([(0, [("R", 0, 0), ("S", 500, 1)], 500),
                      (1, [("R", 0, 2), ("S", 500, 3)], 500)],
                     width=2, height=2, maxb=2000, maxt=500, growth=500)
    process(w, ps, st)
    assert st.new_segments == 0 and ps[0].bio == 1000
    rows.append(row("18_no_free_cell", st, ps, w))

    # 19/26: cell freed by earlier plant used by later plant in same Flora
    w, ps, st = setup([
        (0, [("R", 0, idx(0, 0, 4)), ("S", 500, idx(0, 1, 4)),
             ("L", 0, idx(2, 2, 4)), ("L", 500, idx(2, 1, 4)),
             ("L", 500, idx(2, 3, 4)), ("L", 500, idx(3, 1, 4))], 2000),
        (1, [("R", 0, idx(3, 2, 4)), ("S", 500, idx(3, 3, 4))], 1000),
    ], width=4, height=4, maxb=4000, maxt=500, growth=0)
    process(w, ps, st)
    p1_new = [s for s in ps[1].segs if s.kind == "L"]
    assert p1_new and p1_new[0].cell == idx(2, 2, 4)
    rows.append(row("19_freed_cell_used_same_flora", st, ps, w,
                    checks="later plant uses freed cell same Flora"))

    # 20: one new segment per Growth tick
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=1500, maxb=4000, maxt=500, growth=0)
    process(w, ps, st)
    assert st.new_segments == 1 and len(ps[0].segs) == 3
    rows.append(row("20_one_new_segment_per_tick", st, ps, w))

    # 21: max 8 active segments
    w, ps, st = one_plant([
        ("R", 0, idx(0, 0)), ("S", 500, idx(0, 1)), ("L", 500, idx(1, 1)),
        ("L", 500, idx(1, 0)), ("L", 500, idx(2, 0)), ("L", 500, idx(2, 1)),
        ("L", 500, idx(2, 2)), ("L", 500, idx(1, 2))],
        bio=4000, maxb=5000, maxt=500, growth=0)
    process(w, ps, st)
    assert len(ps[0].segs) == 8 and st.new_segments == 0
    rows.append(row("21_max_eight_segments", st, ps, w))

    # 22: type selection
    w, ps, st = one_plant([("R", 0, idx(0, 0)), ("S", 500, idx(0, 1)),
                           ("L", 500, idx(1, 1)), ("L", 500, idx(1, 0))],
                          bio=2500, maxb=3000, maxt=500, growth=0)
    process(w, ps, st)
    assert ps[0].segs[-1].kind == "S"
    rows.append(row("22_new_segment_type", st, ps, w))

    # 23: minimum cell_index among candidates
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                          bio=1000, maxb=2000, maxt=500, growth=0)
    candidates_before = [c for c in w.neighbor_cells(ps[0]) if c not in w.cells]
    process(w, ps, st)
    new = ps[0].segs[-1]
    assert new.cell == min(candidates_before)
    rows.append(row("23_min_cell_candidate", st, ps, w))

    # 24: duplicate candidates from multiple segments are unique
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3)),
                           ("L", 500, idx(3, 2))], bio=1500, maxb=3000,
                          maxt=500, growth=0)
    process(w, ps, st)
    assert len({s.cell for s in ps[0].segs}) == len(ps[0].segs)
    rows.append(row("24_duplicate_candidates_unique", st, ps, w))

    # 25: two plants claim same cell; first wins
    w, ps, st = setup([
        (0, [("R", 0, idx(0, 0, 3)), ("S", 500, idx(0, 1, 3))], 1000),
        (1, [("R", 0, idx(2, 0, 3)), ("S", 500, idx(2, 1, 3))], 1000),
    ], width=3, height=3, maxb=3000, maxt=500, growth=0)
    process(w, ps, st)
    new0 = ps[0].segs[-1].cell
    new1 = ps[1].segs[-1].cell
    assert new0 == idx(1, 0, 3) and new1 != new0
    rows.append(row("25_two_plants_same_cell", st, ps, w))

    # 27: independent no-reprocess scenario
    w, ps, st = setup([
        (1, [("R", 0, idx(0, 0, 3)), ("S", 500, idx(0, 1, 3))], 1000),
        (0, [("R", 0, idx(2, 0, 3)), ("S", 500, idx(2, 1, 3))], 1000),
    ], width=3, height=3, maxb=3000, maxt=500, growth=0)
    process(w, ps, st)
    assert st.process_count.get(0) == 1 and st.process_count.get(1) == 1
    rows.append(row("27_no_reprocess_per_slot", st, ps, w,
                    checks="each Registry slot processed exactly once per Flora pass"))

    # 28: registry order, not list order
    # Input list is deliberately reversed: slot 1 first, slot 0 second.
    w, ps, st = setup([
        (1, [("R", 0, idx(0, 0, 3)), ("S", 500, idx(0, 1, 3))], 1000),
        (0, [("R", 0, idx(2, 0, 3)), ("S", 500, idx(2, 1, 3))], 1000),
    ], width=3, height=3, maxb=3000, maxt=500, growth=0)
    process(w, ps, st)
    p0 = next(p for p in ps if p.slot == 0)
    p1 = next(p for p in ps if p.slot == 1)
    assert p0.segs[-1].cell == idx(1, 0, 3)
    assert p1.segs[-1].cell != idx(1, 0, 3)
    assert st.process_count.get(0) == 1 and st.process_count.get(1) == 1
    rows.append(row("28_registry_order_reversed_input", st, ps, w,
                    checks="slot 0 wins same-cell conflict despite reversed input list"))

    # Registry duplicate slot must be rejected by the reference pass guard
    w, ps, st = setup([
        (0, [("R", 0, idx(0, 0, 3)), ("S", 500, idx(0, 1, 3))], 1000),
        (0, [("R", 0, idx(2, 0, 3)), ("S", 500, idx(2, 1, 3))], 1000),
    ], width=3, height=3, maxb=3000, maxt=500, growth=0)
    try:
        process(w, ps, st)
    except AssertionError as exc:
        assert "processed twice in one Flora pass" in str(exc)
    else:
        raise AssertionError("duplicate Registry slot was not rejected")
    assert st.process_count.get(0) == 1
    rows.append(row("registry_duplicate_slot_rejected", st, ps, w,
                    checks="duplicate Registry slot raises expected AssertionError; first plant processed once"))

    # 29: deterministic repeat without RNG
    def run_once():
        ww, pp, ss = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3))],
                               bio=1000, maxb=2000, maxt=500, growth=0)
        process(ww, pp, ss)
        state = (pp[0].bio, pp[0].active,
                 [(s.kind, s.tissue, s.cell) for s in pp[0].segs])
        return state, ss, pp, ww
    state_a, st_a, ps_a, w_a = run_once()
    state_b, st_b, ps_b, w_b = run_once()
    assert state_a == state_b
    rows.append(row("29_deterministic_no_rng", st_b, ps_b, w_b,
                    checks="own fixture; biomass, active, segment (kind,tissue,cell) equal across reruns"))

    # 30: zero Leaf removal preserves plant
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3)),
                           ("L", 0, idx(1, 3))], bio=500, maxb=1000, maxt=500)
    process(w, ps, st)
    assert ps[0].active and len(ps[0].leaves()) == 0 and len(ps[0].stems()) == 1
    rows.append(row("30_zero_leaf_preserves_plant", st, ps, w))

    # 31/32/33/34/36: last Stem death, discard, overlay occupancy, mass
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 0, idx(2, 3)),
                           ("L", 400, idx(1, 3))], bio=400, maxb=1000, maxt=500)
    process(w, ps, st)
    assert not ps[0].active and len(w.cells) == 0
    assert st.discarded_bio == 400 and st.discarded_tissue == 400
    assert len(ps[0].segs) == 0 and len(w.cells) == 0
    rows.append(row("31_last_stem_death_cleanup_discard_mass", st, ps, w,
                    checks="death removes remaining segments; occupancy 0; discard 400/400; mass balance"))


    # Independent no-process-after-death scenario
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 0, idx(2, 3)),
                           ("L", 400, idx(1, 3))], bio=400, maxb=1000, maxt=500)
    process(w, ps, st)
    assert not ps[0].active and len(w.cells) == 0
    before = (st.growth_inv, st.regen_inv, st.new_segments, ps[0].bio, ps[0].sumt())
    process(w, ps, st)
    assert (st.growth_inv, st.regen_inv, st.new_segments, ps[0].bio, ps[0].sumt()) == before
    rows.append(row("34_no_process_after_death", st, ps, w,
                    checks="dead plant performs no Growth/Regeneration in later pass"))

    # Unsuitable Environment
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 300, idx(2, 3)),
                           ("L", 400, idx(1, 3))], bio=700, maxb=1000,
                          maxt=500, growth=100, regen=100)
    before = (ps[0].bio, ps[0].sumt(), len(w.cells))
    process(w, ps, st, suitable=False)
    assert (ps[0].bio, ps[0].sumt(), len(w.cells)) == before
    assert st.growth_inv == 0 and st.regen_inv == 0 and st.new_segments == 0
    rows.append(row("32_unsuitable_environment", st, ps, w,
                    checks="no Growth/Regeneration; no mass change; occupancy unchanged"))

    # Consumption then Regeneration
    w, ps, st = one_plant([("R", 0, idx(2, 2)), ("S", 500, idx(2, 3)),
                           ("L", 500, idx(1, 3))], bio=1000, maxb=2000,
                          maxt=500, growth=0, regen=100)
    actual = damage(ps[0], 1, 100, st)
    assert actual == 100
    assert ps[0].segs[1].tissue == 400 and ps[0].bio == 900
    assert st.consumed == 100
    process(w, ps, st)
    assert ps[0].segs[1].tissue == 500 and ps[0].bio == 1000
    assert st.regen_inv == 1 and st.growth_inv == 0
    rows.append(row("33_consumption_then_regeneration", st, ps, w,
                    checks="damage actual 100; tissue/biomass -100; regen selected; Growth not run; mass balances"))

    path = os.path.join(OUTDIR, "scenarios.csv")
    if rows:
        with open(path, "w", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)
    print("wrote", path, "rows", len(rows))
    print("all assertions passed")


if __name__ == "__main__":
    main()
