#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

#include "bsp_uart.h"

extern char _end;
extern char _estack;

void* _sbrk(ptrdiff_t increment) {
    static char* heap_end = NULL;
    if (heap_end == NULL) {
        heap_end = &_end;
    }

    char* previous = heap_end;
    const uintptr_t next = (uintptr_t)heap_end + (uintptr_t)increment;
    const uintptr_t stack_limit = (uintptr_t)&_estack - 0x400U;
    if (next > stack_limit) {
        errno = ENOMEM;
        return (void*)-1;
    }
    heap_end = (char*)next;
    return previous;
}

int _write(int file, const void* buffer, size_t length) {
    (void)file;
    (void)bsp_uart_write((const uint8_t*)buffer, length);
    return (int)length;
}

int _read(int file, void* buffer, size_t length) {
    (void)file;
    (void)buffer;
    (void)length;
    return 0;
}

int _close(int file) {
    (void)file;
    return 0;
}

int _fstat(int file, struct stat* status) {
    (void)file;
    status->st_mode = S_IFCHR;
    return 0;
}

int _isatty(int file) {
    (void)file;
    return 1;
}

int _lseek(int file, int offset, int whence) {
    (void)file;
    (void)offset;
    (void)whence;
    return 0;
}

int _kill(int pid, int signal) {
    (void)pid;
    (void)signal;
    return -1;
}

int _getpid(void) {
    return 1;
}
