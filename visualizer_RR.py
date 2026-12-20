
import re
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
import matplotlib.cm as cm

LOG_FILE = "scheduler_RR.log"
OUTPUT_FILE = "gantt_chart_RR.png"

process_data = {}

# Read scheduling events
with open(LOG_FILE, "r") as file:
    for line in file:
        match = re.search(
            r"At time (\d+) process (\d+) state (started|finished)",
            line
        )

        if match:
            time = int(match.group(1))
            pid = int(match.group(2))
            state = match.group(3)

            if pid not in process_data:
                process_data[pid] = {}

            process_data[pid][state] = time

# Extract completed process intervals
processes = []

for pid, times in process_data.items():
    if "started" in times and "finished" in times:
        processes.append({
            "pid": pid,
            "start": times["started"],
            "finish": times["finished"]
        })

processes.sort(key=lambda p: p["start"])

if not processes:
    raise ValueError("No completed processes found in scheduler_RR.log")

# Calculate scheduling statistics
busy_time = sum(p["finish"] - p["start"] for p in processes)
start_time = processes[0]["start"]
end_time = max(p["finish"] for p in processes)
total_time = end_time - start_time
idle_time = total_time - busy_time
cpu_utilization = (busy_time / total_time) * 100 if total_time else 0

# Create professional chart
fig, ax = plt.subplots(figsize=(18, 5))

from matplotlib import colormaps
colors = colormaps["tab20"].resampled(len(processes))

previous_finish = start_time

for i, process in enumerate(processes):
    pid = process["pid"]
    start = process["start"]
    finish = process["finish"]
    duration = finish - start

    # Display CPU idle period
    if start > previous_finish:
        gap = start - previous_finish

        ax.barh(
            0,
            gap,
            left=previous_finish,
            height=0.65,
            color="#E5E7EB",
            edgecolor="#9CA3AF",
            hatch="//"
        )

        if gap >= 2:
            ax.text(
                previous_finish + gap / 2,
                0,
                "IDLE",
                ha="center",
                va="center",
                fontsize=8,
                color="#374151"
            )

    # Draw process execution
    ax.barh(
        0,
        duration,
        left=start,
        height=0.65,
        color=colors(i),
        edgecolor="#263238",
        linewidth=1.1
    )

    # Process label
    ax.text(
        start + duration / 2,
        0,
        f"P{pid}",
        ha="center",
        va="center",
        fontsize=8,
        fontweight="bold"
    )

    # Start and finish markers
    ax.text(start, -0.48, str(start), ha="center", fontsize=8)
    ax.text(finish, -0.48, str(finish), ha="center", fontsize=8)

    previous_finish = finish

# Chart formatting
ax.set_title(
    "KERNELCRAFT | CPU SCHEDULING GANTT CHART",
    fontsize=16,
    fontweight="bold",
    pad=25
)

ax.set_xlabel("Simulation Time (Time Units)", fontsize=11)
ax.set_yticks([0])
ax.set_yticklabels(["CPU 1"], fontweight="bold")
ax.set_xlim(start_time, end_time)
ax.set_ylim(-0.8, 0.8)

ax.grid(axis="x", linestyle="--", alpha=0.35)
ax.set_axisbelow(True)

# Summary statistics
summary = (
    f"Processes: {len(processes)}    |    "
    f"Total Time: {total_time}    |    "
    f"Busy Time: {busy_time}    |    "
    f"Idle Time: {idle_time}    |    "
    f"CPU Utilization: {cpu_utilization:.2f}%"
)

fig.text(
    0.5,
    0.06,
    summary,
    ha="center",
    fontsize=10,
    fontweight="bold"
)

# Legend
idle_patch = mpatches.Patch(
    facecolor="#E5E7EB",
    edgecolor="#9CA3AF",
    hatch="//",
    label="CPU Idle"
)

ax.legend(handles=[idle_patch], loc="upper right")

plt.tight_layout(rect=[0, 0.15, 1, 1])

# Save chart
plt.savefig(
    OUTPUT_FILE,
    dpi=300,
    bbox_inches="tight"
)

print("Gantt chart generated successfully!")
print(f"Total processes: {len(processes)}")
print(f"CPU utilization: {cpu_utilization:.2f}%")
print(f"Chart saved as: {OUTPUT_FILE}")

import subprocess
subprocess.run(["code", "-r", OUTPUT_FILE])