CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00
LDFLAGS = -lpsapi -lversion -ladvapi32 -luser32 -lpdh -liphlpapi -lws2_32

SRCS = src/main.c src/tui.c src/proc_info.c src/perf_info.c src/startup_info.c src/ui.c
OBJS = $(SRCS:.c=.o)
TARGET = taskview.exe

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	del /Q src\*.o $(TARGET) 2>nul || rm -f src/*.o $(TARGET)

.PHONY: all clean
