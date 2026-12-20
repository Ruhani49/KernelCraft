import re
import matplotlib.pyplot as plt

log_file = "scheduler_RR.log"
perf_file = "scheduler_RR.perf"

processes = {}

# Read scheduler_RR.log
with open(log_file, "r") as file:
    for line in file:
        match = re.search(
            r"At time (\d+) process (\d+) state (\w+) "
            r"arr (\d+) total (\d+) remain (-?\d+) wait (\d+)"
            r"(?: TA (\d+) WTA ([\d.]+))?",
            line
        )

        if not match:
            continue

        time, pid, state, arrival, burst, remain, wait, ta, wta = match.groups()

        pid = int(pid)

        if pid not in processes:
            processes[pid] = {
                "arrival": int(arrival),
                "burst": int(burst),
                "first_start": None,
                "waiting": None,
                "turnaround": None,
                "wta": None
            }

        if state == "started":
            if processes[pid]["first_start"] is None:
                processes[pid]["first_start"] = int(time)

        elif state == "finished":
            processes[pid]["waiting"] = int(wait)
            processes[pid]["turnaround"] = int(ta)
            processes[pid]["wta"] = float(wta)

# Read performance file
with open(perf_file, "r") as file:
    perf_data = file.read()

cpu = float(re.search(
    r"CPU utilization = ([\d.]+)%", perf_data
).group(1))

avg_wait = float(re.search(
    r"Avg Waiting = ([\d.]+)", perf_data
).group(1))

avg_wta = float(re.search(
    r"Avg WTA = ([\d.]+)", perf_data
).group(1))

std_wta = float(re.search(
    r"Std WTA = ([\d.]+)", perf_data
).group(1))

# Keep only completed processes
completed = sorted(
    [p for p in processes.values()
     if p["turnaround"] is not None
     and p["first_start"] is not None],
    key=lambda p: p["arrival"]
)

if not completed:
    raise ValueError("No completed process data found.")

ids = [
    pid for pid, p in sorted(processes.items())
    if p["turnaround"] is not None
    and p["first_start"] is not None
]

response = [
    p["first_start"] - p["arrival"]
    for p in completed
]

waiting = [p["waiting"] for p in completed]
turnaround = [p["turnaround"] for p in completed]
wta = [p["wta"] for p in completed]

avg_response = sum(response) / len(response)
avg_turnaround = sum(turnaround) / len(turnaround)

# Create dashboard
fig, axes = plt.subplots(2, 2, figsize=(16, 10))

fig.suptitle(
    "KernelCraft - RR Scheduling Performance Dashboard",
    fontsize=18,
    fontweight="bold"
)

fig.text(
    0.5, 0.91,
    f"Processes: {len(completed)}   |   "
    f"CPU Utilization: {cpu}%   |   "
    f"Avg Waiting: {avg_wait}   |   "
    f"Avg Turnaround: {avg_turnaround:.2f}   |   "
    f"Avg Response: {avg_response:.2f}",
    ha="center",
    fontsize=11
)

# Response time
axes[0, 0].bar(ids, response)
axes[0, 0].set_title("Response Time per Process")
axes[0, 0].set_xlabel("Process ID")
axes[0, 0].set_ylabel("Response Time")

# Waiting time
axes[0, 1].bar(ids, waiting)
axes[0, 1].set_title("Waiting Time per Process")
axes[0, 1].set_xlabel("Process ID")
axes[0, 1].set_ylabel("Waiting Time")

# Turnaround time
axes[1, 0].bar(ids, turnaround)
axes[1, 0].set_title("Turnaround Time per Process")
axes[1, 0].set_xlabel("Process ID")
axes[1, 0].set_ylabel("Turnaround Time")

# Weighted turnaround time
axes[1, 1].bar(ids, wta)
axes[1, 1].set_title("Weighted Turnaround Time per Process")
axes[1, 1].set_xlabel("Process ID")
axes[1, 1].set_ylabel("WTA")

for ax in axes.flat:
    ax.grid(axis="y", alpha=0.3)
    ax.tick_params(axis="x", rotation=45)

fig.text(
    0.5, 0.02,
    f"Average WTA: {avg_wta}   |   "
    f"Standard Deviation of WTA: {std_wta}",
    ha="center",
    fontsize=11
)

plt.tight_layout(rect=[0, 0.05, 1, 0.88])

plt.savefig("performance_dashboard_RR.png", dpi=300)

print("Performance dashboard generated successfully!")
print("Total completed processes:", len(completed))
print("CPU Utilization:", cpu, "%")
print("Average Waiting Time:", avg_wait)
print("Average Turnaround Time:", round(avg_turnaround, 2))
print("Average Response Time:", round(avg_response, 2))
print("Average WTA:", avg_wta)
print("Standard Deviation of WTA:", std_wta)
print("Saved as performance_dashboard_RR.png")

plt.show()
import subprocess
subprocess.run(["code", "-r", "performance_dashboard_RR.png"])
import webbrowser
import os

image_path = os.path.abspath("performance_dashboard_RR.png")
webbrowser.open("file://" + image_path)