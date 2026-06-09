#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <signal.h>
#include <time.h>

#include <sys/types.h>
#include <errno.h>

int running = 1;

int busy = 0;
int duration = 0;

time_t finish = 0;

void sender(const char* message) {
    printf("%s\n", message);
   
    fflush(stdout);
}

void alarm_td(int sig) {
    if (busy) {
    
        busy = 0;
        duration = 0;
        sender("TASK_DONE");
    }
}

void handle_command(const char* command) {
    int timer;
    
    if (strcmp(command, "EXIT") == 0) {
        running = 0;
    return;
    }
    
    if (sscanf(command, "TASK %d", &timer) == 1) {
        if (busy) {
            time_t now = time(NULL);
            int remaining = (now < finish) ? (finish - now) : 0;
            char response[64];
    snprintf(response, sizeof(response), "BUSY %d", remaining);
            sender(response);
        } else {
            busy = 1;
           duration = timer;
            finish = time(NULL) + timer;
            
     alarm(timer);
            
            char response[64];
           snprintf(response, sizeof(response), "TASK_START %d", timer);
            sender(response);
        }
    }
}

int main() {
    char buffer[256];
    
    struct sigaction sa;
    sa.sa_handler = alarm_td;
   
   
   sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGALRM, &sa, NULL);
    
    sender("AVAILABLE");
    
    while (running) {
 if (fgets(buffer, 256, stdin) == NULL) {
            if (feof(stdin)) {
                break;
            }
            if (errno == EINTR) continue;
            break;
        }
        
        buffer[strcspn(buffer, "\n")] = 0;
      handle_command(buffer);
    }
    
    return 0;
}