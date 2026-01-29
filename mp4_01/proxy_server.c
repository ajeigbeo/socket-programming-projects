#include <stdlib.h>
#include <unistd.h>
#include <netdb.h>
#include <stdio.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <errno.h>
#include <ctype.h>
#include <string.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <time.h>
#include <signal.h>
#include <assert.h>

#define _XOPEN_SOURCE           // enable more freedom on system headers, especially - strptime - to parse time strings

//KARTIKEYA:
#define CACHE_SIZE 10           // maximum entries in Cache
#define BUFFER_SIZE 2000000     // approx 2MB file can be retrieved from the web

// Cache Operations 
#define CACHE_ADD 0             
#define CACHE_DELETE 2
#define CACHE_CHECK 1
#define CACHE_UPDATE 10

// Conditional GET
#define USE_CONDITIONAL_GET 0   // Set to 0 to disable conditional GET for expired items

fd_set master_fds, read_fds;    // manage multiple fd with select()
int cache_entry_count = 0;      // current entries in cache 
int current_test_mode = 0;      // Test Case #4, #5 or #6 (0 means default)

// Structure representing a request line, containing info about requested resource
typedef struct {
    char *address;
    char *document;
    time_t expiry;
    struct tm last_modified;
    struct tm *last_accessed;
} RequestLine;

// Structure representing a cache entry (Cache is doubly-linked list)
typedef struct CacheEntry {
    struct CacheEntry *previous;
    struct CacheEntry *next;
    RequestLine request;
} CacheEntry;

CacheEntry *cache_front = NULL; 

// Function prototypes  
void trim_whitespace(char *input);
RequestLine parse_request(char *input);
void apply_test_mode_to_entry(CacheEntry *entry, int mode, time_t now);
void setup_test_mode(int mode);
int cache_operation(int operation, RequestLine request);
void send_to_client(int client_fd, RequestLine request);
void receive_from_server(int server_fd, RequestLine request, int client_fd, int is_conditional_get);
void print_cache_entries();
void handle_request(RequestLine request, int client_fd, int cache_status);


// Function: Trim whitespace from a string
void trim_whitespace(char *input) {
    char *new = input, *prev = input;
    while (*prev != 0) {
        *new = *prev++;
        if (*new != ' ') new++;
    }
    *new = 0;
}

// Function: Parse the HTTP request
RequestLine parse_request(char *input) {
    char *token;
    token = strtok(strdup(input), "\r\n");
    RequestLine request = {0}; // Initialize

    while (token != NULL) {
        if (strncmp(token, "GET", 3) == 0) {
            char *temp = token + 4;
            temp[strlen(temp) - 8] = '\0';
            request.document = strdup(temp);
        } else if (strncmp(token, "Host: ", 6) == 0) {
            request.address = strdup(token + 6);
        }
        token = strtok(NULL, "\r\n");
    }

    request.expiry = 0;
    trim_whitespace(request.address);
    trim_whitespace(request.document);
    return request;
}

void apply_test_mode_to_entry(CacheEntry *entry, int mode, time_t now) {
    switch (mode) {
        case 0:
            // Do nothing, use original values
            break;
        case 4:
            entry->request.expiry = now + 120;  // 2 minutes more than access time
            break;
        case 5:
            entry->request.expiry = 0;  // NULL
            entry->request.last_modified = *gmtime(&now);
            entry->request.last_modified.tm_mday -= 29;  // Less than 30 days ago
            mktime(&entry->request.last_modified);
            break;
        case 6:
            entry->request.expiry = 0;  // NULL
            entry->request.last_modified = *gmtime(&now);
            entry->request.last_modified.tm_mon -= 2;  // More than 2 months ago
            mktime(&entry->request.last_modified);
            break;
    }
}

void setup_test_mode(int mode) {
    current_test_mode = mode;
    CacheEntry *current = cache_front;
    time_t now;
    time(&now);

    while (current != NULL) {
        apply_test_mode_to_entry(current, mode, now);
        current = current->next;
    }
    printf("Test mode %d configured\n", mode);
}


/*
void setup_test_mode(int mode) {
    CacheEntry *current = cache_front;
    time_t now;
    time(&now);

    while (current != NULL) {
        switch (mode) {
            case 0:
                // Do nothing!
                break;
            case 4:
                current->request.expiry = now + 120;  // 2 minutes more than access time
                break;
            case 5:
                current->request.expiry = 0;  // NULL
                current->request.last_modified = *gmtime(&now);
                current->request.last_modified.tm_mday -= 29;  // Less than 30 days ago
                mktime(&current->request.last_modified);
                break;
            case 6:
                current->request.expiry = 0;  // NULL
                current->request.last_modified = *gmtime(&now);
                current->request.last_modified.tm_mon -= 2;  // More than 2 months ago
                mktime(&current->request.last_modified);
                break;
            default:
                printf("Invalid test mode\n");
                return;
        }
        current = current->next;
    }
    printf("Test mode %d configured\n", mode);
}
*/

