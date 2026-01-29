#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>

#define MAXLINE 50  // Maximum line size + 1 for null termination

// Global variable to track client numbers
static int client_counter = 0;

// Signal handler to clean up child processes (prevents zombies)
void handle_sigchld(int sig) {
    while (waitpid(-1, NULL, WNOHANG) > 0);
}

// Reliable write function
ssize_t reliable_write(int fd, const void *buf, size_t count) {
    size_t total_written = 0;
    const char *buffer = buf;

    while (total_written < count) {
        ssize_t n = write(fd, buffer + total_written, count - total_written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;  // Retry if interrupted by a signal
            } else {
                return -1;  // Return error if other issue
            }
        }
        total_written += n;
    }
    return total_written;
}

// readline function to read a line from a socket
ssize_t readline(int sockfd, char *buffer, size_t maxlen) {
    static char read_buf[MAXLINE];
    static char *buf_ptr = read_buf;
    static ssize_t buf_cnt = 0;

    char *ptr = buffer;
    ssize_t n;
    char c;

    for (n = 1; n < maxlen; n++) {
        if (buf_cnt <= 0) {
            buf_cnt = read(sockfd, read_buf, sizeof(read_buf));
            if (buf_cnt < 0) {
                if (errno == EINTR) {
                    continue;
                } else {
                    return -1;
                }
            } else if (buf_cnt == 0) {
                return 0;
            }
            buf_ptr = read_buf;
        }

        c = *buf_ptr++;
        buf_cnt--;

        *ptr++ = c;

        if (c == '\n') {
            *ptr = '\0';
            return n;
        }
    }

    *ptr = '\0';
    return n;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        exit(1);
    }

    int port = atoi(argv[1]);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket failed");
        exit(1);
    }

    struct sockaddr_in server_addr;
    bzero(&server_addr, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons(port);

    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt failed");
        exit(1);
    }

    if (bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        close(listen_fd);
        exit(1);
    }

    if (listen(listen_fd, 10) < 0) {
        perror("listen failed");
        close(listen_fd);
        exit(1);
    }

    signal(SIGCHLD, handle_sigchld);  // Clean up child processes

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int conn_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_len);
        if (conn_fd < 0) {
            perror("accept failed");
            continue;
        }

        client_counter++;
        int client_id = client_counter;

        pid_t pid = fork();
        if (pid == 0) {  // Child process
            close(listen_fd);

            char buffer[MAXLINE];
            printf("Client %d connected\n", client_id);

            while (1) {
                ssize_t n = readline(conn_fd, buffer, MAXLINE);
                if (n <= 0) {
                    if (n == 0) {
                        printf("Client %d disconnected\n", client_id);
                    } else {
                        perror("readline failed");
                    }
                    break;
                }

                printf("Received from client %d: %s", client_id, buffer);

                if (reliable_write(conn_fd, buffer, n) != n) {
                    perror("write failed");
                    break;
                }
            }

            close(conn_fd);
            exit(0);
        } else if (pid > 0) {  // Parent process
            close(conn_fd);  // Parent closes the connected socket
        } else {
            perror("fork failed");
            close(conn_fd);
        }
    }

    return 0;
}
