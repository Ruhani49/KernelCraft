import re
import statistics
import matplotlib.pyplot as plt

LOG_FILES = [
    "scheduler_1_TwoCPU.log",
    "scheduler_2_TwoCPU.log"
]

processes = {}

for log_file in LOG_FILES:
    with open(log_file, "r") as file:
        for line in file:
            match = re.search(
                r"At time (\d+) process (\d+) state (started|finished) "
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

completed = [
    (pid, p) for pid, p in processes.items()
    if p["first_start"] is not None
    and p["turnaround"] is not None
    and p["wta"] is not None
]

completed.sort(key=lambda item: item[0])

if not completed:
    raise ValueError("No completed process data found in Two-CPU logs.")

ids = [pid for pid, p in completed]

response = [
    p["first_start"] - p["arrival"] for pid, p in completed
]
waiting = [p["waiting"] for pid, p in completed]
turnaround = [p["turnaround"] for pid, p in completed]
wta = [p["wta"] for pid, p in completed]

avg_wait = statistics.mean(waiting)
avg_turnaround = statistics.mean(turnaround)
avg_response = statistics.mean(response)
avg_wta = statistics.mean(wta)
std_wta = statistics.pstdev(wta)

start_time = min(p["first_start"] for pid, p in completed)
end_time = max(p["first_start"] + p["turnaround"] for pid, p in completed)

total_time = end_time - start_time
total_burst = sum(p["burst"] for pid, p in completed)

cpu_utilization = (
    total_burst / (2 * total_time) * 100
    if total_time > 0 else 0
)

fig, axes = plt.subplots(2, 2, figsize=(16, 10))

fig.suptitle(
    "KernelCraft - Two CPU Scheduling Performance Dashboard",
    fontsize=18,
    fontweight="bold"
)

fig.text(
    0.5, 0.91,
    f"Completed: {len(completed)} / {len(processes)}   |   "
    f"Combined CPU Utilization: {cpu_utilization:.2f}%   |   "
    f"Avg Waiting: {avg_wait:.2f}   |   "
    f"Avg Turnaround: {avg_turnaround:.2f}   |   "
    f"Avg Response: {avg_response:.2f}",
    ha="center",
    fontsize=10
)

axes[0, 0].bar(ids, response)
axes[0, 0].set_title("Response Time per Process")
axes[0, 0].set_xlabel("Process ID")
axes[0, 0].set_ylabel("Response Time")

axes[0, 1].bar(ids, waiting)
axes[0, 1].set_title("Waiting Time per Process")
axes[0, 1].set_xlabel("Process ID")
axes[0, 1].set_ylabel("Waiting Time")

axes[1, 0].bar(ids, turnaround)
axes[1, 0].set_title("Turnaround Time per Process")
axes[1, 0].set_xlabel("Process ID")
axes[1, 0].set_ylabel("Turnaround Time")

axes[1, 1].bar(ids, wta)
axes[1, 1].set_title("Weighted Turnaround Time per Process")
axes[1, 1].set_xlabel("Process ID")
axes[1, 1].set_ylabel("WTA")

for ax in axes.flat:
    ax.grid(axis="y", alpha=0.3)
    ax.tick_params(axis="x", rotation=45)

fig.text(
    0.5, 0.02,
    f"Average WTA: {avg_wta:.2f}   |   "
    f"Standard Deviation of WTA: {std_wta:.2f}",
    ha="center",
    fontsize=11
)

plt.tight_layout(rect=[0, 0.05, 1, 0.88])

output_file = "performance_dashboard_TwoCPU.png"
plt.savefig(output_file, dpi=300, bbox_inches="tight")

print("Two-CPU performance dashboard generated!")
print("Completed processes:", len(completed), "/", len(processes))
print(f"Combined CPU Utilization: {cpu_utilization:.2f}%")
print(f"Average Waiting Time: {avg_wait:.2f}")
print(f"Average Turnaround Time: {avg_turnaround:.2f}")
print(f"Average Response Time: {avg_response:.2f}")
print(f"Average WTA: {avg_wta:.2f}")
print(f"Standard Deviation of WTA: {std_wta:.2f}")
print("Saved as:", output_file)

plt.show()
import subprocess
subprocess.run(["code", "-r", output_file])