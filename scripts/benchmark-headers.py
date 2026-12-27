"""Measure the cost of including ZeroErr in a clean serial C++ compilation."""

import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
PREVIOUS = "previous.hpp"
IMPL_SUFFIX = " + impl"
DEFAULT_HEADERS = ["zeroerr.h", "zeroerr.hpp"]
PUBLIC_HEADERS = DEFAULT_HEADERS + sorted(
    f"zeroerr/{path.name}" for path in (ROOT / "include/zeroerr").glob("*.h")
)
WORKLOAD = """#include <algorithm>
#include <numeric>
#include <vector>
{include}
int total_{index}(std::vector<int> values) {{
    std::sort(values.begin(), values.end());
    return std::accumulate(values.begin(), values.end(), 0);
}}
"""
MINIMAL = """{include}
int value_{index}() {{ return {index}; }}
"""


def positive(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be positive")
    return number


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=os.environ.get("CXX", "c++"))
    parser.add_argument("--std", choices=["17", "20"], default="17", help="C++ standard (default: 17)")
    parser.add_argument("--units", type=positive, default=5)
    parser.add_argument("--rounds", type=positive, default=3)
    parser.add_argument("--minimal", action="store_true", help="omit standard library workload")
    parser.add_argument("--json", type=Path, help="save raw batch times and summary")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--headers", nargs="+", metavar="HEADER", choices=PUBLIC_HEADERS,
                       help="measure each named header separately")
    group.add_argument("--all", action="store_true", help="measure all top-level public headers")
    group.add_argument("--single-header", action="store_true",
                       help="compare zeroerr.hpp with and without one implementation unit")
    parser.add_argument("--previous", type=Path,
                        help="compare a saved zeroerr.hpp with the current single header")
    args = parser.parse_args()
    if args.previous and (args.all or args.headers or not args.previous.is_file()):
        parser.error("--previous needs an existing file and cannot be used with --headers or --all")

    headers = PUBLIC_HEADERS if args.all else (args.headers or DEFAULT_HEADERS)
    if args.single_header or args.previous:
        headers = [PREVIOUS, "zeroerr.hpp"] if args.previous else ["zeroerr.hpp"]
    if args.single_header:
        headers += [header + IMPL_SUFFIX for header in headers]
    implementation_ms = {case: [] for case in headers if case.endswith(IMPL_SUFFIX)}
    samples = {case: [] for case in ["baseline", *headers]}
    msvc = Path(args.compiler).stem.lower() == "cl"
    if msvc:
        flags = ["/nologo", f"/std:c++{args.std}", "/EHsc", "/utf-8", "/Od", "/c",
                 f"/I{ROOT / 'include'}", f"/I{ROOT}"]
    else:
        flags = [f"-std=c++{args.std}", "-O0", "-c", f"-I{ROOT / 'include'}", f"-I{ROOT}"]
    workload = "minimal" if args.minimal else "vector+sort+accumulate"
    print(f"{args.compiler} {' '.join(flags)}\n{workload}, {args.units} units, "
          f"{args.rounds} rounds", flush=True)

    with tempfile.TemporaryDirectory() as tmp:
        commands = {}
        for case in samples:
            directory = Path(tmp) / case.replace("/", "_")
            directory.mkdir()
            header = case.split(IMPL_SUFFIX)[0]
            include = "" if case == "baseline" else f"#include <{header}>"
            if header == PREVIOUS:
                include = f'#include "{args.previous.resolve().as_posix()}"'

            commands[case] = []
            for index in range(args.units):
                source = directory / f"unit_{index}.cpp"
                prefix = "#define ZEROERR_IMPLEMENTATION\n" if case in implementation_ms and index == 0 else ""
                source.write_text(prefix + (MINIMAL if args.minimal else WORKLOAD).format(
                    include=include, index=index), encoding="utf-8")
                output = ([f"/Fo{source.with_suffix('.obj')}"] if msvc
                          else ["-o", str(source.with_suffix(".o"))])
                commands[case].append([args.compiler, *flags, str(source), *output])

        # Warm up each case once. Always invoke the compiler, even for existing objects.
        env = dict(os.environ, CCACHE_DISABLE="1")
        for batch in commands.values():
            subprocess.run(batch[0], check=True, env=env)
        cases = list(samples)
        for step in range(args.rounds):
            # Rotate the first case to reduce systematic order effects.
            offset = step % len(cases)
            for case in cases[offset:] + cases[:offset]:
                start = time.perf_counter()
                for index, command in enumerate(commands[case]):
                    subprocess.run(command, check=True, env=env)
                    if case in implementation_ms and index == 0:
                        implementation_ms[case].append((time.perf_counter() - start) * 1000)
                samples[case].append((time.perf_counter() - start) * 1000)

    baseline = statistics.median(samples["baseline"])
    results = {}
    print(f"{'header':<25} {'batch ms':>10} {'delta ms':>10} {'ms/unit added':>14} {'change':>10}")
    for case, times in samples.items():
        total = statistics.median(times)
        delta = total - baseline
        change = 100 * delta / baseline
        results[case] = dict(samples_ms=times, median_ms=total, delta_ms=delta,
                             delta_ms_per_unit=delta / args.units, change_percent=change)
        print(f"{case:<25} {total:10.1f} {delta:+10.1f} {delta / args.units:+14.1f} {change:+9.1f}%")
    for case, times in implementation_ms.items():
        results[case]["implementation_samples_ms"] = times
        print(f"{case} implementation unit (included in batch): {statistics.median(times):.1f} ms")
    if args.json:
        report = dict(compiler=args.compiler, flags=flags, workload=workload,
                      units=args.units, rounds=args.rounds, results=results)
        if args.previous:
            report["previous"] = str(args.previous.resolve())
        args.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
