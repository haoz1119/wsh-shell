#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include "wsh.h"

// the job list
Job *job_list[MAX_JOBS] = {NULL};

// ------------------------ helper methods ---------------------

// find the smallest job id that is available
int find_smallest_available_job_id(void) {
  int used_ids[MAX_JOBS] = {0};  // Initialize an array to mark used IDs

  // Mark the IDs that are in use
  for (size_t i = 0; i < MAX_JOBS; i++) {
    if (job_list[i] != NULL ) {
      if (job_list[i]->jobid > 0 && job_list[i]->jobid < MAX_JOBS){
        used_ids[job_list[i]->jobid] = 1;
      }
    }
  }

  // Find the smallest positive integer that is not marked
  for (size_t i = 1; i < MAX_JOBS; i++) {
    if (!used_ids[i]) {
      return i;
    }
  }

  // If all IDs are in use, return -1 to indicate an error
  fprintf(stderr, "Error: All job IDs are in use.\n");
  exit(-1);
}

// find the largest job id for the fg and bg methods
int find_largest_job_id(void) {
  int max_id = -1;  // Initialize to -1 to handle the case where there are no jobs
  for (size_t i = 0; i < MAX_JOBS; i++) {
    if (job_list[i] != NULL && job_list[i]->jobid > max_id) {
        max_id = job_list[i]->jobid;
    }
  }
  return max_id;
}

// help to clean up the job i in the job_list
// i is the index of the job in the job_list
void clean_up_job(int i){
  // Clean up the job from the job_list
  for (size_t k = 0; k < job_list[i]->argc; k++) {
    free(job_list[i]->argv[k]);
  }
  free(job_list[i]->argv);
  free(job_list[i]);
  job_list[i] = NULL;
}

/**
 * add job to the job_list, can either use this when initiated with & 
 * or use bg to move job to the background
 * bg_init_flag is 1 when initiated with &
 * bg_init_flag is 0 when using bg 
 * bg_fg is 1 when adding the job to the bg
 * bg_fg is 0 when adding the job to the fg
 * 
*/
void add_job(char** argv, int argc, pid_t child_pid, int bg_init_flag, int bg_flag, int pipe_flag) {
  // malloc space for new argv, otherwise the args might contaminated since
  // it is still the buffer cla from main
  char** argv_new = (char**)malloc(sizeof(char*) * (size_t)argc);
  char* arg_new;
  for (int i = 0; i < argc; i++) {
    arg_new = (char*)malloc(strlen(argv[i]) + 1);
    argv_new[i] = strncpy(arg_new, argv[i], strlen(argv[i]) + 1);
  }

  for (size_t i = 0; i < MAX_JOBS; i++) {
    if (job_list[i] == NULL) {
      job_list[i] = malloc(sizeof(Job));
      job_list[i]->jobid = bg_flag ? find_smallest_available_job_id() : -1;
      job_list[i]->status = RUNNING;
      job_list[i]->pid = child_pid;
      job_list[i]->pgid = bg_flag ? child_pid : getpgid(child_pid);
      job_list[i]->argv = argv_new;
      job_list[i]->argc = argc;  
      job_list[i]->bg_init = bg_init_flag;
      job_list[i]->in_the_bg = bg_flag;
      job_list[i]->pipe = pipe_flag;
      return;
    }
  }
  
  fprintf(stderr, "More than 256 jobs running in the background!");
  fflush(stderr);
  exit(-1);
}

char* custom_strsep(char** stringp, const char* delim) {
  if (*stringp == NULL) { return NULL; }

  char* start = *stringp;
  char* end = strstr(start, delim);

  if (end) {
    *end = '\0';
    *stringp = end + strlen(delim);
  } else {
    *stringp = NULL;
  }

  return start;
}

