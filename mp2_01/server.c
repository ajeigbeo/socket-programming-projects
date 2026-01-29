#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/select.h>

#define MAX_CLIENTS 10
#define MAX_LEN_MSG 512
#define MAX_LEN_USERNAME 16

#define VERSION 3
#define IF_ONLINE 1
#define IF_OFFLINE 0

// SBCP Protocol - Header
#define JOIN 2
#define SEND 4
#define FWD 3
#define ACK 7
#define NACK 5
#define ONLINE 8
#define OFFLINE 6
#define IDLE 9

// SBCP Protocol - Attribute
#define USER 2
#define MSG 4
#define REASON 1
#define CLIENT_COUNT 3

static int current_client = 0;

typedef struct{
    int socket;
    char username[16]; // Store username
} client_info;

typedef struct{
    uint16_t vrsn_type; // Cannot use htons() with Version:7 and Type:9 therefore combined together into 16 bits to use big endian format accurately
    uint16_t total_length;
} sbcp_header;

typedef struct{
    uint16_t type;
    uint16_t length;
    char payload[MAX_LEN_MSG];
} sbcp_attribute;

typedef struct{
    sbcp_header hdr;
    sbcp_attribute attr[2];
} sbcp_message;

// Function to send a message to a client
void send_message(int socket, sbcp_message *msg)
{
    if (send(socket, msg, ntohs(msg->hdr.total_length), 0) < 0)
    {
        printf("[ERROR] Unable to send message to client\n");
        close(socket);
        exit(EXIT_FAILURE);
    }
}

// Generating message for online or offline 
void create_status_msg(sbcp_message *message, const char *username, int if_online) 
{
    char* status = (if_online==1) ? "ONLINE" : "OFFLINE";

    // Creating ONLINE message to be sent to newly connected client
    memset(message, 0, sizeof(sbcp_message));

    message->hdr.vrsn_type = (if_online==1) ? htons((VERSION << 7) | ONLINE) : htons((VERSION << 7) | OFFLINE);
    
    message->attr[0].type = htons(USER);
    message->attr[1].type = htons(0);

    int username_len = strlen(username);
    
    strncpy(message->attr[0].payload, username, MAX_LEN_USERNAME);
    message->attr[0].length = htons(strlen(message->attr[0].payload));

    message->hdr.total_length = htons(sizeof(sbcp_header) + sizeof(message->attr[0].type) + sizeof(message->attr[0].length) + strlen(message->attr[0].payload));
}

// Broadcast message to all clients except the sender
void broadcast(client_info clients[], int max_clients, int sender_socket, sbcp_message *msg)
{
    for (int i = 0; i < max_clients; i++)
    {
        if (clients[i].socket > 0 && clients[i].socket != sender_socket)
        {
            send_message(clients[i].socket, msg);
        }
    }
}

// Function to remove a client
void remove_client(client_info clients[], int max_clients, int socket)
{
    for (int i = 0; i < max_clients; i++)
    {
        if (clients[i].socket == socket)
        {
            printf("Client %s disconnected.\n", clients[i].username);
            close(clients[i].socket);
            clients[i].socket = 0;
            memset(clients[i].username, 0, sizeof(clients[i].username));
            break;
        }
    }
}

// Function to check if a username is already in use -- Test Case 1&2
int is_duplicate_username(client_info clients[], int max_clients, const char *username)
{
    for (int i = 0; i < max_clients; i++)
    {
        if (clients[i].socket > 0 && strcmp(clients[i].username, username) == 0)
        {
            return 1; // Username already in use
        }
    }
    return 0;
}

// Function to count the number of currently connected clients
int count_connected_clients(client_info clients[], int max_clients)
{
    int count = 0;
    for (int i = 0; i < max_clients; i++)
    {
        if (clients[i].socket > 0)
        {
            count++;
        }
    }
    
    if (count >= max_clients){
        return -1;
    } 
    else{
        return count;
    } 
}

char* clients_online(client_info clients[], int max_clients)
{
    int buffer_size = max_clients * (MAX_LEN_USERNAME + 1); // +1 for the separator or '\0'

    // Allocate memory for the result string.
    char *result = (char *)malloc(buffer_size);
    if (result == NULL) {
        return NULL;
    }

    // Initialize the string as empty
    result[0] = '\0'; 

    // Iterate through the clients and append the usernames to the result
    for (int i = 0; i < max_clients; i++) 
    {
        if (clients[i].socket > 0) 
        {
            if (strlen(result) > 0) 
            {
                strcat(result, " | ");
            }
            strcat(result, clients[i].username);
        }
    }

    return result;
}

