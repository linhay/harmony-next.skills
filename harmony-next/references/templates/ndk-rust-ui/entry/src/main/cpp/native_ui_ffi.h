#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NativeUiBridge NativeUiBridge;

int32_t native_ui_create(void* content, NativeUiBridge** bridge);
int32_t native_ui_set_background(NativeUiBridge* bridge, uint32_t color);
int32_t native_ui_destroy(NativeUiBridge* bridge);

#ifdef __cplusplus
}
#endif
