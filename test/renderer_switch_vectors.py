#!/usr/bin/env python3
"""Standalone deterministic renderer-toggle test vector generator and verifier."""

from dataclasses import dataclass
from typing import List, Sequence, Tuple

MAX_TICK = 4096
TOTAL_TOGGLES = 100
DEFAULT_SEED = 0x444C333041000001  # "DL30A\x00\x00\x01"
INITIAL_PRESENTATION = "classic"
ANCHOR_TICKS: Tuple[int, ...] = (
    255, 256, 257,
    1023, 1024, 1025,
    2047, 2048, 2049,
    4095, 4096,
)


@dataclass(frozen=True)
class ToggleVector:
    index: int
    tick: int
    expected_before: str
    expected_after: str


@dataclass(frozen=True)
class ObservedToggle:
    tick: int
    presentation: str


def _lcg_next(state: int) -> int:
    """64-bit integer LCG (isolated from any game RNG)."""
    return (state * 6364136223846793005 + 1442695040888963407) & 0xFFFFFFFFFFFFFFFF


def generate_schedule(seed: int = DEFAULT_SEED) -> List[ToggleVector]:
    """Generate 100 distinct toggle ticks in 1..4096 with required boundary anchors."""
    ticks = set(ANCHOR_TICKS)
    state = seed & 0xFFFFFFFFFFFFFFFF

    while len(ticks) < TOTAL_TOGGLES:
        state = _lcg_next(state)
        candidate = 1 + ((state >> 32) % MAX_TICK)
        ticks.add(candidate)

    ordered_ticks = sorted(ticks)
    schedule: List[ToggleVector] = []
    current = INITIAL_PRESENTATION

    for idx, tick in enumerate(ordered_ticks):
        nxt = "enhanced" if current == "classic" else "classic"
        schedule.append(
            ToggleVector(
                index=idx,
                tick=tick,
                expected_before=current,
                expected_after=nxt,
            )
        )
        current = nxt

    return schedule


def check_schedule_invariants(schedule: Sequence[ToggleVector]) -> List[str]:
    """Validate structural invariants of the generated schedule itself."""
    errors: List[str] = []

    if len(schedule) != TOTAL_TOGGLES:
        errors.append(f"expected {TOTAL_TOGGLES} toggles, got {len(schedule)}")

    prev_tick = 0
    seen_ticks = set()
    expected_mode = INITIAL_PRESENTATION

    for idx, item in enumerate(schedule):
        if item.index != idx:
            errors.append(f"index mismatch at {idx}: got {item.index}")
        if item.tick < 1 or item.tick > MAX_TICK:
            errors.append(f"tick out of range 1..{MAX_TICK}: {item.tick}")
        if item.tick <= prev_tick:
            errors.append(f"ticks not strictly increasing at {idx}: {prev_tick} -> {item.tick}")
        if item.tick in seen_ticks:
            errors.append(f"duplicate tick: {item.tick}")

        seen_ticks.add(item.tick)
        prev_tick = item.tick

        next_mode = "enhanced" if expected_mode == "classic" else "classic"
        if item.expected_before != expected_mode or item.expected_after != next_mode:
            errors.append(
                f"parity error at {idx}: expected {expected_mode}->{next_mode}, "
                f"got {item.expected_before}->{item.expected_after}"
            )
        expected_mode = next_mode

    missing_anchors = [t for t in ANCHOR_TICKS if t not in seen_ticks]
    if missing_anchors:
        errors.append(f"missing anchor ticks: {missing_anchors}")

    return errors


def verify_observed_trace(
    schedule: Sequence[ToggleVector],
    observed: Sequence[ObservedToggle],
) -> List[str]:
    """Verify an observed toggle trace against the schedule and alternation invariants."""
    errors: List[str] = []

    if len(observed) != len(schedule):
        errors.append(
            f"toggle count mismatch: expected {len(schedule)}, got {len(observed)}"
        )

    prev_tick = 0
    expected_mode = INITIAL_PRESENTATION

    for idx, obs in enumerate(observed):
        if obs.tick < 1 or obs.tick > MAX_TICK:
            errors.append(f"observed tick out of range at {idx}: {obs.tick}")
        if obs.tick <= prev_tick:
            errors.append(
                f"observed tick not strictly increasing at {idx}: {prev_tick} -> {obs.tick}"
            )
        prev_tick = obs.tick

        expected_mode = "enhanced" if expected_mode == "classic" else "classic"
        if obs.presentation != expected_mode:
            errors.append(
                f"presentation mismatch at {idx} (tick {obs.tick}): "
                f"expected {expected_mode}, got {obs.presentation}"
            )

        if idx < len(schedule):
            sched = schedule[idx]
            if obs.tick != sched.tick:
                errors.append(
                    f"wrong tick at {idx}: expected {sched.tick}, got {obs.tick}"
                )
            if obs.presentation != sched.expected_after:
                errors.append(
                    f"schedule presentation mismatch at {idx}: "
                    f"expected {sched.expected_after}, got {obs.presentation}"
                )

    return errors


def run_negative_tests(schedule: Sequence[ToggleVector]) -> List[Tuple[str, List[str]]]:
    """Exercise missed toggle, double toggle, and wrong tick detection without asserts."""
    baseline = [ObservedToggle(tick=v.tick, presentation=v.expected_after) for v in schedule]
    results: List[Tuple[str, List[str]]] = []

    # 1. Missed toggle: drop one scheduled toggle
    missed = baseline[:10] + baseline[11:]
    missed_errors = verify_observed_trace(schedule, missed)
    if not missed_errors:
        raise RuntimeError("negative test failed: missed toggle was not detected")
    results.append(("missed_toggle", missed_errors))

    # 2. Double toggle: duplicate an event at the same tick with flipped presentation
    dup_source = baseline[20]
    flipped = "classic" if dup_source.presentation == "enhanced" else "enhanced"
    doubled = (
        baseline[:21]
        + [ObservedToggle(tick=dup_source.tick, presentation=flipped)]
        + baseline[21:]
    )
    doubled_errors = verify_observed_trace(schedule, doubled)
    if not doubled_errors:
        raise RuntimeError("negative test failed: double toggle was not detected")
    results.append(("double_toggle", doubled_errors))

    # 3. Wrong tick: shift a toggle tick by +1 (or -1 if at terminal tick)
    target = baseline[30]
    shifted_tick = target.tick - 1 if target.tick == MAX_TICK else target.tick + 1
    wrong_tick = (
        baseline[:30]
        + [ObservedToggle(tick=shifted_tick, presentation=target.presentation)]
        + baseline[31:]
    )
    wrong_tick_errors = verify_observed_trace(schedule, wrong_tick)
    if not wrong_tick_errors:
        raise RuntimeError("negative test failed: wrong tick was not detected")
    results.append(("wrong_tick", wrong_tick_errors))

    return results


def main() -> None:
    schedule = generate_schedule()
    sched_errors = check_schedule_invariants(schedule)
    if sched_errors:
        raise RuntimeError(f"schedule invariant failure: {sched_errors}")

    baseline = [ObservedToggle(tick=v.tick, presentation=v.expected_after) for v in schedule]
    trace_errors = verify_observed_trace(schedule, baseline)
    if trace_errors:
        raise RuntimeError(f"baseline trace failure: {trace_errors}")

    neg_results = run_negative_tests(schedule)
    print(f"Generated {len(schedule)} toggles; terminal tick={schedule[-1].tick}")
    for name, errs in neg_results:
        print(f"Negative test '{name}' caught {len(errs)} error(s): {errs[0]}")


if __name__ == "__main__":
    main()
