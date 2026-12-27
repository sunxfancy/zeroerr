"""Run independent logging trials. Raw CSV goes to stdout, summaries to stderr."""

import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile


def verify(path, count, nano=False):
    seen = bytearray(count + 1000)
    with path.open(encoding="utf-8-sig") as lines:
        for line in lines:
            if nano:
                prefix, sep, line = line.partition("]: ")
                if not sep or " NOTICE[" not in prefix:
                    raise ValueError(f"unexpected NanoLog output {prefix!r}")
            key = int(line.split(" ", 1)[0].split("=")[1])
            if not -1000 <= key < count or seen[key + 1000]:
                raise ValueError(f"unexpected or duplicate id {key}")
            size = 1024 + (key if key < 0 else key % 1024)
            if line != f"request={key} status=200 bytes={size}\n":
                raise ValueError(f"invalid record {line!r}")
            seen[key + 1000] = 1
    if 0 in seen:
        raise ValueError(f"missing id {seen.index(0) - 1000}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--threads", nargs="+", type=int, default=[1, 2, 4, 8])
    parser.add_argument("--records", type=int, default=100000)
    parser.add_argument("--rounds", type=int, default=5)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--extended", action="store_true", help="run all ten frameworks")
    mode.add_argument("--baseline", type=Path, help="compare with a saved pre-change binary")
    mode.add_argument("--p0-baseline", type=Path,
                      help="compare sync and async with the previous binary, spdlog and fmtlog")
    args = parser.parse_args()
    binary = args.binary.resolve()
    if (args.rounds < 1 or args.records > 10**9 or
            not 1 <= min(args.threads) <= max(args.threads) <= min(args.records, 256)):
        parser.error("require rounds >= 1, 1 <= threads <= 256 and threads <= records <= 1e9")

    writer = csv.writer(sys.stdout)
    writer.writerow(["threads", "backend", "round", "records", "elapsed_ns", "records_per_s"])
    names = ["zeroerr", "spdlog", "plog", "glog", "easylogging++"]
    if args.extended:
        names += ["boost", "log4cplus"]
    names += [name + "-buffered" for name in names if name != "plog"]
    names.append("zeroerr-async")
    if args.extended:
        names += ["quill", "fmtlog", "nanolog"]
    if args.baseline:
        names = ["before-zeroerr", "zeroerr", "before-zeroerr-buffered",
                 "zeroerr-buffered", "zeroerr-async", "spdlog-buffered"]
    if args.p0_baseline:
        names = ["before-zeroerr", "zeroerr", "spdlog",
                 "before-zeroerr-buffered", "zeroerr-buffered", "spdlog-buffered",
                 "before-zeroerr-async", "zeroerr-async", "fmtlog"]
    print("threads  backend                median records/s     min        max", file=sys.stderr)
    for threads in args.threads:
        samples = {name: [] for name in names}
        for trial in range(args.rounds):
            offset = trial % len(names)
            for name in names[offset:] + names[:offset]:
                with tempfile.TemporaryDirectory(dir=".") as work:
                    nano = name == "nanolog"
                    if nano:
                        cmd = [str(binary.with_name("nanolog_benchmark"))]
                    elif name.startswith("before-"):
                        cmd = [str((args.p0_baseline or args.baseline).resolve()), name[len("before-"):]]
                    else:
                        cmd = [str(binary), name]
                    cmd += [str(threads), str(args.records)]
                    elapsed = int(subprocess.check_output(cmd, cwd=work))
                    verify(Path(work) / "records.log", args.records, nano)
                rate = args.records * 1e9 / elapsed
                samples[name].append(rate)
                writer.writerow([threads, name, trial + 1, args.records, elapsed, round(rate)])
                sys.stdout.flush()
        for name, rates in samples.items():
            print(f"{threads:7}  {name:22} {median(rates):14,.0f} "
                  f"{min(rates):10,.0f} {max(rates):10,.0f}", file=sys.stderr)


if __name__ == "__main__":
    main()
