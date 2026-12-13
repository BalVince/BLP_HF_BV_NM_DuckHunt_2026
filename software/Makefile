CC      := gcc
CFLAGS  := -std=gnu11 -Wall -Wextra -O2 -g
TARGET  := duck_hunt

SRCS    := main.c config.c serial.c scoreboard.c ui.c
HEADERS := game.h config.h serial.h scoreboard.h ui.h
OBJS    := $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)