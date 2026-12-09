CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_DEFAULT_SOURCE -pthread

all: server client

server: server.c common.h
	$(CC) $(CFLAGS) -o $@ server.c

client: client.c common.h
	$(CC) $(CFLAGS) -o $@ client.c

clean:
	rm -f server client
	rm -rf output

.PHONY: all clean