// ------------------------ utility methods --------------------------
void bi_cd(char *dir){
  if(chdir(dir)){
    fprintf(stderr, "Failed to change to dir %s\n", dir);
    fflush(stderr);
    exit(-1);
  }
}
// jobs implementation
void bi_jobs(void){
  // int status;
  // pid_t wpid;
  for (size_t i = 0; i < MAX_JOBS; i++) {
    // if (job_list[i] != NULL) {
    //   wpid = waitpid(job_list[i]->pid, &status, WNOHANG | WUNTRACED);
    //   if(wpid != 0){
    //     if (WIFEXITED(status) || WIFSIGNALED(status)) {
    //       // Job has exited or was terminated, clean it up
    //       clean_up_job(i);
    //     } else if (WIFSTOPPED(status)) {
    //       // Job is stopped, update its status but don't remove it
    //       job_list[i]->status = STOPPED;
    //     }
    //   } 
    // }

    // If the job is still in the list (not NULL), print its details
    if (job_list[i] != NULL && job_list[i]->jobid > 0) {
      printf("%d: ", job_list[i]->jobid);
      for (size_t j = 0; j < job_list[i]->argc; j++) {
        printf("%s", job_list[i]->argv[j]);
        if (j != job_list[i]->argc - 1) {
          printf(" ");
          if(job_list[i]->pipe){
            printf("| ");
          }
        }

      }
      if (job_list[i]->bg_init) {
        if(!job_list[i]->pipe){
          printf(" &");
        }    
      }
      printf("\n");
      fflush(stdout);
    }
  }
}

// fg implementation
void bi_fg(int job_id) {
  Job *job = NULL;
  size_t i;
  int status;
  // Find the job with the given job_id
  for (i = 0; i < MAX_JOBS; i++) {
    if (job_list[i] != NULL && job_list[i]->jobid == job_id) {
      job = job_list[i];
      break;
    }
  }

  if (!job) {
    fprintf(stderr, "fg: no such job with ID %d\n", job_id);
    return;
  }

  // ignore the SIGTTOU signal
  signal(SIGTTOU, SIG_IGN);
  // Set the terminal's foreground process group to the job's process group
  if(tcsetpgrp(STDIN_FILENO, job->pgid)){
    perror("tcsetpgrp");
    exit(-1);
  }
  
  // Send a SIGCONT signal to continue the job
  if(kill(-job->pgid, SIGCONT)){
    perror("kill(SIGCONT)");
    exit(-1);
  }
  // pronounce it in the foreground and RUNNING
  job->in_the_bg = 0;
  job->status = RUNNING;

  // wait for all the processes in the piped job 
  if(job->pipe){
    int stopped = 0;
    int terminated = 0;
    pid_t wpid;
    // wait for every process in the process group
    for(size_t j = 0; j < job->argc; j++){
      wpid = waitpid(-1, &status, WUNTRACED);
      if(WIFEXITED(status)||WIFSIGNALED(status)){
        terminated = 1;
      }
      if(WIFSTOPPED(status)){
        stopped = 1;
      }
    }      
    if (wpid > 0) {
      if (stopped||terminated) {
        signal(SIGTTOU, SIG_IGN);
        tcsetpgrp(STDIN_FILENO, getpgrp());
        signal(SIGTTOU, SIG_DFL);
      }
      if (stopped) {
        // Job was stopped by SIGTSTP
        job_list[i]->status = STOPPED;
        job_list[i]->in_the_bg = 1;
        // Update job ID if necessary
        if (job_list[i]->jobid < 0) {
          job_list[i]->jobid = find_smallest_available_job_id();
        }
      } else if (terminated) {
        // Job has exited or was terminated
        clean_up_job(i);
      }  
    }
  } else {
    // Wait for the job to complete or be stopped(non piped job)
    while (1) {
      pid_t wpid = waitpid(-job->pgid, &status, WUNTRACED);
      // if (wpid < 0) {
      //   perror ("waitpid");
      //   exit(-1);
      // }
      if(wpid > 0){
          if (WIFEXITED(status) || WIFSIGNALED(status)) {
          // Process terminated
          clean_up_job(i);
          break;
        } else if (WIFSTOPPED(status)) {
          // Process is stopped, change its status and put it in the bg
          job_list[i]->status = STOPPED;
          job_list[i]->in_the_bg = 1;
          break;
        } 
      }
    }
  }

  // Reset the terminal's foreground process group to the shell's process group
  if(tcsetpgrp(STDIN_FILENO, getpgrp())){
    perror("tcsetpgrp");
    exit(-1);
  }
  // Restore default behavior for SIGTTOU
  signal(SIGTTOU, SIG_DFL);
}

