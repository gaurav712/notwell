CC = gcc
CFLAGS = -Wall -Wextra -Werror -O3 -std=c99 $(shell pkg-config --cflags sdl3 sdl3-image sdl3-ttf sqlite3 libexif)
LDFLAGS = $(shell pkg-config --libs sdl3 sdl3-image sdl3-ttf sqlite3 libexif libraw) -lpthread -lstdc++

TARGET = notwell
SOURCES = main.c database.c app_config.c scanner.c exif.c thumbnail.c processor.c ui.c utils.c

OBJECTS = $(SOURCES:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) -o $(TARGET) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

install: $(TARGET)
	cp $(TARGET) /usr/local/bin/

clean:
	rm -f $(OBJECTS) $(TARGET)

.PHONY: all clean install
