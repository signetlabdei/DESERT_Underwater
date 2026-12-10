# This Python script plots the performance metrics over the evaluation epochs based on the evaluation data provided in JSON files.
# It takes one command line argument: the path to the results folder.
# The script reads the configuration from a JSON file and the evaluation data from JSON files, 
# then generates plots showing the performance metrics over the evaluation epochs.
# Specifically, it plots the following metrics:
# - Average Delay for Traffic Type 1
# - Average Instantaneous Throughput for Traffic Type 1
# - Average Jitter for Traffic Type 2
# - Average PDR for Traffic Type 3
# Usage: python script.py <path_to_results_folder>

from matplotlib import pyplot as plt
from pathlib import Path
import pandas as pd
import yaml
import sys
import re
import os

def load_evaluation_data(folder_path):

    folder = Path(folder_path)
    pattern = re.compile(r"^evaluate_data_(\d+)\.yaml$")

    matched_files = []
    for file_path in folder.iterdir():
        if file_path.is_file():
            match = pattern.match(file_path.name)
            if match:
                matched_files.append((int(match.group(1)), file_path))
                
    matched_files.sort(key=lambda x: x[0])
    
    data_rows = []
    for _, file_path in matched_files:
        with open(file_path, "r", encoding="utf-8") as f:
            data_rows.append(yaml.safe_load(f))
                
    return pd.DataFrame(data_rows)

if len(sys.argv) < 2:
    print(
        "Error: Please provide a folder path.\n"
        "Usage: python script.py <path_to_results_folder>",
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

df = load_evaluation_data(folder_path)

metrics = [
    'Average Delay',
    'Average Instantaneous Throughput',
    'Average Jitter',
    'Average PDR'
]

y_labels = [
    "Average Delay for Traffic Type 1",
    "Average Throughput for Traffic Type 1",
    "Average Jitter for Traffic Type 2",
    "Average PDR for Traffic Type 3",
]

fig, axes = plt.subplots(nrows=2, ncols=2, figsize=(12, 8))

for ax, metric, y_label in zip(axes.flat, metrics, y_labels):
    ax.plot(df[metric])
    ax.set_title(metric)
    ax.set_xlabel("Evaluation Epoch")
    ax.set_ylabel(y_label)

plt.tight_layout(pad=2.0)
plt.show()