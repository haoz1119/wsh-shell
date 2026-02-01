#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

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

static void clean_up_job(size_t i) {
    for (size_t k = 0; k < job_list[i]->argc; k++) {
        free(job_list[i]->argv[k]);
    }
    free(job_list[i]->argv);
    free(job_list[i]);
    job_list[i] = NULL;
}

static void add_job(char **argv, int argc, pid_t child_pid, int bg_init_flag) {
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
            job_list[i]->jobid = bg_init_flag ? find_smallest_available_job_id() : -1;
            job_list[i]->status = RUNNING;
            job_list[i]->pid = child_pid;
            job_list[i]->pgid = child_pid;
            job_list[i]->argv = argv_new;
            job_list[i]->argc = (size_t)argc;
            job_list[i]->bg_init = bg_init_flag;
            job_list[i]->in_the_bg = bg_init_flag;
            job_list[i]->pipe = 0;
            return;
        }
    }

    fprintf(stderr, "More than %d jobs running in the background!\n", MAX_JOBS);
    exit(1);
}

static void bi_jobs(void) {
    int status;

    for (size_t i = 0; i < MAX_JOBS; i++) {
        if (job_list[i] == NULL) {
            continue;
        }

        pid_t wpid = waitpid(job_list[i]->pid, &status, WNOHANG);
        if (wpid == job_list[i]->pid) {
            clean_up_job(i);
            continue;
        }

        if (job_list[i]->jobid > 0) {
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

static int execute_builtin(char **argv, int argc) {
    if (strcmp(argv[0], EXIT_CMD) == 0) {
        exit(0);
    }

    if (strcmp(argv[0], CD_CMD) == 0) {
        if (argc != 2) {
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

    return 0;
}

static void run_command(char *line) {
    char *argv[MAX_CMD] = {0};
    int argc = 0;
    char *token = NULL;
    int bg_flag = 0;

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

    if (strcmp(argv[argc - 1], "&") == 0) {
        bg_flag = 1;
        argv[--argc] = NULL;
    }

    argv[argc] = NULL;

    if (execute_builtin(argv, argc)) {
        return;
    }

    pid_t pid = fork();
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "%s: Command not found\n", argv[0]);
        exit(1);
    } else if (pid > 0) {
        if (bg_flag) {
            add_job(argv, argc, pid, 1);
        } else {
            int status;
            (void)waitpid(pid, &status, 0);
        }
    } else {
        perror("fork");
    }
}

int main(int argc, char *argv[]) {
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
