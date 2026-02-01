#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>

#include "wsh.h"

static Job *job_list[MAX_JOBS] = {NULL};

static int find_smallest_available_job_id(void) {
    int used_ids[MAX_JOBS] = {0};

    for (size_t i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] && job_list[i]->jobid > 0 && job_list[i]->jobid < MAX_JOBS) {
            used_ids[job_list[i]->jobid] = 1;
        }
    }

    for (size_t i = 1; i < MAX_JOBS; i++) {
        if (!used_ids[i]) {
            return (int)i;
        }
    }

    fprintf(stderr, "Error: All job IDs are in use.\n");
    exit(1);
}

static int find_largest_job_id(void) {
    int max_id = -1;
    for (size_t i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] && job_list[i]->jobid > max_id) {
            max_id = job_list[i]->jobid;
        }
    }
    return max_id;
}

static void clean_up_job(size_t i) {
    for (size_t k = 0; k < job_list[i]->argc; k++) {
        free(job_list[i]->argv[k]);
    }
    free(job_list[i]->argv);
    free(job_list[i]);
    job_list[i] = NULL;
}

static void add_job(char **argv, int argc, pid_t child_pid, int bg_init_flag, int bg_flag, int pipe_flag) {
    char **argv_new = (char **)malloc(sizeof(char *) * (size_t)argc);
    if (!argv_new) {
        perror("malloc");
        exit(1);
    }

    for (int i = 0; i < argc; i++) {
        size_t len = strlen(argv[i]);
        argv_new[i] = (char *)malloc(len + 1);
        if (!argv_new[i]) {
            perror("malloc");
            exit(1);
        }
        memcpy(argv_new[i], argv[i], len + 1);
    }

    for (size_t i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] == NULL) {
            job_list[i] = (Job *)malloc(sizeof(Job));
            if (!job_list[i]) {
                perror("malloc");
                exit(1);
            }
            job_list[i]->jobid = bg_flag ? find_smallest_available_job_id() : -1;
            job_list[i]->status = RUNNING;
            job_list[i]->pid = child_pid;
            job_list[i]->pgid = bg_flag ? child_pid : getpgid(child_pid);
            job_list[i]->argv = argv_new;
            job_list[i]->argc = (size_t)argc;
            job_list[i]->bg_init = bg_init_flag;
            job_list[i]->in_the_bg = bg_flag;
            job_list[i]->pipe = pipe_flag;
            return;
        }
    }

    fprintf(stderr, "More than %d jobs running in the background!\n", MAX_JOBS);
    exit(1);
}

static void bi_jobs(void) {
    for (size_t i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] && job_list[i]->jobid > 0) {
            printf("%d: ", job_list[i]->jobid);
            for (size_t j = 0; j < job_list[i]->argc; j++) {
                printf("%s", job_list[i]->argv[j]);
                if (j + 1 < job_list[i]->argc) {
                    printf(" ");
                }
            }
            if (job_list[i]->bg_init) {
                printf(" &");
            }
            printf("\n");
        }
    }
}

static void bi_fg(int job_id) {
    Job *job = NULL;
    size_t i;
    int status;

    for (i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] && job_list[i]->jobid == job_id) {
            job = job_list[i];
            break;
        }
    }

    if (!job) {
        fprintf(stderr, "fg: no such job with ID %d\n", job_id);
        return;
    }

    signal(SIGTTOU, SIG_IGN);
    if (tcsetpgrp(STDIN_FILENO, job->pgid)) {
        perror("tcsetpgrp");
        exit(1);
    }

    if (kill(-job->pgid, SIGCONT)) {
        perror("kill(SIGCONT)");
        exit(1);
    }

    job->in_the_bg = 0;
    job->status = RUNNING;

    while (1) {
        pid_t wpid = waitpid(-job->pgid, &status, WUNTRACED);
        if (wpid > 0) {
            if (WIFEXITED(status) || WIFSIGNALED(status)) {
                clean_up_job(i);
                break;
            }
            if (WIFSTOPPED(status)) {
                job_list[i]->status = STOPPED;
                job_list[i]->in_the_bg = 1;
                break;
            }
        }
    }

    if (tcsetpgrp(STDIN_FILENO, getpgrp())) {
        perror("tcsetpgrp");
        exit(1);
    }
    signal(SIGTTOU, SIG_DFL);
}

static void bi_bg(int job_id) {
    Job *job = NULL;
    size_t i;

    for (i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] && job_list[i]->jobid == job_id) {
            job = job_list[i];
            break;
        }
    }

    if (!job) {
        fprintf(stderr, "Error: No such job with ID %d\n", job_id);
        return;
    }

    if (kill(-job->pgid, SIGCONT) < 0) {
        perror("kill(SIGCONT)");
        return;
    }

    job->status = RUNNING;
    job->in_the_bg = 1;
}

