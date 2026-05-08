CC := gcc
CFLAGS := -std=c17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wstrict-prototypes -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wcast-align -Werror -O2 -g
ASAN_FLAGS := -fsanitize=address,undefined

.PHONY: all run disk asan run-asan test valgrind clean

all: memscan

memscan: memscan.c
	$(CC) $(CFLAGS) -o $@ $<

memscan_asan: memscan.c
	$(CC) $(CFLAGS) $(ASAN_FLAGS) -o $@ $<

run: memscan
	./memscan usb.img wordlist.txt --context 16 --hex

disk: memscan
	./memscan disk.img wordlist.txt --context 16 --hex

asan: memscan_asan

run-asan: memscan_asan
	./memscan_asan usb.img wordlist.txt --context 16 --hex

test: memscan run-asan
	./memscan usb.img wordlist.txt --context 16 --hex > test_usb.out
	test "$$(grep -c '^\[MATCH' test_usb.out)" = "24"
	grep -q 'Offset  : 0x00000200' test_usb.out
	grep -q 'Offset  : 0x00015748' test_usb.out
	grep -q 'Offset  : 0x0002AC90' test_usb.out
	grep -q 'Offset  : 0x000401D8' test_usb.out
	grep -q 'Offset  : 0x000801B0' test_usb.out
	grep -q 'Offset  : 0x000956F8' test_usb.out
	./memscan disk.img wordlist.txt --context 16 --hex > test_disk.out
	test "$$(grep -c '^\[MATCH' test_disk.out)" = "1"
	grep -q 'Keyword : "password"' test_disk.out
	grep -q 'Offset  : 0x00100400' test_disk.out

valgrind: memscan
	valgrind --leak-check=full --track-origins=yes ./memscan usb.img wordlist.txt --context 16 --hex

clean:
	rm -f memscan memscan_asan test_usb.out test_disk.out
