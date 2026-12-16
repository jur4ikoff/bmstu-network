#!/usr/bin/env python3
"""Построение графиков по JSON-результату benchmark.py."""
import argparse
from itertools import cycle
import json
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.colors import to_rgba
from matplotlib.ticker import FuncFormatter


SERIES_STYLES = (
    ("#252525", "o", "-"),
    ("#255977", "s", "--"),
    ("#954c2e", "^", "-."),
    ("#507252", "D", ":"),
)


def load_series(data):
    if "throughput_series" in data:
        return data["throughput_series"]
    return [{"workers": 4, "points": data["throughput_sweep"]}]


def plot_throughput(datasets, output, *, aggregate):
    comparison = len(datasets) > 1
    fig, (axes,) = plt.subplots(
        1, len(datasets), squeeze=False, sharey=True, figsize=(7, 2.85), layout="constrained",
    )
    fig.supxlabel("Число параллельных загрузок", fontsize=11)
    fig.supylabel("Скорость, МиБ/с", fontsize=11)

    for data, ax in zip(datasets, axes):
        series = load_series(data)
        counts = sorted({point["connections"] for item in series for point in item["points"]})
        ax.set_axisbelow(True)
        ax.spines[["top", "right"]].set_visible(False)
        ax.yaxis.set_major_formatter(FuncFormatter(lambda value, _: f"{value:,.0f}".replace(",", " ")))
        if comparison:
            ax.set_title(f"Лимит {data['worker_connections']} на процесс", fontsize=11)
            ticks = counts if len(counts) <= 5 else counts[::3]
            ax.set_xticks(sorted({*ticks, counts[-1]}))
            ax.set_xticks(counts, minor=True)
            ax.grid(axis="x", which="minor", alpha=0.16)
        else:
            ax.set_xticks(counts)

        for item, (color, marker, linestyle) in zip(series, cycle(SERIES_STYLES)):
            points = item["points"]
            connections = [point["connections"] for point in points]
            style = dict(
                label=f"$P={item['workers']}$", color=color, marker=marker, linestyle=linestyle,
                markerfacecolor="white", markersize=3.5, linewidth=1.25,
            )
            if aggregate:
                runs = [point["aggregate_mib_per_second"] for point in points]
                medians = [median(speeds) for speeds in runs]
                lower = [center - min(speeds) for center, speeds in zip(medians, runs)]
                upper = [max(speeds) - center for center, speeds in zip(medians, runs)]
                ax.errorbar(connections, medians, yerr=[lower, upper], capsize=2, elinewidth=0.8,
                            ecolor=to_rgba(color, 0.65), **style)
            else:
                speeds = [point["per_connection_median_mib_per_second"] for point in points]
                ax.plot(connections, speeds, **style)

    axes[0].set_ylim(bottom=0)
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="outside upper center", ncols=4, frameon=False)
    fig.savefig(output)
    plt.close(fig)


def plot_capacity(data, output):
    successful = data["simultaneous_responses"]
    unsuccessful = data["capacity_probe_attempted"] - successful
    fig, ax = plt.subplots(figsize=(7, 2.85), layout="constrained")
    ax.set_ylabel("Число соединений")
    ax.set_axisbelow(True)
    ax.grid(False, axis="x")
    ax.spines[["top", "right"]].set_visible(False)
    bars = ax.bar(
        ["Получены заголовки", "Заголовки не получены"],
        [successful, unsuccessful],
        width=0.52,
        color=["#255977", "#954c2e"],
    )
    ax.bar_label(bars, padding=4)
    ax.set_ylim(0, max(1, successful, unsuccessful) * 1.18)
    fig.savefig(output)
    plt.close(fig)