static void sigchld_handler(int signo) {
    (void)signo;
    int status;
    pid_t child_pid;

    while ((child_pid = waitpid(-1, &status, WNOHANG | WUNTRACED)) > 0) {
        size_t i;
        for (i = 0; i < MAX_JOBS; i++) {
            if (job_list[i] && job_list[i]->pid == child_pid) {
                break;
            }
        }

        if (i == MAX_JOBS) {
            continue;
        }

        if (WIFSTOPPED(status)) {
            job_list[i]->status = STOPPED;
            job_list[i]->in_the_bg = 1;
            if (job_list[i]->jobid < 0) {
                job_list[i]->jobid = find_smallest_available_job_id();
            }
        } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
            clean_up_job(i);
        }
    }
}

static void setup_signals(void) {
    struct sigaction sa_chld;
    memset(&sa_chld, 0, sizeof(sa_chld));

    sa_chld.sa_handler = sigchld_handler;
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    if (sigaction(SIGCHLD, &sa_chld, NULL) != 0) {
        perror("sigaction with SIGCHLD");
        exit(1);
    }
}

static int execute_builtin(char **argv) {
    if (strcmp(argv[0], EXIT_CMD) == 0) {
        exit(0);
    }

    if (strcmp(argv[0], CD_CMD) == 0) {
        if (argv[1] == NULL || argv[2] != NULL) {
            fprintf(stderr, "cd: wrong number of arguments\n");
            return 1;
        }
        if (chdir(argv[1]) != 0) {
            perror("cd");
        }
        return 1;
    }

    if (strcmp(argv[0], JOBS_CMD) == 0) {
        bi_jobs();
        return 1;
    }

    if (strcmp(argv[0], FG_CMD) == 0) {
        int job_id = argv[1] ? atoi(argv[1]) : find_largest_job_id();
        bi_fg(job_id);
        return 1;
    }

    if (strcmp(argv[0], BG_CMD) == 0) {
        int job_id = argv[1] ? atoi(argv[1]) : find_largest_job_id();
        bi_bg(job_id);
        return 1;
    }

    return 0;
}

static void execute_general_cmd(char **argv, int argc, int bg_init_flag) {
    pid_t child_pid = fork();

    if (child_pid == 0) {
        setpgid(0, 0);
        if (!bg_init_flag) {
            tcsetpgrp(STDIN_FILENO, getpgrp());
        }
        argv[argc] = NULL;
        signal(SIGTSTP, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        execvp(argv[0], argv);
        fprintf(stderr, "%s: Command not found\n", argv[0]);
        exit(1);
    } else if (child_pid > 0) {
        setpgid(child_pid, child_pid);

        if (!bg_init_flag) {
            tcsetpgrp(STDIN_FILENO, child_pid);
            add_job(argv, argc, child_pid, 0, 0, 0);

            int status;
            pid_t wpid = waitpid(child_pid, &status, WUNTRACED);
            if (wpid == child_pid) {
                if (WIFEXITED(status) || WIFSTOPPED(status) || WIFSIGNALED(status)) {
                    signal(SIGTTOU, SIG_IGN);
                    tcsetpgrp(STDIN_FILENO, getpgrp());
                    signal(SIGTTOU, SIG_DFL);
                }

                size_t i;
                for (i = 0; i < MAX_JOBS; i++) {
                    if (job_list[i] && job_list[i]->pid == child_pid) {
                        break;
                    }
                }

                if (WIFSTOPPED(status)) {
                    job_list[i]->status = STOPPED;
                    if (job_list[i]->jobid < 0) {
                        job_list[i]->jobid = find_smallest_available_job_id();
                    }
                } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
                    clean_up_job(i);
                }
            }
        } else {
            add_job(argv, argc, child_pid, bg_init_flag, 1, 0);
        }
    } else {
        perror("fork");
    }
}

static void run_command(char *line) {
    char *argv[MAX_CMD] = {0};
    int argc = 0;
    char *token = NULL;
    int bg_init_flag = 0;

    while ((token = strsep(&line, " \t")) != NULL) {
        if (*token == '\0') {
            continue;
        }
        argv[argc++] = token;
        if (argc >= MAX_CMD - 1) {
            break;
        }
    }

    if (argc == 0) {
        return;
    }

    if (strcmp("&", argv[argc - 1]) == 0) {
        bg_init_flag = 1;
        argc--;
    }

    if (execute_builtin(argv)) {
        return;
    }

    execute_general_cmd(argv, argc, bg_init_flag);
}

int main(int argc, char *argv[]) {
    signal(SIGTSTP, SIG_IGN);
    signal(SIGINT, SIG_IGN);
    setup_signals();

    if (argc > 2) {
        fprintf(stderr, "Usage: ./%s or ./%s <batch file>\n", argv[0], argv[0]);
        return 1;
    }

    FILE *input = (argc == 2) ? fopen(argv[1], "r") : stdin;
    if (!input) {
        perror("Error opening file");
        return 1;
    }

    char *line = NULL;
    size_t len = 0;
    ssize_t nread;

    while (1) {
        if (input == stdin) {
            write(STDOUT_FILENO, PROMPT, strlen(PROMPT));
        }
        nread = getline(&line, &len, input);
        if (nread == -1) {
            break;
        }
        if (nread > 0 && line[nread - 1] == '\n') {
            line[nread - 1] = '\0';
        }
        run_command(line);
    }

    free(line);
    if (input != stdin) {
        fclose(input);
    }
    return 0;
}
