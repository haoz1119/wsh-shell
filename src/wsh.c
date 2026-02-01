#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "wsh.h"

static void run_command(char *line) {
    char *argv[MAX_CMD] = {0};
    int argc = 0;
    char *token = NULL;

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

    argv[argc] = NULL;

    pid_t pid = fork();
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "%s: Command not found\n", argv[0]);
        exit(1);
    } else if (pid > 0) {
        int status;
        (void)waitpid(pid, &status, 0);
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
