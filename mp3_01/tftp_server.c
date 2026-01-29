#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h> // Zombie Process sig-handler()
#include <bits/sigaction.h>
#include <asm-generic/signal-defs.h>

// Server Config ->
#define MAX_BUFFER_LEN 520
#define MAX_DATA 512

// Timeout -> 
#define TIMEOUT 1
#define MAX_TIMEOUTS 10

// Opcode ->
#define RRQ 1
#define WRQ 2
#define DATA 3
#define ACK 4
#define ERROR 5

// Mode ->
#define INVALID_MODE 0
#define NETASCII 1 
#define OCTET 2

int next_char = -1;

void handle_error(int socket, struct sockaddr_in *client_addr, socklen_t client_size, int error_code, const char *error_msg)
{
    char err_buf[MAX_BUFFER_LEN];
    memset(err_buf, 0, sizeof(err_buf));
    
    err_buf[1] = ERROR; // OPCODE FOR ERROR
    err_buf[3] = error_code;
    
    strcpy(&err_buf[4], error_msg);
    size_t len_error_msg = strlen(error_msg);
    
    if (sendto(socket, err_buf, len_error_msg + 5, 0, (struct sockaddr *)client_addr, client_size) < 0)
    {
        printf("[FATAL] Unable to send error message\n");
		close(socket);
		exit(EXIT_FAILURE);
    }
}

int timeout_check(int socket)
{
	fd_set read_fds;
	struct timeval timeout;
	
	FD_ZERO(&read_fds);
	FD_SET(socket, &read_fds);
	
	timeout.tv_sec = TIMEOUT;
	timeout.tv_usec = 0;
	
	int result = select(socket + 1, &read_fds, NULL, NULL, &timeout);

	return result; // 0: Timeout | >0 : Readable | <0 : Error Occured
}

void sigchld_handler(int signum)
{
	int saved_errno = errno; //Might be changed by waitpid(), therefore save it in temp
	
	pid_t pid;
	
	// Kill inactive processes
	while((pid = waitpid(-1, NULL, WNOHANG))>0)
	{
		printf("[SYSTEM] Terminated Child PID: %d\n",pid);
	}
	errno = saved_errno;
}


