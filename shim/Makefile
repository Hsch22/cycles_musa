CC ?= gcc
CFLAGS := -O2 -fPIC -Wall -Wextra -Werror -Wno-unused-parameter -Wno-deprecated-declarations -I/usr/local/musa/include
LDFLAGS := -shared -Wl,-soname,libcuda.so.1 -Wl,--no-undefined -L/lib/x86_64-linux-gnu -l:libmusa.so.1 -ldl

all: libcuda.so.1 libcuda.so

libcuda.so.1: libcuda_musa_shim.c
	$(CC) $(CFLAGS) $< $(LDFLAGS) -o $@

libcuda.so: libcuda.so.1
	ln -sf libcuda.so.1 libcuda.so

clean:
	rm -f libcuda.so.1 libcuda.so