int main(int argc, char **argv)
{ 
    if (argc != 4){
        printf("[ERROR] Usage: %s <server_ip> <server_port> <max_clients>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    char *server_ip = argv[1];
    int domain = (strchr(server_ip, ':') != NULL) ? AF_INET6 : AF_INET;
    socklen_t addr_len;

    int server_port = atoi(argv[2]);
    int max_clients = atoi(argv[3]);

    if (max_clients > MAX_CLIENTS){
        printf("[ERROR] Maximum clients cannot exceed %d\n", MAX_CLIENTS);
        exit(EXIT_FAILURE);
    }

    int listen_fd, conn_fd, sock_fd, max_fd, select_ready;
    
    socklen_t clilen;
    fd_set allset, rset;
    client_info clients[MAX_CLIENTS] = {0};

    // Create listening socket
    if ((listen_fd = socket(domain, SOCK_STREAM, 0)) < 0){
        printf("[ERROR] Unable to create listening socket\n");
        exit(EXIT_FAILURE);
    }

    // Initialize Server Address
    struct sockaddr_storage server_address, client_address;
    memset(&server_address, 0, sizeof(server_address));
    
    // Managing IPv4 / IPv6 support
    if(domain == AF_INET){
        printf("[SYSTEM] IPv4 address detected!\n");
        struct sockaddr_in *server_addr_ipv4 = (struct sockaddr_in *)&server_address;
        server_addr_ipv4->sin_family = AF_INET;
        server_addr_ipv4->sin_port = htons(server_port);
        if (inet_pton(AF_INET, server_ip, &server_addr_ipv4->sin_addr) <= 0) {
            printf("[ERROR] Invalid IPv4 address or address not supported\n");
            exit(EXIT_FAILURE);
        }
        addr_len = sizeof(struct sockaddr_in);
    }
    else{
        printf("[SYSTEM] IPv6 address detected!\n");
        struct sockaddr_in6 *server_addr_ipv6 = (struct sockaddr_in6 *)&server_address;
        server_addr_ipv6->sin6_family = AF_INET6;
        server_addr_ipv6->sin6_port = htons(server_port);
        if (inet_pton(AF_INET6, server_ip, &server_addr_ipv6->sin6_addr) <= 0) {
            printf("[ERROR] Invalid IPv6 address or address not supported\n");
            exit(EXIT_FAILURE);
        }
        addr_len = sizeof(struct sockaddr_in6);
    }

    // Binding to local host
    int bind_status = bind(listen_fd, (struct sockaddr *)&server_address, addr_len);
    if (bind_status < 0){
        printf("[ERROR] Binding Failed! Exiting Server!\n");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    // Start Listening ...
    if (listen(listen_fd, MAX_CLIENTS) < 0){
        printf("[ERROR] Unable to start listening. Exiting Server!\n");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }
    else{
        printf("Listening on %s:%d\n", server_ip, server_port);
    }

    // Create select entries
    FD_ZERO(&allset);
    FD_SET(listen_fd, &allset);
    max_fd = listen_fd;

    while (1)
    {
        rset = allset;
        select_ready = select(max_fd + 1, &rset, NULL, NULL, NULL);

        if (select_ready < 0)
        {
            printf("[ERROR] Selecting blocking items failed! Exiting server!\n");
            close(listen_fd);
            exit(EXIT_FAILURE);
        }

        // Check for new connections
        if (FD_ISSET(listen_fd, &rset))
        {
            clilen = sizeof(client_address);
            if ((conn_fd = accept(listen_fd, (struct sockaddr *)&client_address, &clilen)) < 0)
            {
                printf("[ERROR] Unable to accept new connection. Listening for new connection!\n");
                continue;
            }

            // Check if the maximum number of clients has been reached
            if (count_connected_clients(clients, max_clients) == -1)
            {
                printf("[SYSTEM] Client rejected since max clients in chat room reached. Sending NACK!\n");

                // Rejection Message Creation
                sbcp_message reject_msg;
                memset(&reject_msg, 0, sizeof(reject_msg));

                reject_msg.hdr.vrsn_type = htons((VERSION << 7) | NACK);
                reject_msg.attr[0].type = htons(REASON);
                
                snprintf(reject_msg.attr[0].payload, MAX_LEN_MSG, "Chat room full! Maximum number of clients reached!\n");
                
                reject_msg.attr[0].length = htons(strlen(reject_msg.attr[0].payload));
                reject_msg.hdr.total_length = htons(sizeof(reject_msg));
                
                //Send Rejection Message to Client
                send_message(conn_fd, &reject_msg);

                // Close the connection with the rejected client
                close(conn_fd);
            }
            else
            {

                // Add new client to client array
                for (int i = 0; i < max_clients; i++)
                {
                    if (clients[i].socket == 0)
                    {
                        clients[i].socket = conn_fd;
                        break;
                    }
                }

                FD_SET(conn_fd, &allset);
                if (conn_fd > max_fd)
                    max_fd = conn_fd;
            }
            if (--select_ready <= 0)
                continue;
        }

        // Check for incoming messages from clients
        for (int i = 0; i < max_clients; i++)
        {
            sock_fd = clients[i].socket;
            if (sock_fd <= 0)
                continue;

            if (FD_ISSET(sock_fd, &rset))
            {
                sbcp_message msg;
                memset(&msg, 0, sizeof(msg));

                // Receiving message header first
                int header_size = sizeof(sbcp_header);
                int n = recv(sock_fd, &msg.hdr, header_size, 0);
                //printf("[DEBUG] Received message size: %d | Size of sbcp_message: %d\n",n ,sizeof(sbcp_message));
                
                if (n <= 0)
                {
                    // Client disconnected
                    sbcp_message offline_msg;
                    create_status_msg(&offline_msg, clients[i].username, IF_OFFLINE);
                    broadcast(clients, max_clients, sock_fd, &offline_msg);

                    remove_client(clients, max_clients, sock_fd);
                    FD_CLR(sock_fd, &allset);
                }
                else
                {
                    // Calculate how much more data to receive based on total_length
                    int total_len = ntohs(msg.hdr.total_length);
                    int remaining_data_size = total_len - header_size;

                    // Now receive the rest of the message
                    if (remaining_data_size > 0) {
                        n = recv(sock_fd, ((char*)&msg) + header_size, remaining_data_size, 0);
                    }
                    
                    // Check the type of message received
                    int type = ntohs(msg.hdr.vrsn_type) & 0x7F;
                    int attr_type = ntohs(msg.attr[0].type);
                    int payload_len = ntohs(msg.attr[0].length) - sizeof(msg.attr[0].type) - sizeof(msg.attr[0].length);

                    // If JOIN msg received from USER:
                    if (type == JOIN && attr_type == USER)
                    {
                        // Check for duplicate username
                        if (is_duplicate_username(clients, max_clients, msg.attr[0].payload))
                        {
                            printf("Client rejected: duplicate username '%s'. Sending NACK!\n", msg.attr[0].payload);
                            // Create NACK message
                            sbcp_message reject_msg;
                            memset(&reject_msg, 0, sizeof(reject_msg));

                            reject_msg.hdr.vrsn_type = htons((VERSION << 7) | NACK);
                            reject_msg.attr[0].type = htons(REASON);
                            
                            snprintf(reject_msg.attr[0].payload, MAX_LEN_MSG, "Username '%s' already in use.", msg.attr[0].payload);
                            
                            reject_msg.attr[0].length = htons(strlen(reject_msg.attr[0].payload));
                            reject_msg.hdr.total_length = htons(sizeof(sbcp_header) + sizeof(reject_msg.attr[0].type) + sizeof(reject_msg.attr[0].length) + strlen(reject_msg.attr[0].payload));
                            
                            // Sending NACK message 
                            send_message(sock_fd, &reject_msg);

                            // Closing Client Socket
                            close(sock_fd);
                            FD_CLR(sock_fd, &allset);
                        }
                        else
                        {
                            // Store the username for this client
                            strncpy(clients[i].username, msg.attr[0].payload, sizeof(clients[i].username) - 1);
                            printf("[SYSTEM] Client %s joined the chat. Sending ACK!\n", clients[i].username);

                            // ACK ....                            
                            // Creating ACK message to be sent to newly connected client
                            sbcp_message accept_msg, acept_msg;
                            memset(&accept_msg, 0, sizeof(accept_msg));

                            accept_msg.hdr.vrsn_type = htons((VERSION << 7) | ACK);
                            
                            accept_msg.attr[0].type = htons(CLIENT_COUNT);
                            snprintf(accept_msg.attr[0].payload, MAX_LEN_MSG, "%d\nMESSAGE: Clients (ONLINE): %s\n", count_connected_clients(clients, max_clients), clients_online(clients, max_clients));
                            accept_msg.attr[0].length = htons(strlen(accept_msg.attr[0].payload));

                            acept_msg.attr[1].type = htons(MSG);
                            snprintf(acept_msg.attr[1].payload, MAX_LEN_MSG, "Clients (ONLINE): %s", clients_online(clients, max_clients));
                            acept_msg.attr[1].length = htons(strlen(acept_msg.attr[1].payload) + sizeof(acept_msg.attr[1].type) + sizeof(acept_msg.attr[1].length));

                            //accept_msg.attr[0].length = htons(strlen(accept_msg.attr[0].payload));
                            //accept_msg.attr[1].length = htons(strlen(accept_msg.attr[1].payload));
                            
                            accept_msg.hdr.total_length = htons(sizeof(sbcp_header) + sizeof(accept_msg.attr[0].type) + sizeof(accept_msg.attr[0].length) + strlen(accept_msg.attr[0].payload));
                            //accept_msg.hdr.total_length = htons(sizeof(sbcp_header) +  ntohs(accept_msg.attr[0].length) + ntohs(accept_msg.attr[1].length));
                            
                            // Sending ACK message
                            send_message(sock_fd, &accept_msg);

                            // ONLINE ....
                            sbcp_message online_msg;
                            create_status_msg(&online_msg, clients[i].username, IF_ONLINE);
                            broadcast(clients, max_clients, sock_fd, &online_msg);                  
                        }
                    }
                    // If SEND msg received from USER:
                    if (type == SEND)
                    {
                        // Create a new message with the sender's username
                        sbcp_message fwd_msg;
                        memset(&fwd_msg, 0, sizeof(fwd_msg));

                        // Prepare the message to be forwarded
                        snprintf(fwd_msg.attr[0].payload, MAX_LEN_MSG, "Message from %s: %s", clients[i].username, msg.attr[0].payload);
                        fwd_msg.attr[0].length = htons(strlen(fwd_msg.attr[0].payload));
                        fwd_msg.attr[0].type = MSG;
                        fwd_msg.attr[1].type = 0;
                        fwd_msg.hdr.vrsn_type = htons((VERSION << 7) | FWD);
                        fwd_msg.hdr.total_length = htons(sizeof(fwd_msg));

                        printf("Message from client %s: %s\n", clients[i].username, msg.attr[0].payload);

                        // Forward the message to other clients
                        broadcast(clients, max_clients, sock_fd, &fwd_msg);
                    }
                    // IF IDLE msg received from USER:
                    if (type == IDLE)
                    {
                        // Create a new message with the sender's username
                        sbcp_message idle_msg;
                        memset(&idle_msg, 0, sizeof(idle_msg));

                        idle_msg.hdr.vrsn_type = htons((VERSION << 7) | IDLE);
                        idle_msg.attr[0].type = USER;
                        idle_msg.attr[1].type = 0;
                        
                        // Prepare the message to be forwarded
                        strncpy(idle_msg.attr[0].payload, clients[i].username, MAX_LEN_USERNAME);
                        idle_msg.attr[0].length = htons(strlen(idle_msg.attr[0].payload));
                        idle_msg.hdr.total_length = htons(sizeof(idle_msg) + sizeof(idle_msg.attr[0].type) + sizeof(idle_msg.attr[0].length) + strlen(idle_msg.attr[0].payload));

                        printf("IDLE received from client '%s'. Broadcasting to other clients!\n", clients[i].username);

                        // Forward the message to other clients
                        broadcast(clients, max_clients, sock_fd, &idle_msg);
                    }
                }    
                if (--select_ready <= 0)
                    break; // Because we have accurately solved the query of the client who sent data
            }
        }
    }
    return 0;
}