// Function: Perform cache operations
int cache_operation(int operation, RequestLine request) {
    CacheEntry *current, *temp1, *temp2;
    int i;

    switch (operation) {
        case CACHE_ADD:
            // Add an entry to cache
            printf("\n[CACHE] Adding requested item to cache ...\n");
            current = (CacheEntry*)malloc(sizeof(CacheEntry));
            current->request = request;
            time_t now;
            time(&now);
            current->request.last_accessed = gmtime(&now);

            // Apply test mode configuration
            apply_test_mode_to_entry(current, current_test_mode, now);

            // UNCOMMENT below 3 lines for implementing the guidelines from problem statement
            /*
            if(current->request.expiry == NULL && current->request.last_modified == NULL) {
                printf("[CACHE] Cannot proxy the request entry into the cache as the expiry and last_modified headers are both missing!");
                return 0;        
            }
            */

            if (cache_front == NULL) {
                current->previous = NULL;
                current->next = NULL;
                cache_front = current;
            } else {
                cache_front->previous = current;
                current->previous = NULL;
                current->next = cache_front;
                cache_front = current;
            }

            cache_entry_count++;
            
            if (cache_entry_count > CACHE_SIZE) {
                // LRU eviction
                current = cache_front;
                for (i = 0; i < CACHE_SIZE - 1; i++) {
                    current = current->next;
                }
                current->next = NULL;
                cache_entry_count = CACHE_SIZE;
                printf("Cache Full Detected -> LRU item evicted from cache\n");
            }

            printf("Item added to cache\n");
            return 0;

        case CACHE_DELETE:
            // Delete an entry from cache
            printf("\n[CACHE] Deleting requested item from cache ...\n");
            current = cache_front;
            while (current != NULL) {
                if (strcmp(current->request.document, request.document) == 0 &&
                    strcmp(current->request.address, request.address) == 0) {
                    temp1 = current->previous;
                    temp2 = current->next;
                    if (temp1 != NULL) temp1->next = temp2;
                    else cache_front = temp2;
                    if (temp2 != NULL) temp2->previous = temp1;
                    cache_entry_count--;
                    printf("Item deleted from cache\n");
                    break;
                }
                current = current->next;
            }
            break;

        case CACHE_CHECK:
            // Check if it's a cache hit or miss
            printf("\n[CACHE] Checking if requested item in cache ...\n");
            current = cache_front;
            while (current != NULL) {
                if (strcmp(current->request.address, request.address) == 0 &&
                    strcmp(current->request.document, request.document) == 0) {
                    time_t present;
                    time(&present);
                    struct tm *current_time = gmtime(&present);
                    char time_buffer[100];
                    strftime(time_buffer, sizeof(time_buffer), "%a, %d %b %Y %H:%M:%S %Z", current_time);
                    printf("Current time: %s\n", time_buffer);
                    printf("Item present in cache\n");

                    if (current->request.expiry != 0) {
                        //Expired Header Exists
                        printf("Expired Header exists!\n");
                        if (present > current->request.expiry) {
                            printf("Expired\n");
                            return 1;
                        } else {
                            printf("Not expired\n");
                            return 0;
                        }
                    } else {
                        // If Expires header doesn't exist
                        printf("Expired Header does not exist! Checking using Last Modified Header!\n");
                        time_t last_modified = mktime(&current->request.last_modified);
                        time_t last_accessed = mktime(current->request.last_accessed);
                        
                        if (difftime(present, last_modified) > 30 * 24 * 60 * 60 &&  // More than 1 month old
                            difftime(present, last_accessed) <= 24 * 60 * 60) {      // Accessed within 24 hours
                            printf("Not expired\n");
                            return 0;
                        } else {
                            printf("Expired\n");
                            return 1;
                        }
                    }
                }
                current = current->next;
            }
            return 2;

        case CACHE_UPDATE:
            // Update an entry in the cache
            printf("\n[CACHE] Updating requested item in the cache ...\n");
            current = cache_front;
            while (current != NULL) {
                if (strcmp(current->request.address, request.address) == 0 &&
                    strcmp(current->request.document, request.document) == 0) {
                    time_t present;
                    time(&present);
                    current->request.last_accessed = gmtime(&present);

                    // Apply test mode configuration
                    apply_test_mode_to_entry(current, current_test_mode, present);
                }
                current = current->next;
            }
            break;

        default:
            return 1;
    }
    return 0;
}

