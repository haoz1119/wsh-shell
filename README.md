# wsh-shell

![demo](docs/demo.gif)

A compact Unix shell in C with job control, background execution, and pipelines. Built to understand process creation, signals, and terminal control.

## Features
- Interactive and batch modes
- Built-ins: `cd`, `exit`, `jobs`, `fg`, `bg`
- Background jobs with `&`
- Job control using process groups and `tcsetpgrp`
- Pipeline execution with multiple processes
- Signal handling (`SIGCHLD`, `SIGINT`, `SIGTSTP`)

## Build
```sh
make
```

## Run
Interactive mode:
```sh
./wsh
```

Batch mode:
```sh
./wsh path/to/script.txt
```

## Usage Notes / Limitations
- Pipes must be written with spaces: `cmd1 | cmd2` (no `cmd1|cmd2`).
- No I/O redirection or quoting support.
- Backgrounding only applies to whole commands/pipelines (trailing `&`).

## Design Highlights
- Each job is tracked with a job table, including PID/PGID and status.
- Foreground control uses `tcsetpgrp` to hand off the terminal and restore it.
- `SIGCHLD` reaps children and updates job state to avoid zombies.

## Project Structure
```
include/wsh.h
src/wsh.c
Makefile
```
