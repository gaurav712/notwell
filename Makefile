CC = gcc
CFLAGS = -Wall -Wextra -O3 -std=c99 $(shell pkg-config --cflags sdl3 libraw)
LDFLAGS = $(shell pkg-config --libs sdl3 libraw)

TARGET = notwell
SOURCE = main.c

all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CC) $(CFLAGS) -o $(TARGET) $(SOURCE) $(LDFLAGS)

install: $(TARGET)
	cp $(TARGET) /usr/local/bin/

clean:
	rm -f $(TARGET)

.PHONY: all clean install

