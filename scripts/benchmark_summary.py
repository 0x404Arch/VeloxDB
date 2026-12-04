#!/usr/bin/env python3
"""Summarize redis-benchmark CSV files produced by scripts/benchmark.sh.

Reads ``<label>-P<pipeline>-run<run>.csv`` files from a results directory and
prints Markdown tables of median throughput and p99 latency.
"""

from __future__ import annotations

import argparse
import csv
import statistics
import sys
from pathlib import Path

TESTS = ("SET", "GET")
DB_LABELS = {
    "redis": "Redis",
    "velox": "VeloxDB (no fsync)",
    "velox-aof": "VeloxDB (AOF)",
}

def parse_results(run_dir: Path, runs: int, pipelines: list[int]) -> dict:
    data: dict[tuple[str, int, str], dict[str, list[float]]] = {}

    for pipeline in pipelines:
        for run in range(1, runs + 1):
            for label in DB_LABELS:
                path = run_dir / f"{label}-P{pipeline}-run{run}.csv"

                if not path.is_file():
                    continue

                with path.open(newline="") as handle:
                    for row in csv.DictReader(handle):
                        test = row.get("test", "")

                        if test not in TESTS:
                            continue

                        key = (label, pipeline, test)
                        bucket = data.setdefault(key, {"rps": [], "p99": []})
                        bucket["rps"].append(float(row["rps"]))
                        bucket["p99"].append(float(row["p99_latency_ms"]))

    return data


def median(values: list[float]) -> float:
    return statistics.median(values) if values else float("nan")


def ops(value: float) -> str:
    return f"{value:,.0f}" if value == value else "-"


def millis(value: float) -> str:
    return f"{value:.2f}" if value == value else "-"


def comparison_table(data: dict, pipelines: list[int], left: str, right: str) -> str:
    lines = [
        f"| Workload | {DB_LABELS[left]} ops/sec | {DB_LABELS[right]} ops/sec "
        f"| {DB_LABELS[left]} p99 (ms) | {DB_LABELS[right]} p99 (ms) |",
        "|---|---:|---:|---:|---:|",
    ]

    for pipeline in pipelines:
        for test in TESTS:
            l_bucket = data.get((left, pipeline, test), {"rps": [], "p99": []})
            r_bucket = data.get((right, pipeline, test), {"rps": [], "p99": []})
            lines.append(
                f"| {test}, `-P {pipeline}` "
                f"| {ops(median(l_bucket['rps']))} "
                f"| {ops(median(r_bucket['rps']))} "
                f"| {millis(median(l_bucket['p99']))} "
                f"| {millis(median(r_bucket['p99']))} |"
            )

    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run_dir", type=Path, help="directory containing redis-benchmark CSV files")
    parser.add_argument("--runs", type=int, default=3, help="number of measured runs per workload")
    parser.add_argument(
        "--pipelines",
        type=int,
        nargs="+",
        default=[1, 16],
        help="pipeline depths to summarize",
    )
    args = parser.parse_args()

    if not args.run_dir.is_dir():
        print(f"error: {args.run_dir} is not a directory", file=sys.stderr)
        return 1

    data = parse_results(args.run_dir, args.runs, args.pipelines)

    if not data:
        print(f"error: no benchmark CSV files found in {args.run_dir}", file=sys.stderr)
        return 1

    print(f"Median of {args.runs} run(s) per workload.")
    print()

    has_aof = any(label == "velox-aof" for label, _, _ in data)

    print("### Redis vs VeloxDB (AOF to /dev/null, no fsync)")
    print()
    print(comparison_table(data, args.pipelines, "redis", "velox"))
    print()

    if has_aof:
        print("### Persistence cost (VeloxDB, AOF everysec)")
        print()
        print(
            "| Workload | VeloxDB ops/sec | VeloxDB + AOF ops/sec "
            "| VeloxDB p99 (ms) | VeloxDB + AOF p99 (ms) |"
        )
        print("|---|---:|---:|---:|---:|")

        for pipeline in args.pipelines:
            for test in TESTS:
                plain = data.get(("velox", pipeline, test), {"rps": [], "p99": []})
                aof = data.get(("velox-aof", pipeline, test), {"rps": [], "p99": []})
                print(
                    f"| {test}, `-P {pipeline}` "
                    f"| {ops(median(plain['rps']))} "
                    f"| {ops(median(aof['rps']))} "
                    f"| {millis(median(plain['p99']))} "
                    f"| {millis(median(aof['p99']))} |"
                )

        print()

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
