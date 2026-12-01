#include <stdint.h>
#include <deca_device_api.h>
#include <deca_probe_interface.h>
#include <port.h>
#include <stdio.h>



#define TX_ANT_DELAY 16385U  //Antenna delay TX
#define RX_ANT_DELAY 16385U  //Antenna delay RX

#define POLL_RX_TO_RESP_TX_DLY_UUS 650

static uint8_t rx_poll_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE0, 0, 0 };
static uint8_t tx_resp_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'V', 'E', 'W', 'A', 0xE1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };


static uint8_t rx_buffer[128];

static uint64_t poll_rx_ts;
static uint64_t resp_tx_ts;
void test(void){
dwt_setrxantennadelay(RX_ANT_DELAY);
dwt_settxantennadelay(TX_ANT_DELAY);}