#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#define MAX_MSG_SIZE 512
#define MAX_USERNAME_SIZE 16

typedef struct {
    uint16_t vrsn_type;
    uint16_t length;
    char payload[MAX_MSG_SIZE];
} SBCP_Message;

void create_join_message(SBCP_Message *msg, const char *username) {
    msg->vrsn_type = htons((3 << 7) | 2);  // Version 3, Type JOIN
    msg->length = htons(sizeof(SBCP_Message));
    strcpy(msg->payload, username);
}

void create_send_message(SBCP_Message *msg, const char *message) {
    msg->vrsn_type = htons((3 << 7) | 4);  // Version 3, Type SEND
    msg->length = htons(sizeof(SBCP_Message));
    strcpy(msg->payload, message);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <username> <server_ip> <server_port>\n", argv[0]);
        exit(1);
    }

    char *username = argv[1];
    char *server_ip = argv[2];
    int server_port = atoi(argv[3]);

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("Socket creation failed");
        exit(1);
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server_port);
    inet_pton(AF_INET, server_ip, &server_addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection failed");
        exit(1);
    }

    SBCP_Message join_msg;
    create_join_message(&join_msg, username);
    send(sock, &join_msg, sizeof(join_msg), 0);

    fd_set read_fds;
    char buffer[MAX_MSG_SIZE];

    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(STDIN_FILENO, &read_fds);
        FD_SET(sock, &read_fds);

        if (select(sock + 1, &read_fds, NULL, NULL, NULL) < 0) {
            perror("Select error");
            exit(1);
        }

        if (FD_ISSET(STDIN_FILENO, &read_fds)) {
            fgets(buffer, MAX_MSG_SIZE, stdin);
            buffer[strcspn(buffer, "\n")] = 0;
            
            SBCP_Message send_msg;
            create_send_message(&send_msg, buffer);
            send(sock, &send_msg, sizeof(send_msg), 0);
        }

        if (FD_ISSET(sock, &read_fds)) {
            SBCP_Message recv_msg;
            int bytes_received = recv(sock, &recv_msg, sizeof(recv_msg), 0);
            if (bytes_received <= 0) {
                printf("Server disconnected\n");
                break;
            }
            printf("%s\n", recv_msg.payload);
        }
    }

    close(sock);
    return 0;
}