PROG = isolate
SRC = $(PROG).c netns.c
OBJ = $(SRC:.c=.o)
CFLAGS = -Wall -Wextra -O2
LIBS = -lcap -lseccomp -ljson-c

all: $(PROG)

$(PROG): $(OBJ)
	$(CC) -o $@ $(OBJ) $(LIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(PROG)