int main(int argc,char *argv[])
{
	if (argc != 3) 
	{
       	printf("[FATAL] Usage: ./tftp_server <IP_address> <PortNumber>\nExample: ./tftp_server 127.0.0.1 20000\n");
       	exit(EXIT_FAILURE);
 	}

	int if_big_files;	
	printf("Are you trying to send or receive a big file? Enter 1 for YES or 0 for NO: ");
	scanf("%d", &if_big_files);
	
	struct sockaddr_in server_addr, client_addr;
	
	// Clearing the server and client address
	memset(&server_addr, 0, sizeof(server_addr));
	memset(&client_addr, 0, sizeof(client_addr));	

	// Server Address Initialization
	server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	server_addr.sin_port = htons(atoi(argv[2])); 

	// RX Control Variables
	int rx_bytes;
	char rx_buffer[MAX_BUFFER_LEN];
	memset(rx_buffer, 0, sizeof(rx_buffer));
	
	// TX Control Variables
	char tx_buffer[MAX_BUFFER_LEN];
	

	int child_socket;
	char data_sent[MAX_DATA];

    
	// Handle zombie processes and kill them
	struct sigaction sa;
	sa.sa_handler = sigchld_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	if (sigaction(SIGCHLD, &sa, NULL) == -1)
	{
		printf("[FATAL] Failed to kill zombie child processes\n");
		exit(EXIT_FAILURE);
	}
	
	// Assigning socket to server
	int server_socket = socket(AF_INET, SOCK_DGRAM,0);
	if(server_socket < 0)
	{
		printf("[FATAL] Failed to assign a UDP socket to server\n");
		exit(EXIT_FAILURE);
	}
	else
	{
		printf("[SYSTEM] Server Socket : %d\n", server_socket);
	}


	// Bind Socket to Port
	if(bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0)
	{
  		printf("[FATAL] Failed to bind server socket to address\n" );
  		close(server_socket);
  		exit(EXIT_FAILURE);
	}
	else 
	{
		printf("[SYSTEM] Successfully binded server socket to the server address\n" );
	}

	
	// Start Listening for Clients
	printf("[SYSTEM] TFTP Server listening for connections on port %s\n", argv[1]);
	
	while(1)
	{
		socklen_t client_size = sizeof(client_addr);

		int rx_bytes = recvfrom(server_socket, rx_buffer, sizeof(rx_buffer), 0, (struct sockaddr *)&client_addr, &client_size);
		if(rx_bytes < 0)
		{
			printf("[ERROR] Failed to receive\n" );
			continue;
		}
       
	   	// Extract Clients IP address 
		char client_ip[INET_ADDRSTRLEN];
		inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
		printf("[SYSTEM] TFTP established connection with client (IP Address: %s)\n\n", client_ip);
		
		pid_t pid = fork(); // pid < 0 : Error | pid == 0 : Child Process | pid > 0 : (pid is child PID) Parent Process
		
		// Fork Error 
		if(pid < 0)
		{
			printf("Failed to create child process\n");
			continue;
		}
		// Child Process
		else if(pid == 0)
		{
			char temp_file_name[10];
			
			// Extracting Opcode from TFTP Request 
			int opcode = rx_buffer[1];
			
			// Extracting File Name from TFTP Request	
			char file_name[] = " "; 
			strcpy(file_name, &rx_buffer[2]);
			size_t len_file_name = strlen(file_name);	
			printf("[SYSTEM] Request received for file - %s\n", file_name);
			
			// Extracting Mode from TFTP Request
			int mode;
			if(strcasecmp(&rx_buffer[len_file_name+3], "netascii" ) == 0)
			{
				mode = NETASCII;
				printf("[SYSTEM] TFTP Mode - NETASCII for client: %s\n\n", client_ip);
			}
			else if(strcasecmp(&rx_buffer[len_file_name+3], "octet") == 0)
			{
				mode = OCTET; 
				printf("[SYSTEM] TFTP Mode - OCTET for client: %s\n\n", client_ip);
			}
			else
			{
				// Send Error Message since Mode Not Specified and Disconnect from client
				printf("[ERROR] TFTP Mode Not Specified or Invalid Mode '%s' received\n", &rx_buffer[len_file_name+3]);

				int error_code = 4; // Illegal Operation
				handle_error(server_socket, &client_addr, client_size, error_code, "TFTP Mode Missing! Please specify Mode 'binary' or 'ascii'");
				exit(EXIT_FAILURE);
			}

			// Extracted First TFTP packet from client
			// Closing Server Socket
			close(server_socket);

			// Opening a new EPHEMERAL PORT for client within the child process
			server_addr.sin_port = htons(0); // Any port is okay for ephemeral ports unless it is a well known port
			child_socket = socket(AF_INET, SOCK_DGRAM, 0);
			if(child_socket < 0)
			{
				printf("[FATAL] Failed to create child socket\n");
				exit(EXIT_FAILURE);
			}
			else
			{
				printf("[CHILD] Created a socket for the client within child process: %d\n", child_socket);
			}
	
			// Bind Child Socket to server address
			int bind_status = bind(child_socket, (struct sockaddr*)&server_addr, sizeof(server_addr));
			if(bind_status < 0)
			{
				printf("[FATAL] Failed to bind child socket\n" );
				close(child_socket);
				exit(EXIT_FAILURE);
			}
			else
			{
				printf("[CHILD] Successfully binded to client on port: %d\n", server_addr.sin_port);
			}

			
			// If RRQ
			if(opcode == RRQ)
			{
				printf("\n[SYSTEM] RRQ received\n");

				// Opening File 			
				FILE *file_ptr = fopen(file_name,"r");
				if(file_ptr == NULL) // Error: Unable to find file
				{
					printf("[ERROR] File not found\n");
					
					int error_code = 1; // File not found
					handle_error(server_socket, &client_addr, client_size, error_code, "File name not correct!");
				}
				else 
				{
					printf("[SYSTEM] File opened\n\n");
				}

				// Processing METASCII file explicitly to handle new line characters. OCTET files are fine as it is!
				if(mode == NETASCII)
				{
					int file_offset = 0;
					fseek(file_ptr , file_offset, SEEK_END); // Got to the EOF ->  0: offset | SEEK_END: Till end of file
					int len_file = ftell(file_ptr) - file_offset;
					printf("Length of File = %d Bytes\n" ,len_file);
					fseek(file_ptr , file_offset, SEEK_SET); // Go back to beginning of file
				
					FILE *temp_file;
					temp_file = fopen(temp_file_name, "w");
					int c = 1;
			
					while(c != EOF)
					{
						if(next_char >= 0)
						{
							fputc(next_char, temp_file)	;
							next_char = -1;
							continue;
						}
						
						c = fgetc(file_ptr); // get next character
						if(c == EOF)
						{	
							// Checking if error reading file
							if(ferror(file_ptr))
								printf("[ERROR] Failed to read file. Check Permissions!\n");
							break; // No matter error or no error break!
						}
						else if(c == '\n')
						{
							c = '\r';
							next_char = '\n';
						}
						else if(c == '\r')
						{
							next_char = '\0';
						}
						else
							next_char = -1;
						
						fputc(c, temp_file);
					}
					fseek(temp_file, 0,SEEK_SET);
					file_ptr = temp_file;
					file_ptr = fopen(temp_file_name , "r");		
				}
				
				// Since short int is 16 bits, and unsigned means always positive so can represent 0 to 2^16-1 bytes
				unsigned short int last_sent_success = 0, sending_block = 0; 
				unsigned short int final_block_num = 0, ack_recv = 0;
				
				// We do not want file offset to wrap around. Therefore use long unsigned int
				unsigned long int file_offset = 0; 
				
				int bytes_read; // Should be reading 0-512 bytes
				
				// To send
				int tx_status, rx_status;
				
				int timeout_count = 0;
				int tv;
					
				while(1)
				{
					memset(tx_buffer, 0, sizeof(tx_buffer));
					sprintf(tx_buffer,"%c%c",0x00, DATA); // KARTIKEYA: sprintf(tx_buffer,"%c%c",0x00,0x03);	
					
					sending_block = last_sent_success + 1;
					tx_buffer[2] = (sending_block & 0xFF00) >> 8;
					tx_buffer[3] = (sending_block & 0x00FF);
					
					fseek(file_ptr, file_offset * MAX_DATA, SEEK_SET);
					memset(data_sent, 0, sizeof(data_sent));
					
					bytes_read = fread(data_sent, 1, MAX_DATA, file_ptr);
					
					// Last Byte
					if(bytes_read < 512) 
					{
						if(bytes_read == 0)
							tx_buffer[4] = '\0';
						else
							memcpy(&tx_buffer[4], data_sent, bytes_read);
						printf("[PACKET]  Last Block Read | Block Size: %d Bytes\n", bytes_read);
						
						final_block_num = sending_block;			
					}
					else					
					{
						memcpy(&tx_buffer[4], data_sent, bytes_read);
					}
					
					// Send the Byte Packet
					int tx_status = sendto(child_socket, tx_buffer, bytes_read+4, 0, (struct sockaddr *)&client_addr, client_size);
					if (tx_status < 0)
					{	
						printf("[ERROR] Failed sending block. Exiting!\n");
						break;
					}
					
					// Timeout Condition -> Only in RRQ
					if(tv = timeout_check(child_socket) == 0)
					{
						if(timeout_count == MAX_TIMEOUTS)
						{
							printf("[ERROR] Maximum Number of Timeouts encountered. Exiting!\n");
							break;
						}
						else
						{
							printf("[CHILD] TIMEOUT #%d\n", ++timeout_count);
							continue;
						}
					}
					// Select Error
					else if(tv == -1)
					{
						printf("[ERROR] select() failed\n");
						break;
					}
					// Select successful. No Timeout!
					else
					{
						memset(rx_buffer, 0, sizeof(rx_buffer));
						int rx_status = recvfrom(child_socket, rx_buffer, sizeof(rx_buffer), 0, (struct sockaddr*)&client_addr, &client_size);
						if( rx_status < 0)
						{
							printf("[ERROR] Failed to receive block. Exiting!\n");
							break;   
						}
						
						opcode = rx_buffer[1]; // Should receive ACK
						
						unsigned short int rx_latest;
						memcpy(&rx_latest, &rx_buffer[2], 2); //copy 2 bytes
						ack_recv = ntohs(rx_latest);

						if(opcode == ACK)
						{
							if(!if_big_files)
								printf("[CHILD] Received ACK #%d\n", ack_recv);
								
							if(ack_recv == final_block_num && bytes_read <512)
							{
								printf("[CHILD] Detected Final ACK #%d\n", ack_recv);
								printf("[CHILD] Total Blocks sent correctly: %ld\n", (file_offset+1));
								break;
							}
							last_sent_success++;
							file_offset++;
						}
						else
						{
							printf("[ERROR] Incorrect Opcode reeceived. Should be ACK. Exiting!\n");
							break;
						}
					}
						
				}
			
				// Delete Temp File
				if(mode == 1)
				{
					int delete_status = remove(temp_file_name);
					if(delete_status != 0)
						printf("[ERROR] Failed to delete temp_file\n");
				}	
				
				close(child_socket);
				printf("[CHILD] Disconnected Child Socket! Exiting!\n");
				exit(EXIT_SUCCESS);
			}
			// If WRQ
			else if(opcode == WRQ)
			{
				printf("\n[SYSTEM] WRQ received\n");
				
				// Create a new file name to prevent overwrite of existing files
				char new_file_name[256] = "new_";
				strcat(new_file_name, file_name);
				printf("[SYSTEM] Creating file: %s\n", new_file_name);
				
				// Open the file for writing
				FILE *file_ptr = fopen(new_file_name, "wb");
				if (file_ptr == NULL)
				{
					printf("[ERROR] Unable to create file\n");
					handle_error(child_socket, &client_addr, client_size, 2, "Access violation");
					exit(EXIT_FAILURE);
				}
				
				// Send initial ACK
				memset(tx_buffer, 0, sizeof(tx_buffer));
				tx_buffer[1] = ACK;
				tx_buffer[2] = 0;
				tx_buffer[3] = 0;
				
				if (sendto(child_socket, tx_buffer, 4, 0, (struct sockaddr *)&client_addr, client_size) < 0)
				{
					printf("[ERROR] Failed to send initial ACK\n");
					fclose(file_ptr);
					exit(EXIT_FAILURE);
				}
				
				unsigned short block_number = 1;
				unsigned long total_blocks = 1;
				int bytes_received;
				
				while(1)
				{
					memset(rx_buffer, 0, sizeof(rx_buffer));
					bytes_received = recvfrom(child_socket, rx_buffer, sizeof(rx_buffer), 0, (struct sockaddr *)&client_addr, &client_size);
					
					if (bytes_received < 0)
					{
						printf("[ERROR] Failed to receive data\n");
						break;
					}
					
					if (rx_buffer[1] != DATA)
					{
						printf("[ERROR] Expected DATA packet, received opcode %d\n", rx_buffer[1]);
						break;
					}
					
					unsigned short received_block = ntohs(*(unsigned short *)&rx_buffer[2]);
					
					if (received_block == block_number)
					{
						// Write data to file
						int data_length = bytes_received - 4;  // Subtract 4 bytes for opcode and block number
						fwrite(&rx_buffer[4], 1, data_length, file_ptr);
						
						// Send ACK
						memset(tx_buffer, 0, sizeof(tx_buffer));
						tx_buffer[1] = ACK;
						*(unsigned short *)&tx_buffer[2] = htons(block_number);
						
						if (sendto(child_socket, tx_buffer, 4, 0, (struct sockaddr *)&client_addr, client_size) < 0)
						{
							printf("[ERROR] Failed to send ACK\n");
							break;
						}
						else if(!if_big_files)
						{
							printf("[CHILD] Sent ACK #%d\n", block_number);
						}
						
						block_number++;
						
						// Check if this is the last packet
						if (data_length < 512)
						{
							printf("[SYSTEM] File transfer complete\n");
							printf("[CHILD] Total ACK sent:%ld\n", total_blocks);
							break;
						}
						total_blocks++;
					}
					else
					{
						printf("[WARNING] Received unexpected block number. Expected %d, got %d\n", block_number, received_block);
					}
				}
				
				fclose(file_ptr);
				close(child_socket);
				printf("[CHILD] Disconnected Child Socket! Exiting!\n");
				exit(EXIT_SUCCESS);
			}
			else
			{
				printf("\n[ERROR] Invalid Opcode received\n");
				continue;
			}
		}
	}
}