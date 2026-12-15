#!/usr/bin/env python3
"""Построение графиков по JSON-результату benchmark.py."""
import argparse
import json
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path, help="JSON-файл, полученный от benchmark.py")
    parser.add_argument("output", type=Path, help="Каталог для графиков PDF")
    args = parser.parse_args()
    data = json.loads(args.results.read_text(encoding="utf-8"))
    args.output.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update({"font.size": 11, "axes.grid": True, "grid.alpha": .25})

    speeds = data["per_connection_mib_per_second"]
    fig, ax = plt.subplots(figsize=(7, 3.6), layout="constrained")
    ax.bar(range(1, len(speeds) + 1), speeds, color="#345b77")
    ax.set_xlabel("Номер соединения")
    ax.set_ylabel("Скорость, МиБ/с")
    ax.set_xticks(range(1, len(speeds) + 1))
    ax.set_ylim(0, max(speeds) * 1.15)
    ax.set_axisbelow(True)
    fig.savefig(args.output / "research-connections.pdf")
    plt.close(fig)

    count = data["simultaneous_responses"]
    attempted = data["capacity_probe_attempted"]
    fig, ax = plt.subplots(figsize=(7, 3.2), layout="constrained")
    bars = ax.bar(["Получен ответ", "Нет ответа за 2 с"],
                  [count, attempted - count], color=["#345b77", "#a46d58"])
    ax.bar_label(bars, padding=4)
    ax.set_ylabel("Число соединений")
    ax.set_ylim(0, max(count, attempted - count) * 1.2)
    ax.set_axisbelow(True)
    fig.savefig(args.output / "research-capacity.pdf")
    plt.close(fig)


if __name__ == "__main__":
    main()
