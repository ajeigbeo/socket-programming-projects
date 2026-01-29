#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/wait.h> // waitpid()
//#include <sys/types.h>

#define MAX_LEN 100
static int client_counter = 0;

void close_socket(int socket_dp) {
    printf("[SYSTEM] Exiting Server\n");
    close(socket_dp);
    printf("[SYSTEM] Server Socket Closed\n");
}

void close_client(int socket_dp) {
    close(socket_dp);
    printf("[SYSTEM] Closed Client Socket\n");
}

/* ZOMBIE PROCESS KILL
//Supposed to be called by the parent to close the child process when signal SIGCHILD is received 
void close_child(int sig){
    while(waitpid(-1, NULL, WNOHANG) > 0);
}
*/

int writen(int socket_dp, char* tx_buffer) {
    int num = 0;
    num = send(socket_dp, tx_buffer, strlen(tx_buffer), 0);

    if(num == -1){
        if(errno == EINTR){
            num = writen(socket_dp, tx_buffer);
        }
        if(num == -1){
            printf("[ERROR] Server Error: Unable to send message");
        }
    }
    else{
        printf("[TRANSACTION] SENT(%d bytes): %s\n", num, tx_buffer);
    }
    
    return num;
}

int readline(int socket_dp, char* rx_buffer, int max_size) {
    int num = 0;

    /*VERY IMPORTANT: memset(rx_buffer, 0, max_size); 
    Explanation: Supposedly sent a 15 byte packet earlier. Now when you are sending 5 byte packet, 
    the further 10 bytes will always be there and will lead to error in num of bytes sent and received
    */
    memset(rx_buffer, 0, max_size); 
    
    num = recv(socket_dp, rx_buffer, max_size, 0);

    if(num == 0){
        printf("\n[TRANSACTION] RECV(%d bytes): %s\n", num, rx_buffer);
        printf("[SYSTEM] Client %d going to quit", client_counter);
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
    else{
        printf("\n[TRANSACTION] RECV(%d bytes): %s\n", num, rx_buffer);
    }

    return num;
}

int readline_old(int socket_dp, char* rx_buffer, int max_size) {
    //Static variables
    static char rd_buffer[MAX_LEN];
    static int buffer_cnt = 0;
    
    int num = 0;
    char ch;

    for(; buffer_cnt < max_size-1; buffer_cnt++){
        num = recv(socket_dp, &ch, 1, 0);
        if(num ==  -1){
            if(errno == EINTR)
                num = recv(socket_dp, &ch, 1, 0);
            if(num == -1){
                printf("[ERROR] Unable to receive message");
                return -1;
            }
        }
        else if (num == 0){
            printf("[SYSTEM] Client %d going to quit", client_counter);
            close_socket(socket_dp);
            return 0;
        }

        rd_buffer[buffer_cnt] = ch;

        if(ch == '\n'){
            break;
        }
    }
    rd_buffer[buffer_cnt] = '\0';
    return buffer_cnt;
}

int main(int argc, char **argv) {

    int server_sock_dp;
    int status;
    int ip_port;
    struct sockaddr_in server_address;

    if(argc != 2) {
        perror("[FATAL] Incorrect Input\n echos <IP_port>\nCan use 8080 as a default port\n");
        exit(EXIT_FAILURE);
    }

    ip_port = atoi(argv[1]);

    //Create socket for server
    server_sock_dp = socket(AF_INET, SOCK_STREAM, 0);
    if(server_sock_dp < 0){
        perror("[FATAL] Unable to create a socket for Server\n");
        exit(EXIT_FAILURE);
    }
    else{
        printf("[SYSTEM] Created a Socket [%d] for Server\n", server_sock_dp);
    }

    //Initialize server address
    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_ANY);
    server_address.sin_port = htons(ip_port);  

    //Connecting to socket
    status = bind(server_sock_dp, (struct sockaddr*)&server_address, sizeof(server_address));
    printf("[INFO] Server Address: %s | Socket Port: %d | Connection Status (0: Success | -1: Failed): %d\n", argv[1], ip_port, status);
    if(status == -1){
        perror("[FATAL] Could not bind server\n");
        close_socket(server_sock_dp);
        exit(EXIT_FAILURE);
    }
    else{
        printf("[SYSTEM] Server binded properly at port %d\n", ip_port);
    }

    //Listening on the socket
    /*
    Will allow upto 5 connections only at once. 
    If more connection comes, client will receive the error "ECONNREFUSED"
    */
    if(listen(server_sock_dp, 5) < 0){ 
        perror("[FATAL] Could not listen to the socket");
        close_socket(server_sock_dp);
        exit(EXIT_FAILURE);
    }
    else{
        printf("[SYSTEM] Listening ...\n");
    }

    while(1){
        struct sockaddr_in client_address;
        int client_addr_size = sizeof(client_address);
        
        int client_sock_dp = accept(server_sock_dp, (struct sockaddr*)&client_address, &client_addr_size);
        if(client_sock_dp < 0) {
            perror("[ERROR] ACCEPT Failed. Trying with next client in listening queue\n");
            continue; //Even if accept fails, we should still look for other clients trying to connect
        }
        else {
            printf("[SYSTEM] Connection to Client %d. IP Address: %s | Socket: %d\n", (client_counter+1), inet_ntoa(client_address.sin_addr), client_sock_dp);
        }
        
        int client_id = ++client_counter; //For child process to keep track of its client_id 

        //Start a child process
        /*
        fork(): starts a child process of the parent with the snapshot of all the things active at that time in the parent 
        pid == -1   implies Error in Forking
        pid == 0    implies Child has a PID of 0
        pid > 0     implies Parent gets a Process ID (PID) of the child
        */
        
        pid_t pid = fork();
        //ERROR IN FORKING
        if(pid == -1){ 
            perror("[ERROR] Forking Failed. Disconnecting Client socket\n");
            close_client(client_sock_dp);
        }
        //CHILD PROCESS
        else if(pid == 0){
            close(server_sock_dp);
            
            char buffer[MAX_LEN]; //Unique buffer for child to write and store its stuff in.
            
            while(1){
                int num_bytes_wr = 0;
                int num_bytes_rd = 0;
                
                num_bytes_rd = readline(client_sock_dp, buffer, MAX_LEN);
                if (num_bytes_rd <= 0){
                    break; // Client disconnected
                }

                num_bytes_wr = writen(client_sock_dp, buffer);

                //Check for proper write
                if(num_bytes_wr != num_bytes_rd){
                    printf("[ERROR] Incorrect write corresponding to read for Client #%d\n", client_id);
                    break;
                }
            }

            //Once all done -> disconnect client
            printf("[SYSTEM] Closing Client #%d on socket %d\n", client_id, client_sock_dp);
            close_client(client_sock_dp);
            exit(EXIT_SUCCESS);
        }
        //PARENT PROCESS
        else{ 
            close(client_sock_dp); //Used close and not close_socket() because client is still running in child process
        }
        
        //LOOK INTO HOW TO INTEGRATE
        //close_socket(server_sock_dp);
    }
    return 0;
}