// Function: Send data to client
void send_to_client(int client_fd, RequestLine request) {
    printf("\n[SYSTEM] Sending webpage to client ...\n");
    char document_path[strlen(request.document)];
    char buffer[512];
    int k;
    char *file_path = malloc(strlen(request.address) + strlen(request.document) + 1);

    strcpy(document_path, request.document);
    strcpy(file_path, request.address);

    for (k = 0; k < strlen(document_path); k++) {
        if (document_path[k] == '/') {
            document_path[k] = '_';
        }
    }

    strcat(file_path, document_path);
    trim_whitespace(file_path);

    FILE *file = fopen(file_path, "rb");
    if (file != NULL) {
        while (fread(buffer, sizeof(buffer), 1, file) > 0) {
            if (send(client_fd, buffer, sizeof(buffer), 0) == -1) {
                perror("Send error");
                exit(1);
            }
        }
    }

    FD_CLR(client_fd, &master_fds);
    close(client_fd);
    free(file_path);
}

// Function: Receive data from server
void receive_from_server(int server_fd, RequestLine request, int client_fd, int is_conditional_get) {
    printf("\n[SYSTEM] Receiving from server ...\n");
    char *file_name = malloc(strlen(request.address) + strlen(request.document) + 1);
    char document[strlen(request.document)], content[BUFFER_SIZE], temp_string[10];
    int bytes_received, i, expiry_check = 0, webcode_check = 0;
    char *expiry = NULL, *webcode = NULL, *last_modified = NULL, *temp_webcode = NULL, *temp_content = NULL;

    strcpy(file_name, request.address);
    strcpy(document, request.document);
    for (i = 0; i < strlen(document); i++) {
        if (document[i] == '/') document[i] = '_';
    }
    strcat(file_name, document);
    trim_whitespace(file_name);

    sprintf(temp_string, "tempfile%d", client_fd);
    FILE *temp_file = fopen(temp_string, "wb");
    memset(content, 0, BUFFER_SIZE);

    while ((bytes_received = recv(server_fd, content, BUFFER_SIZE, 0)) > 0) {
        if (webcode_check == 0) {
            webcode_check = 1;
            temp_webcode = strtok(strdup(content), "\r\n");
            *(temp_webcode + 12) = '\0';
            webcode = temp_webcode + 9;
        }
        if (expiry_check == 0) {
            temp_content = strtok(strdup(content), "\r\n");
            while (temp_content != NULL) {
                if (strncmp(temp_content, "Last-Modified: ", 15) == 0) {
                    last_modified = temp_content + 15;
                }
                if (strncmp(temp_content, "Expires: ", 9) == 0 || strncmp(temp_content, "expires: ", 9) == 0) {
                    expiry_check = 1;
                    expiry = temp_content + 9;
                    break;
                }
                temp_content = strtok(NULL, "\r\n");
            }
        }
        fwrite(content, 1, bytes_received, temp_file);
        memset(content, 0, BUFFER_SIZE);
    }
    fclose(temp_file);

    struct tm time_struct;
    memset(&time_struct, 0, sizeof(struct tm));
    printf("Expiry Date of page is: %s\n", expiry);

    if (strcmp(webcode, "304") != 0) {
        if (expiry != NULL && strcmp(expiry, "-1") != 0) {
            strptime(expiry, "%a, %d %b %Y %H:%M:%S %Z", &time_struct);
            request.expiry = mktime(&time_struct);
        } else if (last_modified != NULL && strcmp(last_modified, "-1") != 0) {
            printf("Last modified date of page is: %s\n", last_modified);
            strptime(last_modified, "%a, %d %b %Y %H:%M:%S %Z", &time_struct);
            request.last_modified = time_struct;
            request.expiry = 0;
        } else {
            request.expiry = 0;
            request.last_modified.tm_mon = -1;
        }
    }

    close(server_fd);
    printf("Response from webserver %s\n", webcode);

    if (bytes_received < 0) {
        perror("Receive Error!\n");
        exit(0);
    } else {
        if (strcmp(webcode, "304") != 0) {
            if (access(file_name, F_OK) != -1)
                if (remove(file_name) != 0)
                    printf("Error: File can't be deleted\n");
            if (rename(temp_string, file_name) != 0)
                printf("Error: File can't be renamed\n");
        }
        if (strcmp(webcode, "304") == 0)
            cache_operation(CACHE_UPDATE, request);
        if (strcmp(webcode, "304") != 0) {
            /*
            if (is_conditional_get == 0)
                cache_operation(CACHE_DELETE, request);
            if (is_conditional_get == 1)
                cache_operation(CACHE_DELETE, request);
            */
            cache_operation(CACHE_DELETE, request);  // Commented lines replacement         
            cache_operation(CACHE_ADD, request);
        }
        send_to_client(client_fd, request);
        printf("Transferred page to the client\n\n");
    }
}

