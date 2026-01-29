// HTTPClient.cpp
#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fstream>
#include <sstream>

using namespace std;

char *constructHttpGetRequest(const char *url) {
    stringstream request;
    request << "GET " << url << " HTTP/1.0\r\nHost: " << "www.example.com" << "\r\n\r\n";
    char *req = new char[request.str().length() + 1];
    strcpy(req, request.str().c_str());
    return req;
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        cerr << "Usage: ./client <server_ip> <port> <URL>" << endl;
        return 1;
    }

    int clientSocket;
    struct addrinfo hints, *res;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(argv[1], argv[2], &hints, &res) != 0) {
        cerr << "getaddrinfo failed" << endl;
        return 1;
    }

    clientSocket = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (clientSocket == -1) {
        perror("Socket error");
        return 1;
    }

    if (connect(clientSocket, res->ai_addr, res->ai_addrlen) == -1) {
        perror("Connect error");
        return 1;
    }

    char *request = constructHttpGetRequest(argv[3]);
    if (send(clientSocket, request, strlen(request), 0) == -1) {
        perror("Send error");
        return 1;
    }

    ofstream outFile("output.html", ios::binary);
    char buffer[2048];
    int nbytes;
    bool header = true;

    while ((nbytes = recv(clientSocket, buffer, sizeof(buffer), 0)) > 0) {
        if (header) {
            stringstream headerStream(buffer);
            string line;
            while (getline(headerStream, line) && !line.empty()) {
                cout << line << endl;
            }
            header = false;
        } else {
            outFile.write(buffer, nbytes);
        }
    }

    if (nbytes == -1) {
        perror("Recv error");
    }

    outFile.close();
    close(clientSocket);
    free(request);
    freeaddrinfo(res);

    return 0;
}
