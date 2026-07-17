#ifndef CHECK_APP_H
#define CHECK_APP_H

#include <stdbool.h>
#include <stdint.h>

bool AppVectorValid(uint32_t stackPointer, uint32_t resetHandler);
bool CheckApp(void);

#endif
