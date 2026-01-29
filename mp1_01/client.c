#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>

//Gives you access to Internet Domain Sockets. 
//Specially defines sockaddr_in for IPv4 which is more useful than sockaddr from libc.h due to  its more general usecase for TCP/UDP -> IPv4/IPv6 etc..
#include <netinet/in.h> 
#include <arpa/inet.h>  //inet_addr()

//Use "resmon.exe" for monitoring of currently running processes's PIDs and Address in the system
//For TCP we should use only User ports not in use by system, i.e. 0-1023
    //Port 0-1023       Well Defined Ports -> 80 HTTP; 443 for HTTPS; User should never use these
    //Port 1024-49151   User or Registered Ports
    //Port 49152-65535  Dynamic/Ephemeral Ports


// If, Maximum length of Buffer = 100 -> It can only accept 99 characters since last is reserved for \0
#define MAX_LEN 100

void close_socket(int socket_dp){
    printf("[SYSTEM] Exiting Client\n");
    close(socket_dp);
    printf("[SYSTEM] Client Socket Closed\n");
}

int writen(int socket_dp, char* tx_buffer) {
    int num;
    num = send(socket_dp, tx_buffer, strlen(tx_buffer), 0); //Turn off all flags by putting to 0
    
    if(tx_buffer[0] == '\0'){ //Sent only 1 byte which is '\0'
        printf("[TRANSACTION] SENT(%d bytes): %s\n", num, tx_buffer);
        printf("[SYSTEM] [Input Noted! EOF received] Client wants to disconnect\n");
        printf("\n[NOTE] Not waiting for echo of EOF.\n[NOTE] Because if EOF received from server, we assume server quit before client which is a FATAL issue\n");
        return -2;
    }
    else if(num == -1){
        if(errno == EINTR){
            num = writen(socket_dp, tx_buffer);
        }
        if(num == -1){
            printf("[ERROR] Client Error: Unable to send message");
        }
    }    
    else{
        printf("[TRANSACTION] SENT(%d bytes): %s\n", num, tx_buffer);
    }
    
    return num;
}

int writen_old(int socket_dp, char* tx_buffer){
    //Static variables
    static char wr_buffer[MAX_LEN];
    static int buffer_cnt = 0;

    int num = 0;
    char ch;

    for(; buffer_cnt < strlen(tx_buffer)-1; buffer_cnt++){
        num = send(socket_dp, &ch, 1, 0);
        if(num ==  -1){
            if(errno == EINTR)
                num = send(socket_dp, &ch, 1, 0);
            if(num == -1){
                printf("[ERROR] Unable to receive message");
                return -1;
            }
        }
        else if (num == 0){
            printf("[SYSTEM] [Input Noted! Null Character received] Client wants to disconnect\n");
            return -2;
        }
        else("Byte #%d sent: %s\n", (buffer_cnt+1), ch);
        wr_buffer[buffer_cnt] = ch;

        if(ch == '\n'){
            break;
        }
    }
    wr_buffer[buffer_cnt] = '\0';
    printf("Buffer sent: %s\n", wr_buffer);
    return buffer_cnt;
}

int readline(int socket_dp, char* rx_buffer,  int max_size) {
    int num;
    
    memset(rx_buffer, 0, max_size); 

    num = recv(socket_dp, rx_buffer, max_size, 0);
    if(num == 0){
        printf("[FATAL] Server exited before client closed. \n");
        close_socket(socket_dp);
        exit(EXIT_FAILURE);
    }
    else if(num == -1){
        if(errno == EINTR)
            num = readline(socket_dp, rx_buffer, max_size);
        if(num == -1)
            printf("[ERROR] Unable to receive message");
    }
    else if (num > max_size) {
        printf("[ERROR] Client received more bytes than the buffer length");
    }
    else
        printf("[TRANSACTION] RECV(%d bytes): %s\n", num, rx_buffer);

    return num;
}

int main(int argc, char **argv)  {
    
    int client_sock_dp;                                         //Client Socket Descriptor
    int status;                                                 //Connection Status
    int ip_port;
    char tx_buffer[MAX_LEN];
    char rx_buffer[MAX_LEN];
    struct sockaddr_in server_address;

    if(argc != 3) {
        perror("[FATAL] Incorrect Input\necho <IP_address> <IP_port>\nCan use 127.0.0.1 as a default host for IP_address and 8080 for IP_port\n");
        exit(EXIT_FAILURE);
    }
    ip_port = atoi(argv[2]);

    //Create socket for client
    client_sock_dp = socket(AF_INET, SOCK_STREAM, 0);           //0 in protocol to let it select default
    if(client_sock_dp < 0) {
        perror("[FATAL] Unable to create a socket for Client\n");
        exit(EXIT_FAILURE);
    }
    else
        printf("[SYSTEM] Created a Socket [%d] for Client\n", client_sock_dp);

    //Initializing server_address
    //Putting struct server_address to default value -> \0. Remember to default to null and not 0 since 0 has a corresponding meaning
    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;                        // IPv4
    server_address.sin_addr.s_addr = inet_addr(argv[1]);        // The second argument will be the IPv4 Address in string (decimal notation) which we convert to unsigned long binary format
    server_address.sin_port = htons(ip_port);               // Convert to big-endian for network host to read uniformally
    
    //Connecting to socket
    status = connect(client_sock_dp, (struct sockaddr*)&server_address, sizeof(server_address));
    printf("[INFO] Server Address: %s | Socket Port: %d | Connection Status (0: Success | -1: Failed): %d\n", argv[1], ip_port, status);

    if(status ==  -1) {
        perror("[FATAL] Client unable to connect to socket\n");
        close_socket(client_sock_dp);
        exit(EXIT_FAILURE);
    }
    else
        printf("[SYSTEM] Client connected to socket\n");

    while (1) {
        int num_bytes_wr = 0;
        int num_bytes_rd = 0;
        
        printf("\nUser Input: ");
        //Accept input from user
        if(fgets(tx_buffer,MAX_LEN,stdin) == NULL){
            tx_buffer[0] = '\0';
        } 
        printf("\n");
        
        //Write the entry.
        num_bytes_wr = writen(client_sock_dp, tx_buffer);
        
        // -2 signifies null character received and sent to server therefore we can now safely disconnect client
        if(num_bytes_wr == -2){
            break;
        }

        //Receive data from server
        num_bytes_rd = readline(client_sock_dp, rx_buffer, MAX_LEN);

        //Checking if proper read write happening
        if(num_bytes_rd != num_bytes_wr){
            printf("[ERROR] Incorrect read - write. Not reliable! Quitting client");
            break;
        }
    }
    
    /*
    fgets(channel_buffer, 50, stdin); // Even if you enter longer string, only 49 character will be picked up if second argument is 50
    printf("Output is: %s\n", channel_buffer);
    length = strlen(channel_buffer);
    printf("Size is: %d\n", length);
    */

    close_socket(client_sock_dp);
    return 0;
}

//We are doing TEST #3 and #4 together since we are terminating client after text has been entered. We are terminating when client sends a Ctrl+D because that is a EOF and server also disconnects from that client