// implementation of the bg
void bi_bg(int job_id) {
  Job *job = NULL;
  size_t i;

  // 1. Find the job with the given job_id
  for (i = 0; i < MAX_JOBS; i++) {
    if (job_list[i] != NULL && job_list[i]->jobid == job_id) {
      job = job_list[i];
      break;
    }
  }

  if (!job) {
    fprintf(stderr, "Error: No such job with ID %d\n", job_id);
    return;
  }

  // 2. Send a SIGCONT signal to continue the job
  if (kill(-job->pgid, SIGCONT) < 0) {
    perror("kill(SIGCONT)");
    return;
  }

  // 3. Update the job's status and mark it as a background job
  job->status = RUNNING;
  job->in_the_bg = 1;

}


// ----------------------------- signal handling -------------------------------
void sigchld_handler(int signo) {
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
      // Job not found, continue
      continue;
    }

    if (WIFSTOPPED(status)) {
      // Job was stopped by SIGTSTP
      job_list[i]->status = STOPPED;
      job_list[i]->in_the_bg = 1;
      // Update job ID if necessary
      if (job_list[i]->jobid < 0) {
        job_list[i]->jobid = find_smallest_available_job_id();
      }
    } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
      // Job has exited or was terminated
      clean_up_job(i);
    }
  }
  
}


void setup_signals(void) {
  struct sigaction sa_chld;
  memset(&sa_chld, 0, sizeof(sa_chld));

  // Setup the sigaction structure for SIGCHLD
  sa_chld.sa_handler = sigchld_handler;
  sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
  if (sigaction(SIGCHLD, &sa_chld, NULL) != 0) {
    perror("sigaction with SIGCHLD");
    exit(-1);
  }
}
// ------------------------ working logic -----------------------------

// check whether the command is a built-in command or not
int execute_builtin_cmd(char **argv) {
  /*
  0 - no built-in keyword
  1 - built-in keyword activated
  */
  if (strcmp(argv[0], EXIT_CMD) == 0) {
    // TODO: add resource clean up
    exit(0);
  } else if (strcmp(argv[0], CD_CMD) == 0) {
    if (argv[1] == NULL || argv[2] != NULL) {
      fprintf(stderr, "cd: wrong number of arguments\n");
      return 1;  // It's a built-in command
    }
    bi_cd(argv[1]);
    return 1;  // It's a built-in command
  } else if (strcmp(argv[0], JOBS_CMD) == 0) {
    bi_jobs();
    return 1;  // It's a built-in command
  } else if (strcmp(argv[0], FG_CMD) == 0) {
    int job_id = argv[1] ? atoi(argv[1]): find_largest_job_id();
    bi_fg(job_id);
    return 1;  // It's a built-in command
  } else if (strcmp(argv[0], BG_CMD) == 0) {
    int job_id = argv[1] ? atoi(argv[1]): find_largest_job_id();
    bi_bg(job_id);
    return 1;  // It's a built-in command
  }
  return 0;  // Not a built-in command
}

// execute general command
void execute_general_cmd(char **argv, int argc, int bg_init_flag){
  /*
  bg_init_flag 1: run in the backgrond
  bg_init_flag 0: wait the child
  */
  pid_t child_pid = fork();
  if (child_pid == 0) {
    // child process
    setpgid(0, 0); // Set the PGID to the child's PID 
    if(!bg_init_flag){
      tcsetpgrp(STDIN_FILENO, getpgrp());
    }
    argv[argc] = NULL; 
    signal(SIGTSTP, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    execvp(argv[0], argv);
    fprintf(stderr, "%s: Command not found\n", argv[0]);
    fflush(stderr);
    exit(-1);
  } else {
    // parent process
    setpgid(child_pid, child_pid); // Set the PGID to the child's PID
 
    if (!bg_init_flag) {
      tcsetpgrp(STDIN_FILENO, child_pid);
      add_job(argv, argc, child_pid, 0, 0 ,0);
      // wait for the child process to end
      int status;
      pid_t wpid = waitpid(child_pid, &status, WUNTRACED);
      if (wpid == child_pid) {
        if (WIFEXITED(status)||WIFSTOPPED(status)|| WIFSIGNALED(status)) {
          signal(SIGTTOU, SIG_IGN);
          tcsetpgrp(STDIN_FILENO, getpgrp());
          signal(SIGTTOU, SIG_DFL);
        }
        // doing the cleanup job after the child process returns
        size_t i;
        for (i = 0; i < MAX_JOBS; i++) {
          if (job_list[i] && job_list[i]->pid == child_pid) {
            break;
          }
        }
        if (WIFSTOPPED(status)) {
          // Job was stopped by SIGTSTP
          job_list[i]->status = STOPPED;
          // Update job ID if necessary
          if (job_list[i]->jobid < 0) {
            job_list[i]->jobid = find_smallest_available_job_id();
          }
        } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
          // Job has exited or was terminated
          clean_up_job(i);
        }
      }
      // } else if(wpid < 0){
      //   perror("waitpid");
      //   exit(-1);
      // }
    } else {
      // add child process into the data structure
      add_job(argv, argc, child_pid, bg_init_flag, 1, 0);
    }
    //return 0;
  }
}
 

