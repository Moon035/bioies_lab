#include <stdint.h>
#define NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES 40u
#define NRF_ERROR_INVALID_STATE 8u
uint32_t sd_rand_application_vector_get(uint8_t *buffer, uint8_t length);
