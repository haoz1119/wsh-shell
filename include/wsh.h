#ifndef WSH_H_
#define WSH_H_

#include <sys/types.h>

#define PROMPT "wsh> "
#define EXIT_CMD "exit"
#define CD_CMD "cd"
#define JOBS_CMD "jobs"
#define FG_CMD "fg"
#define BG_CMD "bg"
#define MAX_JOBS 256
#define MAX_CMD 256

typedef enum {
    RUNNING,
    STOPPED,
} Status;

typedef struct Job {
    int jobid;      // Job ID
    Status status;  // Running, Stopped, etc.
    pid_t pid;      // Process ID
    pid_t pgid;     // Process Group ID
    char **argv;    // Command line arguments
    size_t argc;
    int bg_init;    // Initiated with &
    int in_the_bg;  // 1 if running in background
    int pipe;       // 1 if part of a pipeline
} Job;

#endif
