#!/bin/bash

echo "================================"
echo "       KERNELCRAFT OS"
echo "================================"

echo "Building project..."
make build || exit 1

echo ""
echo "Choose scheduling algorithm:"
echo "1. HPF"
echo "2. Round Robin"
echo "3. Two-CPU FCFS"

read -r -p "Enter choice: " choice

case "$choice" in
    1)
        input="1"
        ;;
    2)
        read -r -p "Enter quantum time: " quantum
        read -r -p "Enter clearance quantum: " clearance
        input=$(printf "2\n%s\n%s" "$quantum" "$clearance")
        ;;
    3)
        read -r -p "Enter N (steal cycles): " n
        read -r -p "Enter M (load threshold): " m
        input=$(printf "3\n%s\n%s" "$n" "$m")
        ;;
    *)
        echo "Invalid choice!"
        exit 1
        ;;
esac

echo ""
echo "Running simulation..."
printf '%s\n' "$input" | ./process_generator.out || exit 1

echo ""
echo "Generating charts and dashboards..."

case "$choice" in
    1)
        python visualizer.py || exit 1
        python performance_dashboard.py || exit 1
        ;;
    2)
        cp scheduler.log scheduler_RR.log
        cp scheduler.perf scheduler_RR.perf
        cp memory.log memory_RR.log
        python visualizer_RR.py || exit 1
        python performance_dashboard_RR.py || exit 1
        ;;
    3)
        cp scheduler_1.log scheduler_1_TwoCPU.log
        cp scheduler_2.log scheduler_2_TwoCPU.log
        python visualizer_TwoCPU.py || exit 1
        code -r gantt_chart_TwoCPU.png
        python performance_dashboard_TwoCPU.py || exit 1
        ;;
esac

echo ""
echo "================================"
echo "     PROJECT COMPLETED!"
echo "================================"
