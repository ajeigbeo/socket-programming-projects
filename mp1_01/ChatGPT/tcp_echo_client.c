#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>   // for inet_pton
#include <stdio.h>       // for printf, perror, fgets
#include <stdlib.h>      // for exit
#include <string.h>      // for bzero, strlen
#include <unistd.h>      // for read, write, close
#include <errno.h>       // for errno

#define MAXLINE 50  // Maximum buffer size

// Reliable write function to ensure all bytes are written
ssize_t writen(int fd, const void *vptr, size_t n) {
    size_t nleft = n;
    const char *ptr = vptr;
    ssize_t nwritten;

    while (nleft > 0) {
        if ((nwritten = write(fd, ptr, nleft)) <= 0) {
            if (nwritten < 0 && errno == EINTR)
                nwritten = 0;  // Call write() again
            else
                return -1;  // Return error
        }
        nleft -= nwritten;
        ptr += nwritten;
    }
    return n;
}

// Readline function to read a line from the socket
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
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <IP address> <port>\n", argv[0]);
        exit(1);
    }

    char *server_ip = argv[1];
    int port = atoi(argv[2]);

    // Step 1: Create a TCP socket
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket failed");
        exit(1);
    }

    // Step 2: Set up the server address structure
    struct sockaddr_in server_addr;
    bzero(&server_addr, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, server_ip, &server_addr.sin_addr) <= 0) {
        perror("inet_pton failed");
        exit(1);
    }

    // Step 3: Connect to the server
    if (connect(sock_fd, (struct sockaddr *) &server_addr, sizeof(server_addr)) < 0) {
        perror("connect failed");
        exit(1);
    }

    // Step 4: Communicate with the server using writen and readline
    char buffer[MAXLINE];
    while (fgets(buffer, sizeof(buffer), stdin) != NULL) {
        // Write the user input to the server using writen
        if (writen(sock_fd, buffer, strlen(buffer)) != strlen(buffer)) {
            perror("writen failed");
            break;
        }

        // Read the echoed message from the server using readline
        ssize_t n = readline(sock_fd, buffer, sizeof(buffer) - 1);
        if (n > 0) {
            buffer[n] = '\0';  // Null-terminate the string
            printf("Echo from server: %s", buffer);
        } else if (n == 0) {
            printf("Server closed the connection\n");
            break;
        } else {
            perror("readline failed");
            break;
        }
    }

    // Step 5: Close the socket when done
    close(sock_fd);
    return 0;
}