/* the cmd parser */
int parse(char *cmd)
{
  char *token = NULL;
  const char *delim = " ";
  char *argv[MAX_CMD]={NULL};
  int argc = 0;
  int bg_init_flag = 0;

  // Remove the newline character at the end
  size_t cmd_len = strlen(cmd);
  if (cmd_len > 0 && cmd[cmd_len - 1] == '\n')
  {
    cmd[cmd_len - 1] = '\0';
  }

  // Tokenize the cmd
  while ((token = strsep(&cmd, delim)) != NULL)
  {
    argv[argc++] = token;
  }
  // check bg flag
  if (strcmp("&", argv[argc - 1]) == 0) {
    bg_init_flag = 1;
    argc--;
  }
  // if no command provide just return
  if(argc == 0) return 0;
  // Check for built-in commands before forking
  int is_builtin = execute_builtin_cmd(argv);
  if (!is_builtin) {
    execute_general_cmd(argv, argc, bg_init_flag);
  }

  return 0;
}

void execute_pipes_cmd(char *argv[][MAX_CMD], char **segments, int argc[], int num_segs, int bg_init_flag){
  /*
  bg_init_flag 1: run in the backgrond
  bg_init_flag 0: wait the child
  */
  int i;
  int in_fd = 0; // initially, input fd is stdin
  int fd[2];
  pid_t first_pid = 0; // To store the PID of the first process
  for (i = 0; i < num_segs; i++) {
    pipe(fd);

    pid_t child_pid = fork();
    if (child_pid == 0) {
      // child process
      if (i == 0) {
        // first process, set its PGID to its own PID
        setpgid(0, 0);
      } else {
        // not the first process, set its PGID to the first process's PID
        setpgid(0, first_pid);
      }

      if (in_fd != 0) {
          dup2(in_fd, 0);
          close(in_fd);
      }

      if (i != num_segs - 1) {
          dup2(fd[1], 1);
          close(fd[1]);
      }

      close(fd[0]);
      if(!bg_init_flag){
        tcsetpgrp(STDIN_FILENO, getpgrp());
      }
      argv[i][argc[i]] = NULL; 
      signal(SIGTSTP, SIG_DFL);
      signal(SIGINT, SIG_DFL);
      execvp(argv[i][0], argv[i]);
      perror("execvp");
      exit(-1);
    } else {
      // parent process
      if (i == 0) {
        // first process, store its PID
        first_pid = child_pid;
      }
      setpgid(child_pid, first_pid);
      close(fd[1]);
      if (in_fd != 0) {
          close(in_fd);
      }
      in_fd = fd[0];
      if (!bg_init_flag) {
        if(i == 0){
          tcsetpgrp(STDIN_FILENO, first_pid);
          add_job(segments, num_segs, child_pid, 0, 0, 1);
        }
        // wait for the child process to end
        if(i == num_segs - 1){
          int status;
          int stopped = 0;
          int terminated = 0;
          pid_t wpid;
          for(int j = 0; j < num_segs; j++){
            wpid = waitpid(-1, &status, WUNTRACED);
            if(WIFEXITED(status)||WIFSIGNALED(status)){
              terminated = 1;
            }
            if(WIFSTOPPED(status)){
              stopped = 1;
            }
          }        
          // free the malloced memory from strdup
          for(int m = 0; m < num_segs; m++){
            free(segments[m]);
          }  

          if (wpid > 0) {
            if (stopped||terminated) {
              signal(SIGTTOU, SIG_IGN);
              tcsetpgrp(STDIN_FILENO, getpgrp());
              signal(SIGTTOU, SIG_DFL);
            }
            // doing the cleanup job after the child process returns
            size_t i;
            for (i = 0; i < MAX_JOBS; i++) {
              if (job_list[i] && job_list[i]->pid == first_pid) {
                break;
              }
            }
            if (stopped) {
              // Job was stopped by SIGTSTP
              job_list[i]->status = STOPPED;
              job_list[i]->in_the_bg = 1;
              // Update job ID if necessary
              if (job_list[i]->jobid < 0) {
                job_list[i]->jobid = find_smallest_available_job_id();
              }
            } else if (terminated) {
              // Job has exited or was terminated
              clean_up_job(i);
            }
          } 
        }
        //   else if(wpid < 0){
        //   perror("waitpid");
        //   exit(-1);
        // }
      } else {
        // add child process into the data structure
        if(i == 0){
          add_job(segments, num_segs, child_pid, bg_init_flag, 1, 1);
        }
      }
    //return 0;
    }
  }

}