// Function: Print Cache Entries
void print_cache_entries() {
    CacheEntry *current = cache_front;
    int entry_count = 0;
    char access_date[80], expiry_date[80], last_modified_date[80];

    printf("\n[CACHE] Cache contains %d entries:\n", cache_entry_count);

    while (current != NULL) {
        strftime(access_date, sizeof(access_date), "%a, %d %b %Y %H:%M:%S GMT", current->request.last_accessed);
        
        if (current->request.expiry != 0) {
            strftime(expiry_date, sizeof(expiry_date), "%a, %d %b %Y %H:%M:%S GMT", gmtime(&current->request.expiry));
        } else {
            strcpy(expiry_date, "-1");
        }

        if (current->request.last_modified.tm_year != 0) {
            strftime(last_modified_date, sizeof(last_modified_date), "%a, %d %b %Y %H:%M:%S GMT", &current->request.last_modified);
        } else {
            strcpy(last_modified_date, "N/A");
        }

        entry_count++;
        
        //Comment below 5 lines for Test #3
        printf("Entry %d:\n", entry_count);
        printf("\tURL: %s%s\n", current->request.address, current->request.document);
        printf("\tAccess Date: %s\n", access_date);
        printf("\tExpiration Date: %s\n", expiry_date);
        printf("\tLast Modified Date: %s\n\n", last_modified_date);
        
        //Uncomment below line for Test #3
        //printf("Entry %d: %s%s\n", entry_count, current->request.address, current->request.document);
        
        current = current->next;
        
    }
    printf("\n");
}

