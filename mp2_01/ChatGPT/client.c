// CLIENT SIDE CODE (client.c)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define MAX_LEN 1024
#define SBCP_VERSION 3

// Define SBCP message types
#define JOIN 2
#define SEND 4
#define FWD 3

// Function to send JOIN message to server
void send_join(int socket, char* username) {
    char message[MAX_LEN];
    int message_length = snprintf(message, MAX_LEN, "JOIN %s\n", username);

    // Send the JOIN message to the server
    send(socket, message, message_length, 0);
}

// Function to send chat message to server
void send_chat_message(int socket, char* chat_message) {
    char message[MAX_LEN];
    int message_length = snprintf(message, MAX_LEN, "SEND %s\n", chat_message);

    // Send the chat message
    send(socket, message, message_length, 0);
}

// Function to handle incoming messages from the server
void handle_incoming_message(int socket) {
    char buffer[MAX_LEN];
    int message_length = recv(socket, buffer, MAX_LEN, 0);

    if (message_length > 0) {
        buffer[message_length] = '\0';
        printf("Message from server: %s\n", buffer);
    }
}

int main(int argc, char **argv) {
    int client_socket;
    struct sockaddr_in server_address;
    fd_set read_fds;  // For select()
    char username[MAX_LEN];
    char message[MAX_LEN];

    if (argc != 3) {
        printf("Usage: %s <IP> <Port>\n", argv[0]);
        return -1;
    }

    // Create the socket
    client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }

    // Setup server address
    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(atoi(argv[2]));
    inet_pton(AF_INET, argv[1], &server_address.sin_addr);

    // Connect to the server
    if (connect(client_socket, (struct sockaddr*)&server_address, sizeof(server_address)) < 0) {
        perror("Connection failed");
        close(client_socket);
        exit(EXIT_FAILURE);
    }

    // Get the username from the user
    printf("Enter your username: ");
    fgets(username, MAX_LEN, stdin);
    username[strcspn(username, "\n")] = '\0'; // Remove newline

    // Send JOIN message to server
    send_join(client_socket, username);

    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(STDIN_FILENO, &read_fds);   // For user input
        FD_SET(client_socket, &read_fds);  // For messages from server

        // Use select to wait for user input or message from server
        if (select(client_socket + 1, &read_fds, NULL, NULL, NULL) > 0) {
            if (FD_ISSET(STDIN_FILENO, &read_fds)) {
                // User input
                fgets(message, MAX_LEN, stdin);
                message[strcspn(message, "\n")] = '\0';  // Remove newline
                send_chat_message(client_socket, message);
            }

            if (FD_ISSET(client_socket, &read_fds)) {
                // Message from server
                handle_incoming_message(client_socket);
            }
        }
    }

    close(client_socket);
    return 0;
}
