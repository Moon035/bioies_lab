# 05 - Zephyr Threads

## Objective

Create multiple Zephyr threads and observe how independent tasks are
scheduled by the RTOS kernel.

</br>

## Thread Architecture

The application was divided into separate execution contexts:

```text
Main Thread
    └── System status

Thread A
    └── Periodic LED control

Thread B
    └── Button-related task
```

Separating independent responsibilities into different threads makes the application easier to expand and maintain as more asynchronous tasks are added.

For example, sensor sampling, BLE communication, and system monitoring may need to run at different rates or wait for different events. Keeping them in separate threads prevents one large main loop from becoming tightly coupled and difficult to manage.

</br></br>

## Thread Definition

Threads were created using Zephyr's static thread definition:

```c
K_THREAD_DEFINE(
    thread_a_id,
    STACK_SIZE,
    thread_a_entry,
    NULL, NULL, NULL,
    THREAD_A_PRIORITY,
    0,
    0
);
```

`K_THREAD_DEFINE()` defines the thread together with its stack, entry
function, and scheduling parameters at build time.

Each thread has its own stack and execution context.

</br></br>

## Scheduling

Zephyr's scheduler determines which ready thread runs based primarily on
thread state and priority.

```text
               ┌─────────────────┐
Thread A ─────►│                 │
Thread B ─────►│ Zephyr Scheduler│────► CPU
Main     ─────►│                 │
               └─────────────────┘
```

A thread calling:

```c
k_msleep(...);
```

moves out of the runnable state for the requested duration, allowing another
ready thread to execute.

A simplified state transition is:

```text
READY → RUNNING → SLEEPING
  ↑                  │
  └──────────────────┘
```

</br></br>

## Stack and Priority

Each thread requires a dedicated stack:

```c
#define STACK_SIZE 1024
```

The stack stores the thread's execution context, including function calls and
local data.

Threads are also assigned priorities:

```c
#define THREAD_A_PRIORITY 7
#define THREAD_B_PRIORITY 7
```

Priority affects which ready thread the scheduler selects for execution.

Using equal priorities in this exercise allowed the independent periodic tasks
to run concurrently under the Zephyr scheduler.

</br></br>

## Result

The serial output confirmed that the main thread and both application threads
were executing independently:

```text
[Thread A] LED toggled.
[Thread B] Button pressed.
[Main Thread] System Alive Status Ok
```

![Thread Output](../images/thread1.png)

