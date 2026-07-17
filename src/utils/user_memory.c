#include "user_memory.h"

#include <stdio.h>
#include <stdlib.h>

#include "user_assert.h"

void *SramMallocTrack(size_t size, const char *file, int line,
                      const char *func)
{
    void *memory = malloc(size);

    (void)file;
    (void)line;
    (void)func;
    ASSERT(memory != NULL);
    return memory;
}

void SramFreeTrack(void *memory, const char *file, int line,
                   const char *func)
{
    (void)file;
    (void)line;
    (void)func;
    free(memory);
}

void *SramReallocTrack(void *memory, size_t size, const char *file, int line,
                       const char *func)
{
    void *result = realloc(memory, size);

    (void)file;
    (void)line;
    (void)func;
    ASSERT(result != NULL);
    return result;
}

void *SramMalloc(size_t size)
{
    return malloc(size);
}

void SramFree(void *memory)
{
    free(memory);
}

void *SramRealloc(void *memory, size_t size)
{
    return realloc(memory, size);
}

void PrintHeapInfo(void)
{
    printf("heap information is unavailable in bootloader\n");
}
