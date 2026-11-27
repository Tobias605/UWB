#ifndef MEINS_H
#define MEINS_H


#include "main.h"
#include "stdint.h"
#include "deca_device_api.h"
#include "deca_probe_interface.h"
#include <port.h>

void send_ranging(void);
void receive_ranging(void);
void waitforsysstatus(uint32_t *lo_result, uint32_t *hi_result, uint32_t lo_mask, uint32_t hi_mask);
uint64_t timestamp_to_64bit(uint8_t *timestamp);
void dw_setup();
void send_rangingnew();

#endif