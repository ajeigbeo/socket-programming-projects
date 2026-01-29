#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <netdb.h>
#include <unistd.h>

#define BUFFER_SIZE 512
#define URL_MAX_LENGTH 2000
#define DOMAIN_MAX_LENGTH 1000
#define DOCUMENT_MAX_LENGTH 1000
#define MESSAGE_MAX_LENGTH 1500

// Function prototypes
void extract_domain_and_document(const char* url, char* domain, char* document);
int create_and_connect_socket(const char* proxy_address, int proxy_port);
void send_http_request(int sockfd, const char* document, const char* domain);
void receive_and_save_response(int sockfd);

int main(int argc, char *argv[]) {
    // Check command line arguments
    if (argc != 4) {
        printf("Usage: ./client <proxy address> <proxy port> <URL to retrieve>\nExample: ./client 127.0.0.1 5000 www.example.com\n");
        exit(1);
    }

    const char* proxy_address = argv[1];
    int proxy_port = atoi(argv[2]);
    const char* url = argv[3];

    char domain[DOMAIN_MAX_LENGTH] = {0};
    char document[DOCUMENT_MAX_LENGTH] = {0};

    printf("[SYSTEM] Starting HTTP client...\n");
    printf("Proxy address: %s | Proxy port: %d | URL to retrieve: %s\n", proxy_address, proxy_port, url);

    // Extract domain and document from URL
    printf("\n[SYSTEM] Parsing URL...\n");
    extract_domain_and_document(url, domain, document);
    printf("Extracted domain: %s | Extracted document path: /%s\n", domain, document);


    // Create socket and connect to proxy
    printf("\n[SYSTEM] Connecting to proxy server...\n");
    int sockfd = create_and_connect_socket(proxy_address, proxy_port);
    printf("Connected successfully to proxy server.\n");

    // Send HTTP GET request
    printf("\n[SYSTEM] Sending HTTP GET request...\n");
    send_http_request(sockfd, document, domain);

    // Receive response and save to file
    printf("\n[SYSTEM] Receiving response from server...\n");
    receive_and_save_response(sockfd);

    printf("\n[SYSTEM] Closing connection...\n");
    close(sockfd);
    printf("Connection closed. Client operation completed.\n");
    return 0;
}

// Function to extract domain and document from URL
void extract_domain_and_document(const char* url, char* domain, char* document) {
    int i = 0, j = 0;
    
    // Extract domain
    while (url[i] != '/' && url[i] != '\0') {
        domain[i] = url[i];
        i++;
    }
    domain[i] = '\0';
    
    // Skip the '/'
    if (url[i] == '/') {
        i++;
    }
    
    // Extract document
    while (url[i] != '\0') {
        document[j] = url[i];
        i++;
        j++;
    }
    document[j] = '\0';

    printf("URL parsing completed.\n");
}

// Function to create socket and connect to proxy
int create_and_connect_socket(const char* proxy_address, int proxy_port) {
    int sockfd;
    struct sockaddr_in proxy_addr;
    struct hostent *server;

    // Create socket
    if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("[FATAL] Socket creation failed");
        exit(1);
    }
    printf("Socket created successfully.\n");

    // Get host by name
    //printf("Resolving proxy hostname...\n");
    server = gethostbyname(proxy_address);
    if (server == NULL) {
        fprintf(stderr, "[FATAL] Proxy hostname could not be resolved\n");
        exit(1);
    }
    printf("Proxy hostname resolved successfully.\n");

    // Set up the proxy address structure
    memset(&proxy_addr, 0, sizeof(proxy_addr));
    proxy_addr.sin_family = AF_INET;
    proxy_addr.sin_port = htons(proxy_port);
    memcpy(&proxy_addr.sin_addr.s_addr, server->h_addr, server->h_length);

    // Connect to the proxy
    printf("Attempting to connect to proxy...\n");
    if (connect(sockfd, (struct sockaddr*)&proxy_addr, sizeof(proxy_addr)) < 0) {
        perror("[FATAL] Connection to proxy failed");
        exit(1);
    }
    printf("Connection to proxy established successfully.\n");

    return sockfd;
}

// Function to send HTTP GET request
void send_http_request(int sockfd, const char* document, const char* domain) {
    char message[MESSAGE_MAX_LENGTH];

    // Construct HTTP GET request
    snprintf(message, sizeof(message), 
             "GET /%s HTTP/1.0\r\nHost: %s\r\nUser-Agent: HTMLGET 1.0\r\n\r\n",
             document, domain);

    printf("Constructed HTTP GET request:\n%s", message);

    // Send the request
    printf("Sending request to proxy...\n");
    if (send(sockfd, message, strlen(message), 0) == -1) {
        perror("[FATAL] Failed to send request to proxy");
        exit(1);
    }
    printf("Request sent successfully.\n");
}

// Function to receive response and save to file
void receive_and_save_response(int sockfd) {
    FILE *file;
    char buffer[BUFFER_SIZE];
    int bytes_received;
    int total_bytes = 0;
    
    file = fopen("recvfile", "w");
    if (file == NULL) {
        perror("[FATAL] Failed to open file for writing");
        exit(1);
    }
    printf("Opened file 'recvfile' for writing successfully.\n");

    printf("\nReceiving data from proxy...\n");
    // Receive data from proxy and save it to file
    while ((bytes_received = recv(sockfd, buffer, sizeof(buffer), 0)) > 0) {
        fwrite(buffer, 1, bytes_received, file);
        total_bytes += bytes_received;
        //printf("Received %d bytes. Total: %d bytes.\n", bytes_received, total_bytes);
    }

    if (bytes_received < 0) {
        perror("[FATAL] Failed to receive data from proxy");
    } else {
        printf("Finished receiving data. Total bytes received: %d\n\n", total_bytes);
    }

    fclose(file);
    printf("File closed. Data saved successfully.\n");
}