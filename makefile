CC = gcc
CFLAGS = -Iinclude -Wall -Wextra -g

OBJ = build/allocator.o build/vector.o build/main.o

main: $(OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) $(OBJ) -o build/main

build/%.o: src/%.c include/allocator.h include/vector.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

run: main
	./build/main

clean:
	rm -rf build
