from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
from collections import defaultdict, deque
from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parent.parent
ENGINE_ROOT = PROJECT_ROOT / "engine"
DEFAULT_BUILD_DIR = PROJECT_ROOT / "build"
ALGORITHMS = ("FIFO", "LRU", "OPTIMAL", "CLOCK")
_BUILD_ATTEMPTED = False
_BUILD_ERROR = ""
MAX_TIMELINE_CELLS = 250_000


def parse_references(text: str) -> list[int]:
    parts = text.replace(",", " ").split()
    if not parts:
        raise ValueError("Enter at least one page number.")
    try:
        references = [int(part, 10) for part in parts]
    except ValueError as error:
        raise ValueError("Page references must be whole numbers.") from error
    if any(page < 0 for page in references):
        raise ValueError("Page references cannot be negative.")
    if any(page > 18446744073709551615 for page in references):
        raise ValueError("Page references must fit in an unsigned 64-bit value.")
    if len(references) > 10000:
        raise ValueError("The desktop view supports up to 10,000 references at a time.")
    return references


def _validate_frame_count(frame_count: int) -> int:
    if isinstance(frame_count, bool):
        raise ValueError("Frame count must be a positive integer.")
    try:
        parsed = int(frame_count)
    except (TypeError, ValueError) as error:
        raise ValueError("Frame count must be a positive integer.") from error
    if parsed < 1 or parsed > 4096:
        raise ValueError("Frame count must be between 1 and 4,096.")
    return parsed


def _simulate_fifo(references: list[int], frame_count: int) -> dict:
    frames: list[int | None] = []
    next_victim = 0
    faults = 0
    steps = []
    for page in references:
        fault = page not in frames
        evicted = None
        reason = "page already resident"
        if fault:
            faults += 1
            if len(frames) < frame_count:
                frames.append(page)
                reason = "empty frame available"
            else:
                evicted = frames[next_victim]
                frames[next_victim] = page
                next_victim = (next_victim + 1) % frame_count
                reason = "oldest arrival (FIFO)"
        steps.append({
            "page": page,
            "frames": frames.copy(),
            "fault": fault,
            "evicted": evicted,
            "reason": reason,
        })
    return _result(steps, faults)


def _simulate_lru(references: list[int], frame_count: int) -> dict:
    frames: list[int | None] = []
    last_used: dict[int, int] = {}
    faults = 0
    steps = []
    for index, page in enumerate(references):
        fault = page not in frames
        evicted = None
        reason = "page already resident"
        if fault:
            faults += 1
            if len(frames) < frame_count:
                frames.append(page)
                reason = "empty frame available"
            else:
                victim = min(frames, key=lambda item: last_used[item])
                evicted = victim
                frames[frames.index(victim)] = page
                del last_used[victim]
                reason = "least recently used (LRU)"
        last_used[page] = index
        steps.append({
            "page": page,
            "frames": frames.copy(),
            "fault": fault,
            "evicted": evicted,
            "reason": reason,
        })
    return _result(steps, faults)


def _simulate_optimal(references: list[int], frame_count: int) -> dict:
    positions: dict[int, deque[int]] = defaultdict(deque)
    for index, page in enumerate(references):
        positions[page].append(index)
    frames: list[int | None] = []
    faults = 0
    steps = []
    for page in references:
        positions[page].popleft()
        fault = page not in frames
        evicted = None
        reason = "page already resident"
        if fault:
            faults += 1
            if len(frames) < frame_count:
                frames.append(page)
                reason = "empty frame available"
            else:
                def next_use(item: int | None) -> float:
                    future = positions[item] if item is not None else ()
                    return future[0] if future else float("inf")

                victim = max(frames, key=next_use)
                evicted = victim
                frames[frames.index(victim)] = page
                reason = "farthest next use (Optimal)"
        steps.append({
            "page": page,
            "frames": frames.copy(),
            "fault": fault,
            "evicted": evicted,
            "reason": reason,
        })
    return _result(steps, faults)


def _simulate_clock(references: list[int], frame_count: int) -> dict:
    frames: list[int | None] = [None] * frame_count
    referenced = [False] * frame_count
    hand = 0
    faults = 0
    steps = []
    for page in references:
        if page in frames:
            referenced[frames.index(page)] = True
            steps.append({
                "page": page,
                "frames": [item for item in frames if item is not None],
                "fault": False,
                "evicted": None,
                "reason": "page already resident",
            })
            continue

        faults += 1
        evicted = None
        if None in frames:
            target = frames.index(None)
            reason = "empty frame available"
        else:
            while referenced[hand]:
                referenced[hand] = False
                hand = (hand + 1) % frame_count
            target = hand
            hand = (hand + 1) % frame_count
            evicted = frames[target]
            reason = "reference bit cleared (Clock)"
        frames[target] = page
        referenced[target] = True
        steps.append({
            "page": page,
            "frames": [item for item in frames if item is not None],
            "fault": True,
            "evicted": evicted,
            "reason": reason,
        })
    return _result(steps, faults)


