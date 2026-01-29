all:
	gcc client.c -o client.o
	gcc server.c -o server.o
	
echo:
	./client.o '127.0.0.1' 8080

echos:
	./server.o 8080

clean:
	rm -rf *.o