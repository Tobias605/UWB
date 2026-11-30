#ifndef MEINS_H
#define MEINS_H


#include "main.h"
#include "stdint.h"
#include "deca_device_api.h"
#include "deca_probe_interface.h"
#include <port.h>


extern double distance;

void send_ranging(void);
bool receive_ranging(void);
void waitforsysstatus(uint32_t *lo_result, uint32_t *hi_result, uint32_t lo_mask, uint32_t hi_mask);
uint64_t timestamp_to_64bit(uint8_t *timestamp);
void dw_setup();



void send_message(uint8_t *message, uint16_t message_length, uint8_t *timestamp);
void send_message_delayed(uint8_t *message, uint16_t message_length, uint32_t delay, uint8_t *timestamp);
bool receive_message(uint8_t *rx_timestamp);
void calculate_distance(void);  
void encode_timestamp(uint8_t *timestamp, uint64_t ts);

#endif