def plot_worker_capacity(data, output):
    workers = [item["workers"] for item in data["capacity_series"]]
    samples = [[run["responses"] for run in item["runs"]] for item in data["capacity_series"]]
    responses = [median(runs) for runs in samples]

    fig, ax = plt.subplots(figsize=(7, 2.85), layout="constrained")
    ax.set_xlabel("Число рабочих процессов")
    ax.set_ylabel("Запросы с заголовками за прогон")
    ax.set_xticks(workers)
    ax.set_ylim(0, max(1, max(map(max, samples))) * 1.18)
    ax.set_axisbelow(True)
    ax.spines[["top", "right"]].set_visible(False)
    ax.plot(workers, responses, color="#255977", marker="o", markerfacecolor="white", linewidth=1.25)
    lower = [center - min(runs) for center, runs in zip(responses, samples)]
    upper = [max(runs) - center for center, runs in zip(responses, samples)]
    if any(lower) or any(upper):
        ax.errorbar(workers, responses, yerr=[lower, upper], fmt="none", ecolor="#255977", capsize=3)
    for count, value, spread in zip(workers, responses, upper):
        ax.annotate(f"{value:g}", (count, value + spread), xytext=(0, 5),
                    textcoords="offset points", ha="center", va="bottom")
    fig.savefig(output)
    plt.close(fig)


def plot_request_rate(data, output):
    fig, ax = plt.subplots(figsize=(7, 2.85), layout="constrained")
    ax.set_xlabel("Число параллельных запросов")
    ax.set_ylabel("Запросов в секунду")
    ax.set_axisbelow(True)
    ax.spines[["top", "right"]].set_visible(False)
    ax.set_xscale("log", base=2)
    ax.yaxis.set_major_formatter(FuncFormatter(lambda value, _: f"{value:,.0f}".replace(",", " ")))
    counts = sorted({point["connections"] for item in data["rps_series"] for point in item["points"]})
    ax.set_xticks(counts, labels=[str(count) for count in counts])

    for item, (color, marker, linestyle) in zip(data["rps_series"], cycle(SERIES_STYLES)):
        points = item["points"]
        connections = [point["connections"] for point in points]
        rates = [median(run["completed"] / run["seconds"] for run in point["runs"]) for point in points]
        ax.plot(connections, rates, label=f"$P={item['workers']}$", color=color, marker=marker,
                linestyle=linestyle, markerfacecolor="white", markersize=4, linewidth=1.25)
        peak = rates.index(max(rates))
        ax.plot(connections[peak], rates[peak], color=color, marker=marker, markersize=5)

    ax.set_ylim(bottom=0)
    ax.legend(loc="lower center", bbox_to_anchor=(0.5, 1.02), ncols=4, frameon=False)
    fig.savefig(output)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path, help="JSON-файл, полученный от benchmark.py")
    parser.add_argument("output", type=Path, help="Каталог для графиков PDF")
    parser.add_argument("--comparison", type=Path, help="Результаты с другим лимитом соединений")
    args = parser.parse_args()
    datasets = [json.loads(args.results.read_text(encoding="utf-8"))]
    if args.comparison:
        datasets.append(json.loads(args.comparison.read_text(encoding="utf-8")))
        first, second = datasets
        limits = {data.get("worker_connections") for data in datasets}
        keys = ("throughput_file_mib_per_connection", "client_processes", "repeats")
        if None in limits or len(limits) != 2 or any(first.get(key) != second.get(key) for key in keys):
            parser.error("Для сравнения нужны разные лимиты при одинаковом размере файла, числе клиентов и повторов")
        grids = [
            {item["workers"]: [point["connections"] for point in item["points"]] for item in load_series(data)}
            for data in datasets
        ]
        if grids[0] != grids[1]:
            parser.error("Для сравнения нужны одинаковые конфигурации сервера и число загрузок")
        datasets.sort(key=lambda data: data["worker_connections"])
    args.output.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update({
        "font.family": "DejaVu Serif",
        "font.size": 11,
        "axes.grid": True,
        "grid.alpha": 0.4,
        "pdf.fonttype": 42,
    })

    if "simultaneous_responses" in datasets[0]:
        plot_capacity(datasets[0], args.output / "research-capacity.pdf")
    elif "capacity_series" in datasets[0]:
        plot_worker_capacity(datasets[0], args.output / "research-worker-capacity.pdf")
    elif "rps_series" in datasets[0]:
        plot_request_rate(datasets[0], args.output / "research-rps.pdf")
    else:
        plot_throughput(datasets, args.output / "research-connections.pdf", aggregate=False)
        plot_throughput(datasets, args.output / "research-throughput.pdf", aggregate=True)


if __name__ == "__main__":
    main()
