#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define BUFFER_SIZE 1024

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
    int sock_fd;
    struct sockaddr_in serv_addr;
    char buffer[BUFFER_SIZE];

    if (argc != 3) {
        fprintf(stderr, "Usage: %s <Server IP> <Port>\n", argv[0]);
        exit(1);
    }

    // Create socket
    if ((sock_fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Error: Cannot create socket");
        exit(1);
    }

    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(atoi(argv[2]));

    // Convert and set server IP address
    if (inet_pton(AF_INET, argv[1], &serv_addr.sin_addr) <= 0) {
        perror("Error: Invalid address");
        exit(1);
    }

    // Connect to the server
    if (connect(sock_fd, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) < 0) {
        perror("Error: Connection failed");
        exit(1);
    }

    printf("Connected to server at %s:%s\n", argv[1], argv[2]);

    while (fgets(buffer, BUFFER_SIZE, stdin) != NULL) {
        writen(sock_fd, buffer, strlen(buffer));

        memset(buffer, 0, BUFFER_SIZE);
        ssize_t n = read(sock_fd, buffer, BUFFER_SIZE);
        if (n < 0) {
            perror("Error: Read failed");
        } else {
            fputs(buffer, stdout);
        }
    }

    printf("EOF reached, closing connection...\n");
    close(sock_fd); // Close the socket after EOF

    return 0;
}