// Function to handle client request
void handle_request(RequestLine request, int client_fd, int cache_status) {
    struct addrinfo hints, *servinfo, *p;
    int server_fd, getaddrinfo_result;
    char *document = request.document, *message, *format;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if ((getaddrinfo_result = getaddrinfo(request.address, "80", &hints, &servinfo)) != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(getaddrinfo_result));
        exit(1);
    }

    for (p = servinfo; p != NULL; p = p->ai_next) {
        if ((server_fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {
            perror("client: socket");
            continue;
        }
        if (connect(server_fd, p->ai_addr, p->ai_addrlen) == -1) {
            close(server_fd);
            perror("client: connect");
            continue;
        }
        break;
    }

    freeaddrinfo(servinfo);

    if (document == NULL)
        document = "";
    else if (*document == '/')
        document++;

    CacheEntry *cache_entry = cache_front;
    while (cache_entry != NULL) {
        if (strcmp(cache_entry->request.address, request.address) == 0 &&
            strcmp(cache_entry->request.document, request.document) == 0)
            break;
        cache_entry = cache_entry->next;
    }

    printf("Cache Status: ");
    switch(cache_status) {
        case 0:     
            printf("Not Expired\n");    
            break;
        case 1:     
            printf("Expired\n");        
            break;
        case 2:     
            printf("New Request\n");    
            break;
        default:    
            printf("Unknown\n");
    }

    if (cache_entry != NULL && cache_status == 0) {
        printf("\n\n[CACHE HIT] Initiating transfer to client\n");
        send_to_client(client_fd, request);
        printf("Transferred page to the client\n\n");
    } else if (cache_status == 2 || (cache_status == 1 && !USE_CONDITIONAL_GET)) {
        printf("\nGET request to web server\n");
        format = "GET /%s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\n\r\n";
        message = malloc(strlen(format) + strlen(document) + strlen(request.address) + strlen("TEAM01") - 5);
        sprintf(message, format, document, request.address, "TEAM01");
        if (send(server_fd, message, strlen(message), 0) == -1) {
            perror("Error: Send failed");
            exit(1);
        } else {
            receive_from_server(server_fd, request, client_fd, 0);
        }
    } else if (cache_status == 1 && USE_CONDITIONAL_GET) {
        printf("\nConditional GET!\n");
        format = "GET /%s HTTP/1.0\r\nHost: %s\r\nIf-Modified-Since: %s\r\n\r\n";
        char time_buffer[100];
        struct tm *time_info;

        if (cache_entry->request.expiry) {
            time_info = gmtime(&cache_entry->request.expiry);
            strftime(time_buffer, sizeof(time_buffer), "%a, %d %b %Y %H:%M:%S %Z", time_info);
            printf("Sending expiry time for conditional GET to server. Expire time is: %s\n", time_buffer);
        } else if (cache_entry->request.last_modified.tm_mon > 0) {
            strftime(time_buffer, sizeof(time_buffer), "%a, %d %b %Y %H:%M:%S %Z", &cache_entry->request.last_modified);
            printf("Sending last modified time for conditional GET to server. Last modified time is: %s\n", time_buffer);
        } else {
            strftime(time_buffer, sizeof(time_buffer), "%a, %d %b %Y %H:%M:%S %Z", cache_entry->request.last_accessed);
            printf("Sending last accessed time for conditional GET to server. Last accessed time is: %s\n", time_buffer);
        }

        message = malloc(strlen(format) + strlen(request.address) + strlen(document) + strlen(time_buffer));
        sprintf(message, format, document, request.address, time_buffer);
        printf("\nConditional GET Message to server: %s\n", message);

        if (send(server_fd, message, strlen(message), 0) == -1) {
            perror("Error: Send failed");
            exit(1);
        } else {
            receive_from_server(server_fd, request, client_fd, 1);
        }
    }
}

int main(int argc, char const *argv[]) {
    int i, bytes_received, fdmax, server_socket, client_socket, cache_status;
    char buffer[BUFFER_SIZE];
    unsigned int client_len;
    struct sockaddr_in server_addr, client_addr;
    struct hostent *server;

    if (argc != 3) {
        fprintf(stderr, "Usage: %s <IP> <Port>\n", argv[0]);
        exit(1);
    }

    unsigned int port = atoi(argv[2]);
    server = gethostbyname(argv[1]);
    if (server == NULL) {
        fprintf(stderr, "ERROR: No such host\n");
        exit(1);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    memcpy(&server_addr.sin_addr.s_addr, server->h_addr, server->h_length);

    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("Error: Socket creation failed");
        exit(1);
    }

    int enable = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int));

    if (bind(server_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("ERROR: Socket Binding failed");
        exit(1);
    }

    if (listen(server_socket, 10) < 0) {
        perror("ERROR: Socket Listen failed");
        exit(1);
    }

    printf("\n#####################################################\n");
    printf("       Proxy Server has started successfully\n");
    printf("#####################################################\n");

    printf("Enter test mode (0, 4, 5, or 6): ");
    scanf("%d", &current_test_mode);
    setup_test_mode(current_test_mode);

    FD_ZERO(&master_fds);
    FD_ZERO(&read_fds);
    FD_SET(server_socket, &master_fds);
    fdmax = server_socket;

    while (1) {
        read_fds = master_fds;
        if (select(fdmax + 1, &read_fds, NULL, NULL, NULL) == -1) {
            perror("ERROR: Select failed");
            exit(1);
        }

        for (i = 0; i <= fdmax; i++) {
            if (FD_ISSET(i, &read_fds)) {
                if (i == server_socket) {
                    client_len = sizeof(client_addr);
                    client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);
                    if (client_socket == -1) {
                        perror("ERROR: Accept failed");
                    } else {
                        FD_SET(client_socket, &master_fds);
                        printf("\n#################### Starting #######################\n");
                        printf("[SYSTEM] New client connection established\n\n");
                        if (client_socket > fdmax) {
                            fdmax = client_socket;
                        }
                    }
                } else {
                    bytes_received = recv(i, buffer, BUFFER_SIZE, 0);
                    if (bytes_received < 0) {
                        perror("ERROR: Receive failed");
                        exit(1);
                    } else if (bytes_received > 0) {
                        if (strncmp(buffer, "GET", 3) == 0) {
                            RequestLine request = parse_request(buffer);
                            printf("Address of the Document: %s\n", request.address);
                            printf("Document: %s\n\n", request.document);
                            cache_status = cache_operation(CACHE_CHECK, request);
                            if (cache_status == 2) {
                                printf("Item not present in Cache\n");
                            }
                            handle_request(request, i, cache_status);

                            print_cache_entries();
                            printf("#################### Complete #######################\n");
                        }
                    }
                }
            }
        }
    }

    close(server_socket);
    return 0;
}