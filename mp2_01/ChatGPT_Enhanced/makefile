CC = gcc
CFLAGS = -Wall -g
CLIENT = chat_client
SERVER = chat_server

all: $(CLIENT) $(SERVER)

$(CLIENT): client.c
	$(CC) $(CFLAGS) -o $(CLIENT) GPT_client.c

$(SERVER): server.c
	$(CC) $(CFLAGS) -o $(SERVER) GPT_server.c

clean:
	rm -f $(CLIENT) $(SERVER)
