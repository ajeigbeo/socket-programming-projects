#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <signal.h>

#define BUFFER_SIZE 1024

// Signal handler to clean up zombie processes
void sigchld_handler(int s) {
    while (waitpid(-1, NULL, WNOHANG) > 0);
}

// Helper function to write all bytes in case of partial writes
ssize_t writen(int fd, const void *buf, size_t n) {
    size_t left = n;
    ssize_t written;
    const char *ptr = buf;
    
    while (left > 0) {
        if ((written = write(fd, ptr, left)) <= 0) {
            if (written < 0 && errno == EINTR) 
                written = 0; // Retry if interrupted
            else 
                return -1; // Error occurred
        }
        left -= written;
        ptr += written;
    }
    return n;
}

int main(int argc, char *argv[]) {
    int listen_fd, conn_fd;
    struct sockaddr_in serv_addr, cli_addr;
    socklen_t cli_len;
    char buffer[BUFFER_SIZE];
    
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <Port>\n", argv[0]);
        exit(1);
    }

    // Signal handler for SIGCHLD to avoid zombie processes
    signal(SIGCHLD, sigchld_handler);

    // Create socket
    if ((listen_fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Error: Cannot create socket");
        exit(1);
    }

    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port = htons(atoi(argv[1]));

    // Bind the socket to the given port
    if (bind(listen_fd, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) < 0) {
        perror("Error: Bind failed");
        exit(1);
    }

    // Listen for connections
    if (listen(listen_fd, 10) < 0) {
        perror("Error: Listen failed");
        exit(1);
    }

    printf("Server is listening on port %s...\n", argv[1]);

    while (1) {
        cli_len = sizeof(cli_addr);
        if ((conn_fd = accept(listen_fd, (struct sockaddr *) &cli_addr, &cli_len)) < 0) {
            if (errno == EINTR) // If interrupted by signal, continue
                continue;
            else {
                perror("Error: Accept failed");
                exit(1);
            }
        }

        // Fork to handle each client
        pid_t pid = fork();
        if (pid < 0) {
            perror("Error: Fork failed");
            exit(1);
        }

        if (pid == 0) { // Child process
            close(listen_fd); // Child doesn't need the listen socket

            // Echo service: read data, send back the same data
            memset(buffer, 0, BUFFER_SIZE);
            ssize_t n;
            while ((n = read(conn_fd, buffer, BUFFER_SIZE)) > 0) {
                writen(conn_fd, buffer, n);
                memset(buffer, 0, BUFFER_SIZE);
            }

            if (n < 0) {
                perror("Error: Read failed");
            }

            close(conn_fd); // Close connection after finishing
            exit(0); // End child process
        } else { // Parent process
            close(conn_fd); // Parent doesn't need the connected socket
        }
    }

    return 0;
}
