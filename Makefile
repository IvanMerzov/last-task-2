CC = gcc
CFLAGS = -Wall -Wextra -O2
LDFLAGS = 

all: taxi_manager driver

taxi_manager: taxi_manager.c
	$(CC) $(CFLAGS) -o taxi_manager taxi_manager.c $(LDFLAGS)

driver: driver.c
	$(CC) $(CFLAGS) -o driver driver.c $(LDFLAGS)

clean:
	rm -f taxi_manager driver

.PHONY: all clean