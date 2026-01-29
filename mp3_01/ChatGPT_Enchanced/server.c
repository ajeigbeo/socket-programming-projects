#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>
#include <sys/select.h>

#define BUFSIZE 516
#define DATASIZE 512
#define MAX_RETRIES 10

// TFTP opcodes
#define RRQ 1
#define WRQ 2
#define DATA 3
#define ACK 4
#define ERROR 5

void handle_client(int sock, struct sockaddr_in *client_addr, socklen_t client_len);
void send_error(int sock, struct sockaddr_in *client_addr, socklen_t client_len, int error_code, const char *error_msg);

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        exit(1);
    }

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        perror("socket");
        exit(1);
    }

    struct sockaddr_in server_addr, client_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons(atoi(argv[1]));

    if (bind(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        exit(1);
    }

    printf("TFTP server listening on port %s\n", argv[1]);

    while (1) {
        socklen_t client_len = sizeof(client_addr);
        char buffer[BUFSIZE];
        ssize_t n = recvfrom(sock, buffer, BUFSIZE, 0, (struct sockaddr *)&client_addr, &client_len);

        if (n < 0) {
            perror("recvfrom");
            continue;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
        } else if (pid == 0) {
            // Child process
            close(sock);
            int new_sock = socket(AF_INET, SOCK_DGRAM, 0);
            if (new_sock < 0) {
                perror("socket");
                exit(1);
            }
            handle_client(new_sock, &client_addr, client_len);
            exit(0);
        }
    }

    close(sock);
    return 0;
}

void handle_client(int sock, struct sockaddr_in *client_addr, socklen_t client_len) {
    char buffer[BUFSIZE];
    ssize_t n;

    // Receive the initial request
    n = recvfrom(sock, buffer, BUFSIZE, 0, (struct sockaddr *)client_addr, &client_len);
    if (n < 0) {
        perror("recvfrom");
        return;
    }

    uint16_t opcode = ntohs(*(uint16_t *)buffer);
    char *filename = buffer + 2;
    char *mode = filename + strlen(filename) + 1;

    if (opcode == RRQ) {
        // Handle Read Request
        FILE *file = fopen(filename, "rb");
        if (!file) {
            send_error(sock, client_addr, client_len, 1, "File not found");
            return;
        }

        uint16_t block = 1;
        int retries = 0;
        char data_buffer[BUFSIZE];
        *(uint16_t *)data_buffer = htons(DATA);

        do {
            *(uint16_t *)(data_buffer + 2) = htons(block);
            size_t bytes_read = fread(data_buffer + 4, 1, DATASIZE, file);

            do {
                n = sendto(sock, data_buffer, bytes_read + 4, 0, (struct sockaddr *)client_addr, client_len);
                if (n < 0) {
                    perror("sendto");
                    fclose(file);
                    return;
                }

                fd_set readfds;
                FD_ZERO(&readfds);
                FD_SET(sock, &readfds);

                struct timeval tv;
                tv.tv_sec = 1;
                tv.tv_usec = 0;

                int ready = select(sock + 1, &readfds, NULL, NULL, &tv);
                if (ready < 0) {
                    perror("select");
                    fclose(file);
                    return;
                } else if (ready == 0) {
                    // Timeout
                    retries++;
                    if (retries >= MAX_RETRIES) {
                        printf("Max retries reached. Closing connection.\n");
                        fclose(file);
                        return;
                    }
                    continue;
                }

                n = recvfrom(sock, buffer, BUFSIZE, 0, (struct sockaddr *)client_addr, &client_len);
                if (n < 0) {
                    perror("recvfrom");
                    fclose(file);
                    return;
                }

                opcode = ntohs(*(uint16_t *)buffer);
                uint16_t received_block = ntohs(*(uint16_t *)(buffer + 2));

                if (opcode == ACK && received_block == block) {
                    retries = 0;
                    break;
                }
            } while (retries < MAX_RETRIES);

            block++;
        } while (!feof(file) && !ferror(file));

        fclose(file);
    } else if (opcode == WRQ) {
        // Handle Write Request
        FILE *file = fopen(filename,"wb");
        if (!file) {
            send_error(sock, client_addr, client_len, 2,"Access violation");
            return;
        }

        uint16_t block_number = 0;
        
        while(1)
        {
            memset(buffer ,0 ,BUFSIZE);

            *(uint16_t *)buffer=htons(ACK); 
            *(uint16_t *)(buffer+2)=htons(block_number);

            n=sendto(sock ,buffer ,4 ,0 ,(struct sockaddr *)client_addr ,client_len); 
            
            if(n<0)
            { 
                perror("sendto"); 
                break; 
            }

            fd_set readfds; 
            
            FD_ZERO(&readfds); 
            
            FD_SET(sock,&readfds); 

            struct timeval tv; 
            
            tv.tv_sec=5; 
            
            tv.tv_usec=0;

            int ready=select(sock+1,&readfds,NULL,NULL,&tv); 
            
            if(ready<0)
            { 
                perror("select"); 
                break; 
                
             }else if(ready==0)
             { 
                 printf("Timeout\n"); 
                 continue; 
             }

             n=recvfrom(sock ,buffer ,BUFSIZE ,0 ,(struct sockaddr *)client_addr ,&client_len); 

             if(n<0)
             { 
                 perror("recvfrom"); 
                 break; 
             }

             opcode=ntohs(*(uint16_t *)buffer); 

             uint16_t received_block_number=ntohs(*(uint16_t *)(buffer+2)); 

             if(opcode==DATA && received_block_number==block_number+1)
             { 
                 fwrite(buffer+4 ,1 ,n-4 ,file); 

                 block_number++; 

                 if(n<516)
                 { 
                     printf("File transfer complete\n"); 
                     break; 
                 }
             }
         }
         fclose(file);   
     } else { send_error(sock ,client_addr ,client_len ,4 ,"Illegal TFTP operation"); }
}

void send_error(int sock ,struct sockaddr_in *client_addr ,socklen_t client_len ,int error_code ,const char *error_msg)
{ char error_buffer[BUFSIZE]; *(uint16_t *)error_buffer=htons(ERROR); *(uint16_t *)(error_buffer+2)=htons(error_code); strcpy(error_buffer+4,error_msg); size_t error_len=4+strlen(error_msg)+1; sendto(sock,error_buffer,error_len ,0,(struct sockaddr*)client_addr ,client_len);}