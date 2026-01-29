CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra

all: server client

server: ProxyServer.cpp
    $(CXX) $(CXXFLAGS) -o server ProxyServer.cpp

client: HTTPClient.cpp
    $(CXX) $(CXXFLAGS) -o client HTTPClient.cpp

clean:
    rm -f server client
