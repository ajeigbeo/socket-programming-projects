#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#define MAX_CLIENTS 10
#define MAX_MSG_SIZE 512
#define MAX_USERNAME_SIZE 16

typedef struct {
    uint16_t vrsn_type;
    uint16_t length;
    char payload[MAX_MSG_SIZE];
} SBCP_Message;

typedef struct {
    int socket;
    char username[MAX_USERNAME_SIZE];
} Client;

Client clients[MAX_CLIENTS];
int client_count = 0;

void broadcast_message(SBCP_Message *msg, int sender_socket) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].socket != sender_socket) {
            send(clients[i].socket, msg, sizeof(SBCP_Message), 0);
        }
    }
}

void remove_client(int socket) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].socket == socket) {
            for (int j = i; j < client_count - 1; j++) {
                clients[j] = clients[j + 1];
            }
            client_count--;
            break;
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <server_ip> <server_port> <max_clients>\n", argv[0]);
        exit(1);
    }

    char *server_ip = argv[1];
    int server_port = atoi(argv[2]);
    int max_clients = atoi(argv[3]);

    int server_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sock < 0) {
        perror("Socket creation failed");
        exit(1);
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(server_ip);
    server_addr.sin_port = htons(server_port);

    if (bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        exit(1);
    }

    if (listen(server_sock, max_clients) < 0) {
        perror("Listen failed");
        exit(1);
    }

    fd_set read_fds;
    int max_fd = server_sock;

    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(server_sock, &read_fds);

        for (int i = 0; i < client_count; i++) {
            FD_SET(clients[i].socket, &read_fds);
            if (clients[i].socket > max_fd) {
                max_fd = clients[i].socket;
            }
        }

        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            perror("Select error");
            exit(1);
        }

        if (FD_ISSET(server_sock, &read_fds)) {
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            int client_sock = accept(server_sock, (struct sockaddr *)&client_addr, &client_len);

            if (client_count < max_clients) {
                clients[client_count].socket = client_sock;
                client_count++;
                printf("New client connected\n");
            } else {
                printf("Max clients reached. Connection rejected.\n");
                close(client_sock);
            }
        }

        for (int i = 0; i < client_count; i++) {
            if (FD_ISSET(clients[i].socket, &read_fds)) {
                SBCP_Message msg;
                int bytes_received = recv(clients[i].socket, &msg, sizeof(msg), 0);
                
                if (bytes_received <= 0) {
                    printf("Client disconnected\n");
                    close(clients[i].socket);
                    remove_client(clients[i].socket);
                } else {
                    uint16_t type = ntohs(msg.vrsn_type) & 0x7F;
                    if (type == 2) {  // JOIN
                        strncpy(clients[i].username, msg.payload, MAX_USERNAME_SIZE);
                        printf("Client %s joined\n", clients[i].username);
                    } else if (type == 4) {  // SEND
                        printf("Message from %s: %s\n", clients[i].username, msg.payload);
                        broadcast_message(&msg, clients[i].socket);
                    }
                }
            }
        }
    }

    close(server_sock);
    return 0;
}