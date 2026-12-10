# This Python script plots the actions taken by the agents over time based on the evaluation data provided in a CSV file. 
# It takes two command line arguments: the path to the results folder and the evaluation number. 
# The script reads the configuration from a JSON file and the evaluation data from a CSV file, then generates a plot showing 
# the action probabilities for different traffic types over time. 
# Specifically, it plots the probabilities of actions "Acoustic", "Optical", "Wait", and "Drop" for three different agents (MTA, mJA, MRA) 
# and therefore three different traffic types in a single figure with three subplots.
# Usage: python script.py <path_to_results_folder> <eval_number>

from matplotlib import pyplot as plt
import pandas as pd
import numpy as np
import yaml
import sys
import os

if len(sys.argv) < 3:
    print(
        "Error: Please provide a folder path and an evaluation number.\n"
        "Usage: python script.py <path_to_results_folder> <eval_number>",
        file=sys.stderr,
    )
    sys.exit(1)

folder_path = sys.argv[1]

if not os.path.isdir(folder_path):
    print(
        f"Error: '{folder_path}' is not an existing directory. Please provide a valid path.",
        file=sys.stderr,
    )
    sys.exit(1)

try:
    eval_num = int(sys.argv[2])
except ValueError:
    print(
        f"Error: Evaluation number '{sys.argv[2]}' must be an integer.",
        file=sys.stderr,
    )
    sys.exit(1)

eval_file_path = os.path.join(folder_path, f"evaluate_data_{eval_num}.csv")

if not os.path.isfile(eval_file_path):
    print(
        f"Error: '{eval_file_path}' does not exist.",
        file=sys.stderr,
    )
    sys.exit(1)

df = pd.read_csv(eval_file_path)

cmap = plt.get_cmap("tab10")
palette = [cmap(i) for i in range(4)]

df_copy = df.copy()
df_copy["Action Time"] = np.round(df_copy["Action Time"] / 60)

actions = ["Acoustic", "Optical", "Wait", "Drop"]
traffic_types = [1, 2, 3]
titles = ["MTA's actions", "mJA's actions", "MRA's actions"]
labelpad = 10

fig, axes = plt.subplots(1, 3, figsize=(3 * 2.5 * 2, 3 * 1.5))

for ax, t_type, title in zip(axes, traffic_types, titles):
    subset = (
        df_copy[df_copy["Traffic Type"] == t_type]
        .groupby("Action Time", as_index=False)[actions]
        .mean()
        .sort_values("Action Time")
    )

    for action, color in zip(actions, palette):
        ax.plot(
            subset["Action Time"], subset[action], color=color, label=action
        )

    ax.set_title(title)
    ax.set_ylabel("Action probability", labelpad=labelpad)
    ax.set_xlabel("Time (min)", labelpad=labelpad)
    ax.grid(True, linestyle="--", linewidth=0.5)
    ax.legend()

plt.tight_layout(pad=2.0)
plt.show()