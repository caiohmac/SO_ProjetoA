/*
 * simos.c - Simple OS Simulator (Round-Robin, Single CPU)
 *
 * This program simulates a multitasking, time-shared, preemptive OS
 * using a discrete-time scheduler in C.
 *
 * Features:
 * - Single CPU
 * - Step-by-step mode (debugging)
 * - Run mode (auto-execute)
 * - Task Control Block (TCB) structure storing all task info
 * - Terminal UI using ncurses showing task states and CPU
 * - Round-Robin scheduling with preemption
 *
 * Author: Caio Machado
 * Date: 2025-10-16
 *
 * Compilation: clang simos.c -o simos -lncurses
 * Run: ./simos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>     // for usleep()
#include <ncurses.h>    // for terminal UI

#define MAX_TASKS 10
#define QUANTUM 4        // ticks per time slice

// Enum: Task states
typedef enum {
    TASK_NEW,
    TASK_READY,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_DONE
} task_state_t;

// Task Control Block (TCB)
typedef struct Task {
    int pid;
    char name[32];
    uint64_t arrival_tick;
    uint64_t total_cpu_ticks;
    uint64_t remaining_ticks;
    uint64_t last_start_tick;
    uint64_t finish_tick;
    task_state_t state;
    uint64_t accumulated_running;
    // Simple I/O event
    bool has_next_io;
    uint64_t next_io_at;     // relative execution ticks when I/O occurs
    uint64_t io_duration;    // how long task stays blocked
    uint64_t io_wakeup_tick; // global tick when task finishes I/O
} Task;

// Global variables
uint64_t global_tick = 0;
Task tasks[MAX_TASKS];
int num_tasks = 0;
Task *current_task = NULL;
int running_ticks_this_quantum = 0;
bool step_mode = true;   // true = step mode, false = run mode

// Forward declarations
void init_tasks();
void draw_ui();
void scheduler_tick();
void step_simulation();
bool all_done();
void handle_input();

// ========================
// Main function
// ========================
int main() {
    // Initialize tasks
    init_tasks();

    // Initialize ncurses
    initscr();
    noecho();
    cbreak();
    nodelay(stdscr, TRUE);  // non-blocking input
    keypad(stdscr, TRUE);

    // Main simulation loop
    while (!all_done()) {
        handle_input();

        if (!step_mode || (step_mode && getch() == 'n')) {
            step_simulation();
        }

        draw_ui();
        usleep(200000); // 0.2s per tick for visualization
    }

    // End ncurses
    nodelay(stdscr, FALSE);
    mvprintw(LINES-2, 0, "Simulation finished. Press any key to exit.");
    getch();
    endwin();
    return 0;
}

// ========================
// Initialize tasks
// ========================
void init_tasks() {
    num_tasks = 3;

    // Task 1
    tasks[0].pid = 1;
    strcpy(tasks[0].name, "Task1");
    tasks[0].arrival_tick = 0;
    tasks[0].total_cpu_ticks = 10;
    tasks[0].remaining_ticks = 10;
    tasks[0].state = TASK_NEW;
    tasks[0].accumulated_running = 0;
    tasks[0].has_next_io = true;
    tasks[0].next_io_at = 4;
    tasks[0].io_duration = 3;
    tasks[0].io_wakeup_tick = 0;

    // Task 2
    tasks[1].pid = 2;
    strcpy(tasks[1].name, "Task2");
    tasks[1].arrival_tick = 2;
    tasks[1].total_cpu_ticks = 6;
    tasks[1].remaining_ticks = 6;
    tasks[1].state = TASK_NEW;
    tasks[1].accumulated_running = 0;
    tasks[1].has_next_io = false;

    // Task 3
    tasks[2].pid = 3;
    strcpy(tasks[2].name, "Task3");
    tasks[2].arrival_tick = 4;
    tasks[2].total_cpu_ticks = 8;
    tasks[2].remaining_ticks = 8;
    tasks[2].state = TASK_NEW;
    tasks[2].accumulated_running = 0;
    tasks[2].has_next_io = true;
    tasks[2].next_io_at = 3;
    tasks[2].io_duration = 2;
    tasks[2].io_wakeup_tick = 0;
}

// ========================
// Step simulation by one tick
// ========================
void step_simulation() {
    global_tick++;

    // 1) Move new arrivals to READY
    for (int i=0; i<num_tasks; i++) {
        if (tasks[i].state == TASK_NEW && tasks[i].arrival_tick <= global_tick) {
            tasks[i].state = TASK_READY;
        }
    }

    // 2) Wake up blocked tasks
    for (int i=0; i<num_tasks; i++) {
        if (tasks[i].state == TASK_BLOCKED && tasks[i].io_wakeup_tick <= global_tick) {
            tasks[i].state = TASK_READY;
        }
    }

    // 3) If no current task, pick next READY
    if (!current_task || current_task->state != TASK_RUNNING) {
        for (int i=0; i<num_tasks; i++) {
            if (tasks[i].state == TASK_READY) {
                current_task = &tasks[i];
                current_task->state = TASK_RUNNING;
                running_ticks_this_quantum = 0;
                current_task->last_start_tick = global_tick;
                break;
            }
        }
    }

    // 4) Execute running task
    if (current_task && current_task->state == TASK_RUNNING) {
        current_task->remaining_ticks--;
        current_task->accumulated_running++;
        running_ticks_this_quantum++;

        // Check for I/O event
        if (current_task->has_next_io &&
            current_task->accumulated_running == current_task->next_io_at) {
            current_task->state = TASK_BLOCKED;
            current_task->io_wakeup_tick = global_tick + current_task->io_duration;
            current_task = NULL;
            running_ticks_this_quantum = 0;
            return;
        }

        // Check for quantum expiration
        if (running_ticks_this_quantum >= QUANTUM && current_task->remaining_ticks > 0) {
            current_task->state = TASK_READY;
            current_task = NULL;
            running_ticks_this_quantum = 0;
            return;
        }

        // Check for task completion
        if (current_task->remaining_ticks == 0) {
            current_task->state = TASK_DONE;
            current_task->finish_tick = global_tick;
            current_task = NULL;
            running_ticks_this_quantum = 0;
            return;
        }
    }
}

// ========================
// Draw ncurses UI
// ========================
void draw_ui() {
    clear();
    mvprintw(0, 0, "Simple OS Simulator - Tick: %llu - Mode: %s",
             global_tick, step_mode ? "STEP (press 'n' to step)" : "RUN");

    // CPU panel
    mvprintw(2, 0, "CPU:");
    if (current_task)
        mvprintw(3, 0, "Running Task: PID %d (%s) Remaining %llu",
                 current_task->pid, current_task->name, current_task->remaining_ticks);
    else
        mvprintw(3, 0, "CPU Idle");

    // Task table header
    mvprintw(5, 0, "PID  Name    State       Arr  Rem  AccRun  NextIO  I/O Wake");
    int row = 6;
    for (int i=0; i<num_tasks; i++) {
        char *state_str;
        switch (tasks[i].state) {
            case TASK_NEW: state_str="NEW"; break;
            case TASK_READY: state_str="READY"; break;
            case TASK_RUNNING: state_str="RUN"; break;
            case TASK_BLOCKED: state_str="BLOCKED"; break;
            case TASK_DONE: state_str="DONE"; break;
            default: state_str="UNK"; break;
        }
        mvprintw(row++, 0, "%2d   %-6s %-10s %3llu  %3llu  %3llu   %3llu    %3llu",
                 tasks[i].pid, tasks[i].name, state_str,
                 tasks[i].arrival_tick, tasks[i].remaining_ticks,
                 tasks[i].accumulated_running,
                 tasks[i].next_io_at, tasks[i].io_wakeup_tick);
    }
    mvprintw(row+1, 0, "Controls: 'n' = next tick (step), 's' = toggle run/step, 'q' = quit");
    refresh();
}

// ========================
// Handle user input
// ========================
void handle_input() {
    int ch = getch();
    switch (ch) {
        case 'q':
            endwin();
            exit(0);
        case 's':
            step_mode = !step_mode;
            break;
        case 'n':
            // Step tick in STEP mode handled in main loop
            break;
        default:
            break;
    }
}

// ========================
// Check if all tasks are done
// ========================
bool all_done() {
    for (int i=0; i<num_tasks; i++) {
        if (tasks[i].state != TASK_DONE) return false;
    }
    return true;
}
