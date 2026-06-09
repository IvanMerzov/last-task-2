#include <stdio.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/wait.h>
#include <sys/types.h>
#include <sys/socket.h>

#include <signal.h>
#include <errno.h>
#include <time.h>
#include <poll.h>
#include <fcntl.h>



typedef struct {
    pid_t pid;
    
    int sock_fd[2];         
    int active;
    int busy;
   
    int remaining_time;     
   
    time_t finish;   
} DriverInfo;

DriverInfo drivers[100];

int driverCount = 0;
int running = 1;
int need_prompt = 1;  


void create_driver();

void sender(pid_t pid, int task_timer);
void get_status(pid_t pid);
void get_drivers();
void cleaner();


int finderDriver(pid_t pid);
void driverResponse(int driver_idx);

void process_user_command();
void handle_command(char* command);
void set_nonblocking(int fd);
void update_all_drivers_status();  

int main() {
    struct pollfd fds[100 + 1];
    int nfds;
    
    printf("=== Taxi Management System (with poll) ===\n");
    printf("Available commands:\n");
    printf("  create_driver\n");
    printf("  send_task <pid> <task_timer>\n");
    printf("  get_status <pid>\n");
    printf("  get_drivers\n");
    printf("  exit\n\n");
    
    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);
    
    while (running) {
        
        nfds = 0;
        
        
        fds[nfds].fd = STDIN_FILENO;
        fds[nfds].events = POLLIN;
        nfds++;
        
        
        for (int i = 0; i < driverCount; i++) {
            if (drivers[i].active) {
                fds[nfds].fd = drivers[i].sock_fd[0];
                fds[nfds].events = POLLIN;
                nfds++;
            }
        }
        
        
        if (need_prompt) {
            printf("cli> ");
            fflush(stdout);
            need_prompt = 0;
        }
        
        
        int ret = poll(fds, nfds, 100);
        
        if (ret == -1) {
            if (errno == EINTR) continue;
            perror("poll failed");
            break;
        }
        
        
        update_all_drivers_status();
        
        
        int driver_offset = 1;
        for (int i = 0; i < driverCount; i++) {
            if (!drivers[i].active) continue;
            
            if (fds[driver_offset].revents & POLLIN) {
            
                driverResponse(i);
            }
            driver_offset++;
        }
        
        
        if (fds[0].revents & POLLIN) {
            process_user_command();
            need_prompt = 1;  
        }
    }
    
    cleaner();
    
    printf("\nSystem down.\n");
    return 0;
}

void set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

void update_all_drivers_status() {
    time_t now = time(NULL);
    
    for (int i = 0; i < driverCount; i++) {
        if (!drivers[i].active) continue;
        
        if (drivers[i].busy) {
            if (now >= drivers[i].finish) {
                
                drivers[i].busy = 0;
                drivers[i].remaining_time = 0;
                printf("\n[Driver %d] Task completed automatically\n", drivers[i].pid);
                need_prompt = 1;  
            } else {
                
                drivers[i].remaining_time = drivers[i].finish - now;
            }
        }
    }
}

void create_driver() {
    if (driverCount >= 100) {
        printf("Error: Maximum number of drivers (%d)\n", 100);
        return;
    }
    
    DriverInfo* new_driver = &drivers[driverCount];
    
    
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, new_driver->sock_fd) == -1) {
        perror("socketpair failed");
        return;
    }
    
    pid_t pid = fork();
    
    if (pid == -1) {
        perror("fork failed");
        return;
    }
    
    if (pid == 0) {
        
        close(new_driver->sock_fd[0]);
        
        
        dup2(new_driver->sock_fd[1], STDIN_FILENO);
        dup2(new_driver->sock_fd[1], STDOUT_FILENO);
        dup2(new_driver->sock_fd[1], STDERR_FILENO);
        close(new_driver->sock_fd[1]);
        
        
        execl("./driver", "driver", NULL);
        
        perror("execl failed");
        exit(1);
    } else {
        
        close(new_driver->sock_fd[1]);
        set_nonblocking(new_driver->sock_fd[0]);
        
        new_driver->pid = pid;
        new_driver->active = 1;
        new_driver->busy = 0;
        new_driver->remaining_time = 0;
        new_driver->finish = 0;
        
        printf("Driver created with PID: %d\n", pid);
        driverCount++;
    }
}

