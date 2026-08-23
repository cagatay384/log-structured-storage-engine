CC = cc
CFLAGS = -Wall -Wextra -std=c11
SRC = src/database.c
BIN = database

.PHONY: all run clean

all: $(BIN)

$(BIN): $(SRC)
	$(CC) $(CFLAGS) -o $(BIN) $(SRC)

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(BIN) database.log database.tmp
