import os
import json
import csv
from collections import defaultdict
import numpy as np
from matplotlib import pyplot as plt

def main():
    out_dir = "out/rl_results/"
    camps = os.listdir(out_dir)
    metrics = ["Acoustic", "Optical", "Wait", "Drop"]
    grouped_data = {
        1: defaultdict(lambda: {m: [] for m in metrics}),
        2: defaultdict(lambda: {m: [] for m in metrics}),
        3: defaultdict(lambda: {m: [] for m in metrics}),
    }

    for c in camps:
        config_path = os.path.join(out_dir, c, "config.json")
        with open(config_path, "r") as f:
            config = json.load(f)
        if config["mode"] == 2:
            csv_path = os.path.join(out_dir, c, "evaluate_data_2.csv")
            with open(csv_path, "r", newline="") as f:
                reader = csv.DictReader(f)
                for row in reader:
                    action_time = np.round(float(row["Action Time"]) / 60.0)
                    if action_time <= 50:
                        traffic_type = int(float(row["Traffic Type"]))
                        if traffic_type in grouped_data:
                            for m in metrics:
                                grouped_data[traffic_type][action_time][m].append(float(row[m]))

    tab10_colors = plt.get_cmap("tab10").colors[:4]

    plt.rcParams.update({"axes.labelsize": 12})
    labelpad = 10

    fig, ax = plt.subplots(3, 1, figsize=(3 * 2, 3 * 2.5 * 2))

    for idx, traffic_type in enumerate([1, 2, 3]):
        current_ax = ax[idx]
        times = sorted(grouped_data[traffic_type].keys())

        for m_idx, metric in enumerate(metrics):
            means = [np.mean(grouped_data[traffic_type][t][metric]) for t in times]
            current_ax.plot(times, means, color=tab10_colors[m_idx], label=metric)

        current_ax.set_ylabel("Number of actions (%)", labelpad=labelpad)
        current_ax.set_xlabel("Time (s)", labelpad=labelpad)
        current_ax.grid(True, linestyle="--", linewidth=0.5)
        current_ax.legend()

    plt.tight_layout()
    plt.show()

if __name__ == "__main__":
    main()