void sender(pid_t pid, int task_timer) {
    if (task_timer <= 0) {
        printf("Error: task_timer must be positive\n");
        return;
    }
    
    int index = finderDriver(pid);
    
    if (index == -1) {
        printf("Error: Driver with PID %d not found\n", pid);
        return;
    }
    
    DriverInfo* driver = &drivers[index];
    
    
 if (driver->busy) {
        printf("Busy %d\n", driver->remaining_time);
        return;
    }
    
    
    char command[64];
    snprintf(command, sizeof(command), "TASK %d\n", task_timer);
    
    if (write(driver->sock_fd[0], command, strlen(command)) == -1) {
        perror("write to driver failed");
        return;
    }
    
    
    driver->busy = 1;
driver->remaining_time = task_timer;
    driver->finish = time(NULL) + task_timer;
    
    printf("Task sent to driver %d: will be busy for %d seconds\n", pid, task_timer);
}

void driverResponse(int driver_idx) {
  
    DriverInfo* driver = &drivers[driver_idx];
   
    char buffer[256];
    ssize_t n = read(driver->sock_fd[0], buffer, sizeof(buffer) - 1);
    
    if (n > 0) {
        buffer[n] = '\0';
        
        
        if (strstr(buffer, "TASK_DONE") != NULL) {
            driver->busy = 0;
            driver->remaining_time = 0;
           
            driver->finish = 0;
           
            printf("\n[Driver %d] Task completed\n", driver->pid);
            need_prompt = 1;
        } else if (strstr(buffer, "BUSY") != NULL) {
            
            int remaining;
            if (sscanf(buffer, "BUSY %d", &remaining) == 1) {
                driver->busy = 1;
                driver->remaining_time = remaining;
                driver->finish = time(NULL) + remaining;
            }
        }
    } else if (n == 0) {
        
        printf("\nDriver %d terminated\n", driver->pid);
        driver->active = 0;
      
        close(driver->sock_fd[0]);
      
        need_prompt = 1;
    } 
    else if (n == -1 && errno != EAGAIN && errno != EWOULDBLOCK) {
        perror("read from driver failed");
        driver->active = 0;
close(driver->sock_fd[0]);
        need_prompt = 1;
    }
}

void process_user_command() {
    char command[256];
    
 if (fgets(command, 256, stdin) == NULL) {
        running = 0;
        return;
    }
    
    
command[strcspn(command, "\n")] = 0;
    
    handle_command(command);
}

void handle_command(char* command) {
    char cmd_type[50];
    pid_t pid;
    int timer;
    
    if (strcmp(command, "exit") == 0) {
        running = 0;
    } 
      else if (strcmp(command, "create_driver") == 0) {
        create_driver();
    } 

else if (sscanf(command, "send_task %d %d", &pid, &timer) == 2) {
        sender(pid, timer);

    } 
    else if (sscanf(command, "get_status %d", &pid) == 1) {
        get_status(pid);
    }
     else if (strcmp(command, "get_drivers") == 0) {
        get_drivers();
    } 
    else if (strlen(command) > 0) {
        printf("Unknown command. Available: create_driver, send_task <pid> <timer>, get_status <pid>, get_drivers, exit\n");
    }
}

int finderDriver(pid_t pid) {
    for (int i = 0; i < driverCount; i++) {
        if (drivers[i].pid == pid && drivers[i].active) {
            return i;
        }
    }
    return -1;
}

void get_status(pid_t pid) {
    int index = finderDriver(pid);
    
    if (index == -1) {
        printf("Error: Driver with PID %d not found\n", pid);
        return;
    }
    
DriverInfo* driver = &drivers[index];
    
    
    if (driver->busy) {
        time_t now = time(NULL);
        if (now >= driver->finish) {
            driver->busy = 0;
            driver->remaining_time = 0;
            printf("Available\n");
        } else {
            driver->remaining_time = driver->finish - now;
            printf("Busy %d\n", driver->remaining_time);
        }
    } else {
        printf("Available\n");
    }
}

void get_drivers() {
    if (driverCount == 0) {
        printf("No drivers available\n");
        return;
    }
    
    printf("\nDrivers List ===\n");
    
    for (int i = 0; i < driverCount; i++) {
        if (drivers[i].active) {
            printf("PID: %d - ", drivers[i].pid);
            
            if (drivers[i].busy) {
                
                time_t now = time(NULL);
                if (now >= drivers[i].finish) {
                    drivers[i].busy = 0;
                  
                    drivers[i].remaining_time = 0;
                    printf("Available\n");
                } else {
                    drivers[i].remaining_time = drivers[i].finish - now;
                    printf("Busy %d\n", drivers[i].remaining_time);
                }
            } else {
                printf("Available\n");
            }
        }
    }printf("==================\n");
}

void cleaner() {
    
    for (int i = 0; i < driverCount; i++) {
        if (drivers[i].active) {
            
           
            write(drivers[i].sock_fd[0], "EXIT\n", 5);
           
            close(drivers[i].sock_fd[0]);
            
            
            int status;
            waitpid(drivers[i].pid, &status, 0);
        }
    }
}