import re
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
from matplotlib import colormaps

LOG_FILES = {
    "CPU 1": "scheduler_1_TwoCPU.log",
    "CPU 2": "scheduler_2_TwoCPU.log"
}

OUTPUT_FILE = "gantt_chart_TwoCPU.png"

cpu_processes = {}
all_pids = set()

# Read both CPU logs
for cpu, filename in LOG_FILES.items():
    process_data = {}

    with open(filename, "r") as file:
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

    intervals = []

    for pid, times in process_data.items():
        if "started" in times and "finished" in times:
            intervals.append({
                "pid": pid,
                "start": times["started"],
                "finish": times["finished"]
            })
            all_pids.add(pid)

    intervals.sort(key=lambda p: p["start"])
    cpu_processes[cpu] = intervals

if not all_pids:
    raise ValueError("No completed processes found in the Two-CPU logs.")

# Common timeline and process colors
all_intervals = [
    p
    for intervals in cpu_processes.values()
    for p in intervals
]

start_time = min(p["start"] for p in all_intervals)
end_time = max(p["finish"] for p in all_intervals)
total_time = end_time - start_time

colors = colormaps["tab20"].resampled(max(len(all_pids), 1))
pid_colors = {
    pid: colors(i)
    for i, pid in enumerate(sorted(all_pids))
}

# Draw chart
fig, ax = plt.subplots(figsize=(18, 6))

total_busy_time = 0

for lane, (cpu, intervals) in enumerate(cpu_processes.items()):
    previous_finish = start_time

    for process in intervals:
        pid = process["pid"]
        start = process["start"]
        finish = process["finish"]
        duration = finish - start

        # Show idle time
        if start > previous_finish:
            gap = start - previous_finish
            ax.barh(
                lane,
                gap,
                left=previous_finish,
                height=0.65,
                color="#E5E7EB",
                edgecolor="#9CA3AF",
                hatch="//"
            )

            if gap >= 3:
                ax.text(
                    previous_finish + gap / 2,
                    lane,
                    "IDLE",
                    ha="center",
                    va="center",
                    fontsize=8
                )

        # Draw process execution
        ax.barh(
            lane,
            duration,
            left=start,
            height=0.65,
            color=pid_colors[pid],
            edgecolor="#263238",
            linewidth=1
        )

        ax.text(
            start + duration / 2,
            lane,
            f"P{pid}",
            ha="center",
            va="center",
            fontsize=8,
            fontweight="bold"
        )

        previous_finish = max(previous_finish, finish)
        total_busy_time += duration

# Formatting
ax.set_title(
    "KERNELCRAFT | TWO-CPU SCHEDULING GANTT CHART",
    fontsize=16,
    fontweight="bold",
    pad=20
)

ax.set_xlabel("Simulation Time (Time Units)")
ax.set_yticks([0, 1])
ax.set_yticklabels(["CPU 1", "CPU 2"], fontweight="bold")
ax.set_xlim(start_time, end_time)
ax.set_ylim(-0.7, 1.7)

ax.grid(axis="x", linestyle="--", alpha=0.35)
ax.set_axisbelow(True)

# Statistics
for cpu, intervals in cpu_processes.items():
    busy = sum(p["finish"] - p["start"] for p in intervals)
    utilization = (busy / total_time * 100) if total_time else 0
    print(
        f"{cpu}: {len(intervals)} completed processes, "
        f"busy time {busy}, utilization {utilization:.2f}%"
    )

overall_utilization = (
    total_busy_time / (2 * total_time) * 100
    if total_time else 0
)

summary = (
    f"Processes: {len(all_pids)}    |    "
    f"Total Time: {total_time}    |    "
    f"Combined CPU Utilization: {overall_utilization:.2f}%"
)

fig.text(
    0.5,
    0.04,
    summary,
    ha="center",
    fontsize=10,
    fontweight="bold"
)

idle_patch = mpatches.Patch(
    facecolor="#E5E7EB",
    edgecolor="#9CA3AF",
    hatch="//",
    label="CPU Idle"
)

ax.legend(handles=[idle_patch], loc="upper right")

plt.tight_layout(rect=[0, 0.1, 1, 1])

plt.savefig(OUTPUT_FILE, dpi=300, bbox_inches="tight")

print("\nTwo-CPU Gantt chart generated successfully!")
print(f"Chart saved as: {OUTPUT_FILE}")
