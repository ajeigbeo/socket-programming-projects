// ProxyServer.cpp
#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <map>
#include <ctime>

using namespace std;

// Cache size
const int CACHE_SIZE = 10;

struct CacheBlock {
    string content;
    string expireDate;
    int lastUsed;
    bool isValid;
};

CacheBlock cache[CACHE_SIZE];

void initializeCache() {
    for (int i = 0; i < CACHE_SIZE; i++) {
        cache[i].lastUsed = CACHE_SIZE - i;
        cache[i].isValid = false;
    }
}

// LRU Cache Management
int getLRUIndex() {
    int lruIndex = 0;
    int maxLastUsed = -1;
    for (int i = 0; i < CACHE_SIZE; i++) {
        if (!cache[i].isValid) {
            return i;
        }
        if (cache[i].lastUsed > maxLastUsed) {
            maxLastUsed = cache[i].lastUsed;
            lruIndex = i;
        }
    }
    return lruIndex;
}

// Update cache usage
void updateCacheUsage(int index) {
    cache[index].lastUsed = 0;
    for (int i = 0; i < CACHE_SIZE; i++) {
        if (i != index) {
            cache[i].lastUsed++;
        }
    }
}

bool isCacheExpired(int index) {
    time_t now;
    time(&now);
    // Check for cache expiration based on the expiry timestamp in the cache block.
    // For simplicity, we assume the expiry date is in a fixed format.
    // (Example parsing logic can be added here based on your date format)
    return false;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        cerr << "Usage: ./server <server_ip> <port>" << endl;
        return 1;
    }

    int serverSocket, clientSocket;
    struct addrinfo hints, *res;
    fd_set master, readFds;

    FD_ZERO(&master);
    FD_ZERO(&readFds);

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    if (getaddrinfo(argv[1], argv[2], &hints, &res) != 0) {
        cerr << "getaddrinfo failed" << endl;
        return 1;
    }

    serverSocket = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (serverSocket == -1) {
        perror("Socket error");
        return 1;
    }

    if (bind(serverSocket, res->ai_addr, res->ai_addrlen) == -1) {
        perror("Bind error");
        return 1;
    }

    if (listen(serverSocket, 10) == -1) {
        perror("Listen error");
        return 1;
    }

    FD_SET(serverSocket, &master);
    int fdMax = serverSocket;

    cout << "Proxy server running..." << endl;
    initializeCache();

    while (true) {
        readFds = master;
        if (select(fdMax + 1, &readFds, NULL, NULL, NULL) == -1) {
            perror("Select error");
            return 1;
        }

        for (int i = 0; i <= fdMax; i++) {
            if (FD_ISSET(i, &readFds)) {
                if (i == serverSocket) {
                    // New connection
                    struct sockaddr_storage clientAddr;
                    socklen_t addrSize = sizeof(clientAddr);
                    clientSocket = accept(serverSocket, (struct sockaddr *)&clientAddr, &addrSize);
                    if (clientSocket == -1) {
                        perror("Accept error");
                    } else {
                        FD_SET(clientSocket, &master);
                        if (clientSocket > fdMax) {
                            fdMax = clientSocket;
                        }
                        cout << "New connection on socket " << clientSocket << endl;
                    }
                } else {
                    // Handle data from a client
                    char buffer[2048];
                    int nbytes = recv(i, buffer, sizeof(buffer), 0);
                    if (nbytes <= 0) {
                        if (nbytes == 0) {
                            cout << "Socket " << i << " hung up" << endl;
                        } else {
                            perror("Recv error");
                        }
                        close(i);
                        FD_CLR(i, &master);
                    } else {
                        // Process request (e.g., parse the HTTP request, check cache, etc.)
                        // Implement the logic to check for a cache hit or miss and respond accordingly.
                    }
                }
            }
        }
    }

    return 0;
}
