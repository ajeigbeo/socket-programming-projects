// SERVER SIDE CODE (server.c)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>

#define MAX_CLIENTS 5
#define MAX_LEN 1024
#define SBCP_VERSION 3

// Define SBCP message types
#define JOIN 2
#define SEND 4
#define FWD 3

// Client structure to keep track of connected clients
typedef struct {
    int socket;
    char username[MAX_LEN];
} client_t;

client_t clients[MAX_CLIENTS];
int client_count = 0;

// Broadcast message to all clients
void broadcast_message(char* message) {
    for (int i = 0; i < client_count; i++) {
        send(clients[i].socket, message, strlen(message), 0);
    }
}

// Handle JOIN request from client
void handle_join(int client_socket, char* username) {
    strcpy(clients[client_count].username, username);
    clients[client_count].socket = client_socket;
    client_count++;

    char join_message[MAX_LEN];
    snprintf(join_message, MAX_LEN, "%s joined the chat\n", username);
    broadcast_message(join_message);
}

// Handle incoming messages from client
void handle_client_message(int client_socket) {
    char buffer[MAX_LEN];
    int message_length = recv(client_socket, buffer, MAX_LEN, 0);

    if (message_length > 0) {
        buffer[message_length] = '\0';
        broadcast_message(buffer);
    } else if (message_length == 0) {
        // Client disconnected
        close(client_socket);
    }
}

int main(int argc, char **argv) {
    int server_socket, new_socket;
    struct sockaddr_in server_address, client_address;
    fd_set read_fds;  // For select()
    int addr_len = sizeof(client_address);

    if (argc != 2) {
        printf("Usage: %s <Port>\n", argv[0]);
        return -1;
    }

    // Create the server socket
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }

    // Setup server address
    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(atoi(argv[1]));
    server_address.sin_addr.s_addr = INADDR_ANY;

    // Bind the socket
    if (bind(server_socket, (struct sockaddr*)&server_address, sizeof(server_address)) < 0) {
        perror("Bind failed");
        close(server_socket);
        exit(EXIT_FAILURE);
    }

    // Listen for connections
    if (listen(server_socket, MAX_CLIENTS) < 0) {
        perror("Listen failed");
        close(server_socket);
        exit(EXIT_FAILURE);
    }

    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(server_socket, &read_fds); // New connections

        // Add client sockets to the set
        for (int i = 0; i < client_count; i++) {
            FD_SET(clients[i].socket, &read_fds);
        }

        // Use select to handle multiple clients
        if (select(FD_SETSIZE, &read_fds, NULL, NULL, NULL) > 0) {
            // Check for new connection
            if (FD_ISSET(server_socket, &read_fds)) {
                new_socket = accept(server_socket, (struct sockaddr*)&client_address, (socklen_t*)&addr_len);
                if (new_socket >= 0) {
                    printf("New client connected\n");
                    // Add the new client
                    clients[client_count].socket = new_socket;
                    client_count++;
                }
            }

            // Check for messages from clients
            for (int i = 0; i < client_count; i++) {
                if (FD_ISSET(clients[i].socket, &read_fds)) {
                    handle_client_message(clients[i].socket);
                }
            }
        }
    }

    close(server_socket);
    return 0;
}