int parse_pipes(char *cmd){
  char *seg_token = NULL;
  char *arg_token = NULL;
  const char *pipe_delim = " | ";
  const char *delim = " ";
  char *segment[MAX_CMD] = {0};
  char *arg[MAX_CMD][MAX_CMD] = {{0}};
  int num_segs = 0; // number of segments
  int argc[MAX_CMD]={0};
  int bg_init_flag = 0;
  char *segment_copy[MAX_CMD] = {NULL};

  // Remove the newline character at the end
  size_t cmd_len = strlen(cmd);
  if (cmd_len > 0 && cmd[cmd_len - 1] == '\n')
  {
    cmd[cmd_len - 1] = '\0';
  }
  // segment the cmd
  while ((seg_token = custom_strsep(&cmd, pipe_delim)) != NULL)
  {
    segment[num_segs++] = seg_token;
  }

  // make a copy of the segments
  for (int j = 0; j < num_segs; j++) {
    segment_copy[j] = strdup(segment[j]);
    if (!segment_copy[j]) {
      // Handle memory allocation failure
      perror("Failed to duplicate segment");
      exit(-1);
    }
  }

  // tokenize the segments
  int i;
  int seg_index = 0;
  for(; seg_index < num_segs; seg_index++){
    i = 0;
    while ((arg_token = strsep(&segment[seg_index], delim)) != NULL)
    {
      arg[seg_index][i++] = arg_token;
    }
    argc[seg_index] = i;
  }
  // check bg flag
  if (strcmp("&", arg[num_segs - 1][i-1]) == 0) {
    bg_init_flag = 1;
    argc[num_segs - 1]--;
  }
  execute_pipes_cmd(arg, segment_copy, argc, num_segs, bg_init_flag);
  return 0;

}


// ------------------------ main -------------------------
int main(int argc, char *argv[])
{
  signal(SIGTSTP, SIG_IGN);
  signal(SIGINT, SIG_IGN);
  setup_signals();
  // pid_t shell = getpid();
  // pid_t group = tcgetpgrp(STDIN_FILENO);
  // printf("shell pid %d\nshell gpid %d\n",shell, group);
  char *cla = NULL;
  size_t len = 0;
  ssize_t nread;

  // check for user args and print utility info
  if (argc > 2)
  {
    printf("Usage: ./%s or ./%s <batch file>\n", argv[0], argv[0]);
    exit(-1);
  }
  // set the input file stream
  FILE *input = argc == 2 ? fopen(argv[1], "r") : stdin;
  if (input == NULL)
  {
    printf("Error opening file\n");
    exit(-1);
  }

  while (1)
  {
    // if input descriptor is stdin, print "wsh> "
    if (input == stdin)
    {
      // print without buffering
      write(STDOUT_FILENO, PROMPT, strlen(PROMPT));
    }
    nread = getline(&cla, &len, input);
    // if you hit the end-of-file marker (EOF),
    // you should call exit(0) and exit gracefully
    if (feof(input))
    {
      free(cla);
      if (input != stdin)
      {
        fclose(input);
      }
      exit(0);
    }
    if (nread == -1)
    {
      break;
    }
    if(strchr(cla, '|') && strstr(cla, " | ")){
      parse_pipes(cla);
    } else parse(cla);
  }

    
    
  free(cla);
  if (input != stdin)
  {
    fclose(input);
  }
  return 0;
}
