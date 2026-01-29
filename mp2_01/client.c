#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>


#define MAX_LEN_MSG 512
#define MAX_LEN_USERNAME 16
#define MESSAGE 0

#define VERSION 3
#define IDLE_TIMEOUT 10

//SBCP Protocol - Header
#define JOIN 2
#define SEND 4
#define FWD 3
#define ACK 7
#define NACK 5
#define ONLINE 8
#define OFFLINE 6
#define IDLE 9

//SBCP Protocol - Attribute 
#define USER 2
#define MSG 4
#define REASON 1
#define CLIENT_COUNT 3

typedef struct{
    uint16_t vrsn_type; // Cannot use htons() with Version:7 and Type:9 therefore combined together into 16 bits to use big endian format accurately
    uint16_t total_length;
} sbcp_header;

typedef struct{
    uint16_t type;
    uint16_t length;
    char payload[MAX_LEN_MSG];
} sbcp_attribute;

typedef struct {
    sbcp_header hdr;
    sbcp_attribute attr[2];
} sbcp_message;

// Create a SBCP JOIN message
void create_join(sbcp_message *message, const char *username) 
{
    memset(message, 0, sizeof(sbcp_message));
    
    message->hdr.vrsn_type = htons((VERSION << 7) | JOIN);
    
    message->attr[0].type = htons(USER);
    message->attr[1].type = htons(0);
    
    int username_len = strlen(username);
    message->attr[0].length = htons(username_len + sizeof(message->attr[0].type) + sizeof(message->attr[0].length));
    
    strncpy(message->attr[0].payload, username, MAX_LEN_USERNAME); //Takes care of corner case bug where payload more than MAX_LEN_MSG = 512     
    
    message->hdr.total_length = htons(sizeof(sbcp_header) + sizeof(message->attr[0].type) + sizeof(message->attr[0].length) + username_len); //Since only 1 attribute important
    
    //printf("[DEBUG] Join Message Created! Username: %s | Payload_size: %d | Message_size: %d\n", message->attr[0].payload, ntohs(message->attr[0].length), ntohs(message->hdr.total_length));
}

void send_idle(int socket)
{
    sbcp_message message;

    memset(&message, 0, sizeof(sbcp_message));
    message.hdr.vrsn_type = htons((VERSION << 7) | IDLE);
    message.hdr.total_length = htons(sizeof(sbcp_header));

    send_message(socket, &message);
}

