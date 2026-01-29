#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <cstdlib>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <map>
#include <ctime>
#include <vector>
#include <chrono>
#include <thread>
#include <mutex>

using namespace std;

const int CACHE_SIZE = 10;
const int BUFFER_SIZE = 8192;

struct CacheBlock {
    string url;
    string content;
    chrono::system_clock::time_point expireTime;
    int lastUsed;
    bool isValid;
};

vector<CacheBlock> cache(CACHE_SIZE);
mutex cacheMutex;

void initializeCache() {
    lock_guard<mutex> lock(cacheMutex);
    for (int i = 0; i < CACHE_SIZE; i++) {
        cache[i].lastUsed = CACHE_SIZE - i;
        cache[i].isValid = false;
    }
}

int getLRUIndex() {
    lock_guard<mutex> lock(cacheMutex);
    auto it = min_element(cache.begin(), cache.end(),
        [](const CacheBlock& a, const CacheBlock& b) {
            return a.isValid && (!b.isValid || a.lastUsed < b.lastUsed);
        });
    return distance(cache.begin(), it);
}

void updateCacheUsage(int index) {
    lock_guard<mutex> lock(cacheMutex);
    cache[index].lastUsed = 0;
    for (auto& block : cache) {
        if (&block != &cache[index]) {
            block.lastUsed++;
        }
    }
}

bool isCacheExpired(int index) {
    lock_guard<mutex> lock(cacheMutex);
    return chrono::system_clock::now() > cache[index].expireTime;
}

string getCachedContent(const string& url) {
    lock_guard<mutex> lock(cacheMutex);
    auto it = find_if(cache.begin(), cache.end(),
        [&url](const CacheBlock& block) {
            return block.isValid && block.url == url && !isCacheExpired(&block - &cache[0]);
        });
    
    if (it != cache.end()) {
        updateCacheUsage(&*it - &cache[0]);
        return it->content;
    }
    return "";
}

void cacheContent(const string& url, const string& content, int expirationSeconds) {
    lock_guard<mutex> lock(cacheMutex);
    int index = getLRUIndex();
    cache[index].url = url;
    cache[index].content = content;
    cache[index].expireTime = chrono::system_clock::now() + chrono::seconds(expirationSeconds);
    cache[index].isValid = true;
    updateCacheUsage(index);
}

void handleClient(int clientSocket) {
    char buffer[BUFFER_SIZE];
    int nbytes = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
    if (nbytes <= 0) {
        if (nbytes == 0) {
            cout << "Client disconnected" << endl;
        } else {
            perror("recv error");
        }
        close(clientSocket);
        return;
    }

    buffer[nbytes] = '\0';
    string request(buffer);

    // Parse the HTTP request (simplified)
    istringstream iss(request);
    string method, url, httpVersion;
    iss >> method >> url >> httpVersion;

    if (method != "GET") {
        string response = "HTTP/1.1 405 Method Not Allowed\r\n\r\n";
        send(clientSocket, response.c_str(), response.length(), 0);
        close(clientSocket);
        return;
    }

    string cachedContent = getCachedContent(url);
    if (!cachedContent.empty()) {
        send(clientSocket, cachedContent.c_str(), cachedContent.length(), 0);
        close(clientSocket);
        return;
    }

    // Forward request to origin server (simplified)
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == -1) {
        perror("Server socket creation failed");
        close(clientSocket);
        return;
    }

    struct hostent *he;
    struct sockaddr_in serverAddr;
    he = gethostbyname("example.com");  // Replace with actual host
    if (he == nullptr) {
        herror("gethostbyname failed");
        close(serverSocket);
        close(clientSocket);
        return;
    }

    memcpy(&serverAddr.sin_addr, he->h_addr_list[0], he->h_length);
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(80);

    if (connect(serverSocket, (struct sockaddr *)&serverAddr, sizeof(serverAddr)) == -1) {
        perror("Connection to server failed");
        close(serverSocket);
        close(clientSocket);
        return;
    }

    send(serverSocket, request.c_str(), request.length(), 0);

    string response;
    while ((nbytes = recv(serverSocket, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[nbytes] = '\0';
        response += buffer;
        send(clientSocket, buffer, nbytes, 0);
    }

    if (nbytes == -1) {
        perror("recv from server failed");
    }

    // Cache the response (simplified, should parse headers for caching directives)
    cacheContent(url, response, 3600);  // Cache for 1 hour

    close(serverSocket);
    close(clientSocket);
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        cerr << "Usage: " << argv[0] << " <server_ip> <port>" << endl;
        return 1;
    }

    int serverSocket;
    struct addrinfo hints, *res;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    int status = getaddrinfo(argv[1], argv[2], &hints, &res);
    if (status != 0) {
        cerr << "getaddrinfo error: " << gai_strerror(status) << endl;
        return 1;
    }

    serverSocket = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (serverSocket == -1) {
        perror("Socket error");
        return 1;
    }

    int yes = 1;
    if (setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int)) == -1) {
        perror("setsockopt error");
        return 1;
    }

    if (bind(serverSocket, res->ai_addr, res->ai_addrlen) == -1) {
        perror("Bind error");
        return 1;
    }

    freeaddrinfo(res);

    if (listen(serverSocket, SOMAXCONN) == -1) {
        perror("Listen error");
        return 1;
    }

    cout << "Proxy server running on " << argv[1] << ":" << argv[2] << endl;
    initializeCache();

    while (true) {
        struct sockaddr_storage clientAddr;
        socklen_t addrSize = sizeof(clientAddr);
        int clientSocket = accept(serverSocket, (struct sockaddr *)&clientAddr, &addrSize);
        if (clientSocket == -1) {
            perror("Accept error");
            continue;
        }

        thread(handleClient, clientSocket).detach();
    }

    close(serverSocket);
    return 0;
}