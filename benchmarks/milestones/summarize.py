"""raw.csv를 (commit, scenario, key)별 n·평균·중앙값·최소·최대로 집계한다.

usage: python3 summarize.py results/raw.csv > results/summary.csv
실패한 실행이 있으면 해당 경우의 failed 열에 횟수를 남긴다.
"""
import csv
import statistics
import sys
from collections import defaultdict


def main(path):
    values = defaultdict(list)
    failures = defaultdict(int)
    order = []
    with open(path, newline="") as source:
        for row in csv.DictReader(source):
            case = (row["commit"], row["scenario"])
            if case not in order:
                order.append(case)
            if row["key"] == "status":
                failures[case] += row["value"] != "ok"
                continue
            values[case + (row["key"],)].append(float(row["value"]))

    def number(value):  # Top-K 선택처럼 1 ms 미만인 값은 자릿수를 더 남긴다.
        return f"{value:.6f}" if abs(value) < 1 else f"{value:.3f}"

    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["commit", "scenario", "key", "n", "mean", "median", "min", "max", "failed"])
    for case in order:
        for key in sorted({k for (c, s, k) in values if (c, s) == case}):
            series = values[case + (key,)]
            writer.writerow([*case, key, len(series),
                             number(statistics.fmean(series)), number(statistics.median(series)),
                             number(min(series)), number(max(series)), failures[case]])


if __name__ == "__main__":
    main(sys.argv[1])
