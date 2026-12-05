/* Keep host pointer types, but reproduce the C33 core's fast integer widths. */
#include <stdint.h>
#define uint_fast16_t uint32_t
#define int_fast16_t int32_t
#define int_fast8_t int32_t
#undef INT_FAST16_MAX
#define INT_FAST16_MAX INT32_MAX