// Function to handle sending a message
void send_message(int socket, sbcp_message *message) {
    if (send(socket, message, ntohs(message->hdr.total_length), 0) < 0) {
        printf("[ERROR] Unable to send message. Exiting Client\n");
        close(socket);
        printf("[SYSTEM] Socket Closed\n");
        exit(EXIT_FAILURE);
    }
    //printf("[DEBUG] Message Sent! Username: %s | Payload_size: %d | Message_size: %d\n", message->attr[0].payload, message->attr[0].length, message->hdr.total_length);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        printf("[ERROR] Usage: %s <username> <Server_IP> <Server_Port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    char *username = argv[1];
    char *server_ip = argv[2];
    int server_port = atoi(argv[3]);

    // When username more than 16 bytes, automatically truncate with a warning
    if (strlen(username) > MAX_LEN_USERNAME)  {
        username[MAX_LEN_USERNAME] = '\0';
        printf("[WARNING] Username cannot exceed 16 characters. Using initial 16 characters as name: %s\n", username);
    }

    // IPv6 or IPv4
    int domain = (strchr(server_ip, ':') != NULL) ? AF_INET6 : AF_INET;

    // Creating Socket
    int client_socket;
    client_socket = socket(domain, SOCK_STREAM, 0);
    if (client_socket < 0) {
        printf("[ERROR] Socket creation failed. Exiting!\n");
        exit(EXIT_FAILURE);
    }

    // Initializing Server Address based on IPv4 or IPv6
    void *addr_ptr;
    struct sockaddr_in server_address_ipv4;
    struct sockaddr_in6 server_address_ipv6;
    socklen_t addr_size;

    if(domain == AF_INET6) {
        printf("[SYSTEM] IPv6 address detected!\n");
        memset(&server_address_ipv6, 0, sizeof(server_address_ipv6));
        server_address_ipv6.sin6_family = AF_INET6;
        server_address_ipv6.sin6_port = htons(server_port);
        addr_ptr = &server_address_ipv6.sin6_addr;
        addr_size = sizeof(server_address_ipv6);
    } else {
        printf("[SYSTEM] IPv4 address detected!\n");
        memset(&server_address_ipv4, 0, sizeof(server_address_ipv4));
        server_address_ipv4.sin_family = AF_INET;
        server_address_ipv4.sin_port = htons(server_port);
        addr_ptr = &server_address_ipv4.sin_addr;
        addr_size = sizeof(server_address_ipv4);
    }

    // Converting IP addresses from text to binary form
    if (inet_pton(domain, server_ip, addr_ptr) <= 0) {
        printf("[ERROR] Invalid address or address not supported\n");
        exit(EXIT_FAILURE);
    }

    // Connecting to Server
    if (connect(client_socket, (struct sockaddr*)(domain == AF_INET6 ? &server_address_ipv6 : &server_address_ipv4), addr_size) < 0) {
        printf("[ERROR] Connection to Server Failed! Exiting Client!\n");
        close(client_socket);
        printf("[SYSTEM] Socket Closed\n");
        exit(EXIT_FAILURE);
    }
    printf("[SYSTEM] Connecting to server with the username: %s... \n", username);

    // Create and Send JOIN message
    sbcp_message join_msg;
    create_join(&join_msg, username);
    send_message(client_socket, &join_msg);

    // I/O multiplexing using select
    fd_set readfds;
    struct timeval timeout;
    time_t last_input_time = time(NULL);

    char user_input[MAX_LEN_MSG];
    sbcp_message recv_msg;
    
    while (1) {
        FD_ZERO(&readfds); //IMPORTANT
        FD_SET(client_socket, &readfds);    // First I/O
        FD_SET(STDIN_FILENO, &readfds);     // Second I/O

        // Calculate remaining time until idle timeout. These values will only be reset from within the STDIN_FILENO block
        time_t current_time = time(NULL);
        int time_elapsed = (int)(current_time - last_input_time);
        int time_remaining = IDLE_TIMEOUT - time_elapsed;

        // Timeout Expired therefore send IDLE
        if (time_remaining <= 0) {
            // Timeout expired, no input for IDLE_TIMEOUT seconds, send IDLE message
            send_idle(client_socket);
            last_input_time = current_time;  // Reset idle timer after sending IDLE
            time_remaining = IDLE_TIMEOUT;   // Reset remaining time
        }

        // Setting Timeout duration
        timeout.tv_sec = time_remaining; // Not IDLE_TIMEOUT as we want to control it from STDIN_FILENO
        timeout.tv_usec = 0;

        int maxfd = client_socket;

        int select_activity = select(maxfd + 1, &readfds, NULL, NULL, &timeout);
        if (select_activity < 0) {
            printf("[ERROR] Unable to select between blocking items! Exiting Client!\n");
            close(client_socket);
            printf("[SYSTEM] Socket Closed\n");
            exit(EXIT_FAILURE);
        }
        else if (select_activity > 0) {
            // Sending User Input
            if (FD_ISSET(STDIN_FILENO, &readfds)) {
                last_input_time = time(NULL); //Reset time counter

                if (fgets(user_input, MAX_LEN_MSG, stdin) != NULL) {
                    sbcp_message send_msg;
                    memset(&send_msg, 0, sizeof(send_msg));
                    
                    // Create the SEND message
                    send_msg.hdr.vrsn_type = htons((VERSION << 7) | SEND);
                    send_msg.attr[0].type = htons(USER);
                    send_msg.attr[1].type = htons(0);
                    send_msg.attr[0].length = htons(strlen(user_input));
                    strncpy(send_msg.attr[0].payload, user_input, MAX_LEN_MSG);
                    send_msg.hdr.total_length = htons(sizeof(send_msg));
                    // Send the message to the server
                    send_message(client_socket, &send_msg);
                }
            }
            // Received from Server Broadcast
            if (FD_ISSET(client_socket, &readfds)) {
                // Clear the message buffer to avoid garbage data
                memset(&recv_msg, 0, sizeof(recv_msg));
                
                int n = recv(client_socket, &recv_msg, sizeof(recv_msg), 0);
                if (n <= 0) {
                    printf("[SYSTEM] Server Closed. Exiting Client!\n");
                    close(client_socket);
                    exit(EXIT_SUCCESS);
                }

                // Process the received message
                int type = ntohs(recv_msg.hdr.vrsn_type) & 0x7F;
                int attr_type_0 = ntohs(recv_msg.attr[0].type);
                int attr_type_1 = ntohs(recv_msg.attr[1].type);
                if(type == NACK && attr_type_0 == REASON)
                {
                    printf("[SYSTEM] NACK received from server.\nREASON: %s\n", recv_msg.attr[0].payload);
                }
                if(type == ACK)
                {
                    printf("[SYSTEM] ACK received from server\n");
                    if(attr_type_0 == CLIENT_COUNT){
                        printf("CLIENT_COUNT: %s\n", recv_msg.attr[0].payload);
                    }
                    if(attr_type_1 == MSG){
                        printf("MESSAGE: %s\n", recv_msg.attr[1].payload);
                    }
                }
                if(type == ONLINE)
                {
                    printf("[SYSTEM] ONLINE received from server\n[INFO] New client '%s' connected to the chat\n", recv_msg.attr[0].payload);
                }
                if(type == OFFLINE)
                {
                    printf("[SYSTEM] OFFLINE received from server\n[INFO] Existing client '%s' disconnected from the chat\n", recv_msg.attr[0].payload);
                }
                if(type == FWD)
                {
                    printf("[BROADCAST] %s\n", recv_msg.attr[0].payload);
                }
                if(type == IDLE)
                {
                    printf("[SYSTEM] IDLE received from server\n[INFO] '%s' is IDLE\n", recv_msg.attr[0].payload);
                }
            }
        }
        /*
        else if(select_activity == 0)
        { 
            // Timeout condition
            printf("No activity for %d seconds. Sending IDLE message\n", IDLE_TIMEOUT);
            send_idle(client_socket);
        }
        */
    }

    close(client_socket);
    return 0;
}