def _result(steps: list[dict], faults: int) -> dict:
    return {
        "accesses": len(steps),
        "hits": len(steps) - faults,
        "faults": faults,
        "evictions": sum(step["evicted"] is not None for step in steps),
        "elapsed_ms": 0.0,
        "steps": steps,
    }


def _engine_candidates() -> list[Path]:
    bundled_root = Path(getattr(sys, "_MEIPASS", PROJECT_ROOT))
    executable = "vm_gui.exe" if os.name == "nt" else "vm_gui"
    configured_dir = os.environ.get("VM_BUILD_DIR")
    build_dir = Path(configured_dir) if configured_dir else DEFAULT_BUILD_DIR
    candidates = [bundled_root / "engine" / executable, build_dir / executable]
    return candidates


def _build_engine() -> Path | None:
    global _BUILD_ATTEMPTED, _BUILD_ERROR
    if _BUILD_ATTEMPTED:
        return None
    _BUILD_ATTEMPTED = True
    compiler = shutil.which("gcc")
    if not compiler:
        _BUILD_ERROR = "The C engine is not built. The Python engine is active."
        return None

    configured_dir = os.environ.get("VM_BUILD_DIR")
    output_dir = Path(configured_dir) if configured_dir else DEFAULT_BUILD_DIR
    output_dir.mkdir(parents=True, exist_ok=True)
    output = output_dir / ("vm_gui.exe" if os.name == "nt" else "vm_gui")
    sources = [
        ENGINE_ROOT / "src" / "core" / "vm.c",
        ENGINE_ROOT / "src" / "algorithms" / "fifo.c",
        ENGINE_ROOT / "src" / "algorithms" / "lru.c",
        ENGINE_ROOT / "src" / "algorithms" / "optimal.c",
        ENGINE_ROOT / "src" / "algorithms" / "clock.c",
        ENGINE_ROOT / "src" / "gui_bridge.c",
    ]
    command = [
        compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Wpedantic",
        f"-I{ENGINE_ROOT / 'src'}", *(str(source) for source in sources), "-o", str(output),
    ]
    try:
        completed = subprocess.run(
            command, capture_output=True, text=True, encoding="utf-8",
            errors="replace", timeout=60, check=False,
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        _BUILD_ERROR = f"Could not build the C engine: {error}"
        return None
    if completed.returncode != 0:
        _BUILD_ERROR = completed.stderr.strip() or "The C engine build failed."
        return None
    return output


def native_engine_status() -> str:
    engine = next((path for path in _engine_candidates() if path.is_file()), None)
    if engine is None:
        engine = _build_engine()
    if engine is not None:
        return "C11 engine connected"
    detail = _BUILD_ERROR or "Python engine active"
    return detail.splitlines()[0][:140]


def _run_native(engine: Path, algorithm: str, references: list[int], frame_count: int) -> dict:
    completed = subprocess.run(
        [str(engine), "--algorithm", algorithm.lower(), "--frames", str(frame_count)],
        input=" ".join(str(page) for page in references), capture_output=True,
        text=True, encoding="utf-8", errors="replace", timeout=30, check=False,
    )
    if completed.returncode != 0:
        detail = completed.stderr.strip() or "The C engine could not run the simulation."
        raise RuntimeError(detail)
    payload = json.loads(completed.stdout)
    steps = [{
        "page": item["page"],
        "frames": item["frames"],
        "fault": not item["hit"],
        "evicted": item["evicted_page"],
        "reason": item["reason"],
    } for item in payload["steps"]]
    return {
        "accesses": payload["accesses"],
        "hits": payload["hits"],
        "faults": payload["faults"],
        "evictions": payload["evictions"],
        "elapsed_ms": payload["elapsed_ms"],
        "steps": steps,
    }


def run_simulation(algorithm: str, references: list[int], frame_count: int) -> dict:
    name = algorithm.strip().upper()
    if name not in ALGORITHMS:
        raise ValueError("Choose FIFO, LRU, OPTIMAL, or CLOCK.")
    frame_count = _validate_frame_count(frame_count)
    normalized = [int(page) for page in references]
    if not normalized:
        raise ValueError("Enter at least one page number.")
    if any(page < 0 or page > 18446744073709551615 for page in normalized):
        raise ValueError("Page references must be non-negative 64-bit integers.")
    if len(normalized) > MAX_TIMELINE_CELLS // frame_count:
        raise ValueError(
            "This simulation is too large to display. Use fewer references "
            "or fewer frames."
        )

    engine = next((path for path in _engine_candidates() if path.is_file()), None)
    if engine is None:
        engine = _build_engine()
    implementations = {
        "FIFO": _simulate_fifo,
        "LRU": _simulate_lru,
        "OPTIMAL": _simulate_optimal,
        "CLOCK": _simulate_clock,
    }
    result = (
        _run_native(engine, name, normalized, frame_count)
        if engine is not None
        else implementations[name](normalized, frame_count)
    )
    for step in result["steps"]:
        step["frames"] = [page for page in step["frames"] if page is not None]
    result["algorithm"] = name
    result["frame_count"] = frame_count
    result["hit_ratio"] = result["hits"] / len(normalized)
    return result
