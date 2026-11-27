    

#include "meins.h"
#include "main.h"
#include "stdint.h"
#include "deca_device_api.h"
#include "deca_probe_interface.h"
#include <port.h>










//variablen:
static uint8_t timestamp[5];
static uint8_t rx_timestamp[5];
static uint8_t timestamp_Initiator[5];
static uint8_t rx_timestamp_Initiator[5];
static uint64_t delay = 0;
static double distance = 0;
static uint8_t rx_buffer[128];

static uint8_t timeout = 0;
uint64_t time_of_flight;

uint32_t status;




#define TS_MASK 0xFFFFFFFFFFULL //maske um die 40 bit timestamp overflow zu behandeln.
#define uDelay 1000 //wartezeit bis timeout in us
#define uDelayRX 10000



void send_message(uint8_t *message){
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK); //lösche das Flag
  dwt_writetxdata(sizeof(message), message, 0);
  dwt_writetxfctrl(sizeof(message), 0, 1);
  dwt_starttx(DWT_START_TX_IMMEDIATE | DWT_RESPONSE_EXPECTED);
  while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK)) 
  {
    //warte bis Übertragung abgeschlossen ist
  }
  dwt_readtxtimestamp(timestamp);
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
}


void receive_message(){ //hier dann Fallunterscheidung je nach typ
  dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR); //lösche die Flags
  dwt_rxenable(DWT_START_RX_IMMEDIATE);
  waitforsysstatus(&status, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR), 0);
  if(status & DWT_INT_RXFCG_BIT_MASK) //richtige Antwort empfangen
  {
    dwt_readrxdata(rx_buffer, dwt_getframelength(0), 0);
    dwt_readrxtimestamp(rx_timestamp,DWT_COMPAT_NONE); //speicher Zeit
    dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK); //lösche das Flag
  }
  else //fehlerhaftes Paket empfangen
  {
    dwt_writesysstatuslo(SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR); 
    return;
  }
  if(rx_buffer[2]==1){ //die nachricht mit den timestamps Initiator ist angekommen.
    for(int i = 0; i < 5; i++) //die anderen timestamps aus dem empfangenen Paket auslesen
    {
      timestamp_Initiator[i] = rx_buffer[12 + i];
      rx_timestamp_Initiator[i] = rx_buffer[17 + i];
    }
  }
}

void calculate_distance(void){//hier die distance als return?
  //zeit zwichen empfangen und senden der nachricht
  uint32_t t1 = timestamp_to_64bit(timestamp);
  uint32_t t2 = timestamp_to_64bit(rx_timestamp);
  uint32_t t3 = timestamp_to_64bit(timestamp_Initiator);
  uint32_t t4 = timestamp_to_64bit(rx_timestamp_Initiator);
  //berechne den Delay
  delay = (timestamp_to_64bit(timestamp) - timestamp_to_64bit(rx_timestamp)) & TS_MASK; 
  //gesamte zeit zwichen ersten sendung und dem ankommen der antwort minus dem delay im DW selber also nur die flugzeit
  time_of_flight = ((timestamp_to_64bit(rx_timestamp_Initiator) - timestamp_to_64bit(timestamp_Initiator)) - delay)& TS_MASK; 
  //flugzeit*lightspeed /2 *conversion from UWB time units to seconds also sollte hier die Distanz in Metern rauskommen
  distance = (double) time_of_flight * 149896229 * (1.0 / (499.2e6 * 128.0)); 
}


void encode_timestamps(uint8_t *message){
  for(int i = 0; i < 5; i++) //die timestamps in das zu sendende Paket schreiben
  {
    message[12 + i] = timestamp[i]; //10 stellen nach DECAWAVE ersten 5 die sendezeit des ersten und danach die empfangszeit des antwortpakets
    message[16 + i] = rx_timestamp[i]; 
  }
}







void send_ranging(void){
  
  uint8_t tx_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE0, 0, 0  };
  timeout = 0; 
  
  //dwt_forcetrxoff();
  //send the message
  dwt_forcetrxoff();
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
  dwt_writetxdata(sizeof(tx_msg), tx_msg, 0);
  dwt_writetxfctrl(sizeof(tx_msg), 0, 1);
  dwt_starttx(DWT_START_TX_IMMEDIATE | DWT_RESPONSE_EXPECTED);
  //warte bis Übertragung abgeschlossen ist
  //uint32_t start = LL_TIM_GetCounter(TIM1);
  while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK)) 
  {
    // if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
    // {
    //   // Timeout occurred
    //   return;
    // }
  }
  //speichere die Zeit des Sendens in timestamp und lösche das Flag
  dwt_readtxtimestamp(timestamp);
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
  //warte auf die Antwort und falls paket gut speichere die zeit und den inhalt(inhalt hier weglassen?) und lösche das Flag
  //hat auch ein timeout falls keine Antwort kommt
  waitforsysstatus(&status, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR), 0);
  if(status & DWT_INT_RXFCG_BIT_MASK) //richtige Antwort empfangen
  {
    dwt_readrxdata(rx_buffer, dwt_getframelength(0), 0);
    dwt_readrxtimestamp(rx_timestamp,DWT_COMPAT_NONE); //speicher Zeit
    dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK); //lösche das Flag
  }
  else //fehlerhaftes Paket empfangen
  {
    dwt_writesysstatuslo(SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR); 
    return;
  }
  //in dieser message sollen jetzt auch die timestamps mitgeschickt werden, um das ganze 2 way zu machen kann man hier auch mit delayed send weitere timestamps mitsenden
  uint8_t tx_msg2[] = { 0x41, 0x88, 1, 0xCA, 0xDE, 'V', 'E', 'W', 'A', 0xE1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }; 
  for(int i = 0; i < 5; i++) //die timestamps in das zu sendende Paket schreiben
  {
    tx_msg2[12 + i] = timestamp[i]; //10 stellen nach DECAWAVE ersten 5 die sendezeit des ersten und danach die empfangszeit des antwortpakets
    tx_msg2[16 + i] = rx_timestamp[i]; 
  }
  //sende die 2te message mit den timestamps
  dwt_writetxdata(sizeof(tx_msg2), tx_msg2, 0);
  dwt_writetxfctrl(sizeof(tx_msg2), 0, 1);
  dwt_starttx(DWT_START_TX_IMMEDIATE);
  //start = LL_TIM_GetCounter(TIM1);
  while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK)) 
  {
    // if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
    // {
    //   // Timeout occurred
    //   return;
    // }
  }
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
  
}

void receive_ranging(void){
  uint8_t initiator_timestamp[5];
  uint8_t initiator_rx_timestamp[5];
  
  dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR); //lösche die Flags
  dwt_rxenable(DWT_START_RX_IMMEDIATE);
  waitforsysstatus(&status, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR), 0);
  if(status & DWT_INT_RXFCG_BIT_MASK) //hier frage ob das die richtige Nachricht?
  {
    dwt_readrxdata(rx_buffer, dwt_getframelength(0), 0);
    dwt_readrxtimestamp(rx_timestamp,DWT_COMPAT_NONE); //speicher Zeit
    dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK);
  }
  else //fehlerhaftes Paket empfangen
  {
    dwt_writesysstatuslo(SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR); 
    return;
  }
  
  usleep(1000); //warte ? bis die Antwort rausgeht, damit der andere auch Zeit hat zu empfangen und die Zeit zu speichern 
  uint8_t tx_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE0, 0, 0  }; //nachricht aus beispiel ist es hier wichtig sich an die standards zu halten?
  //dwt_forcetrxoff();
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
  dwt_writetxdata(sizeof(tx_msg), tx_msg, 0);
  dwt_writetxfctrl(sizeof(tx_msg), 0, 1);
  dwt_starttx(DWT_START_TX_IMMEDIATE | DWT_RESPONSE_EXPECTED);
  uint32_t start = LL_TIM_GetCounter(TIM1);
  while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK))//warte bis Übertragung abgeschlossen ist
  {
    if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
    {
      // Timeout occurred
      return;
    }
  }
  dwt_readtxtimestamp(timestamp);
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
start = LL_TIM_GetCounter(TIM1);
while(1){//empfange pakete bis das richtige kommt oder timeout

  waitforsysstatus(&status, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR), 0); //wait for the response
  if(status & DWT_INT_RXFCG_BIT_MASK) //read response if ok
  { 
    dwt_readrxdata(rx_buffer, dwt_getframelength(0), 0);
    //dwt_readrxtimestamp(rx_timestamp2,DWT_COMPAT_NONE); wird nur gebraucht wenn ich auf doppeltes ranging ändere
    dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK);
    if(rx_buffer[2] = 1) //prüfe ob die richtige Nachricht empfangen wurde und lese dann aus
    {
    for(int i = 0; i < 5; i++) //die anderen timestamps aus dem empfangenen Paket auslesen
    {
      initiator_timestamp[i] = rx_buffer[12 + i];
      initiator_rx_timestamp[i] = rx_buffer[17 + i];
    }
    break;
    }
  }
  else //fehlerhaftes Paket empfangen
  {
    dwt_writesysstatuslo(SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR); 
    return;
  }
  
  if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
    {
      // Timeout occurred
      return;
    }
} 
  //zeit zwichen empfangen und senden der nachricht
  uint32_t t1 = timestamp_to_64bit(timestamp);
  uint32_t t2 = timestamp_to_64bit(rx_timestamp);
  uint32_t t3 = timestamp_to_64bit(initiator_timestamp);
  uint32_t t4 = timestamp_to_64bit(initiator_rx_timestamp);
  delay = (timestamp_to_64bit(timestamp) - timestamp_to_64bit(rx_timestamp)) & TS_MASK; 
  //gesamte zeit zwichen ersten sendung und dem ankommen der antwort minus dem delay im DW selber also nur die flugzeit
  time_of_flight = ((timestamp_to_64bit(initiator_rx_timestamp) - timestamp_to_64bit(initiator_timestamp)) - delay)& TS_MASK; 
  //flugzeit*lightspeed /2 *conversion from UWB time units to seconds also sollte hier die Distanz in Metern rauskommen
  distance = (double) time_of_flight * 149896229 * (1.0 / (499.2e6 * 128.0)); 
}

// uint64_t timestamp_to_64bit(uint8_t *timestamp) //evtl anders herum wenn die bytes in der falschen reihenfolge sind Little-Endian vs Big-Endian
// {
//   uint64_t ts = 0;
//   for (int i = 0; i < 5; i++)
//   {
//     ts <<= 8;
//     ts |= timestamp[i];
//   }
//   return ts & TS_MASK; //maske um die 40 bit timestamp overflow zu behandeln.
// }

uint64_t timestamp_to_64bit(uint8_t *timestamp) //evtl anders herum wenn die bytes in der falschen reihenfolge sind Little-Endian vs Big-Endian
{
  uint64_t ts = 0;
  for (int i = 5; i > 0; i--)
  {
    ts <<= 8;
    ts |= timestamp[i];
  }
  return ts & TS_MASK; //maske um die 40 bit timestamp overflow zu behandeln.
}

void waitforsysstatus(uint32_t *lo_result, uint32_t *hi_result, uint32_t lo_mask, uint32_t hi_mask)
{
    uint32_t lo_result_tmp = 0;
    uint32_t hi_result_tmp = 0;
    uint32_t start = LL_TIM_GetCounter(TIM1);

    // If a mask has been passed into the function for the system status register (lower 32-bits)
    if (lo_mask)
    {
        while (!((lo_result_tmp = dwt_readsysstatuslo()) & (lo_mask)))
        {
            // If a mask value is set for the system status register (higher 32-bits)
            if (hi_mask)
            {
                // If mask value for the system status register (higher 32-bits) is found
                if ((hi_result_tmp = dwt_readsysstatushi()) & hi_mask)
                {
                    break;
                }
            }
            if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelayRX)
                {
                  timeout=1;
                  break;
                }
        }
    }
    // if only a mask value for the system status register (higher 32-bits) is set
    else if (hi_mask)
    {
        while (!((hi_result_tmp = dwt_readsysstatushi()) & (hi_mask))) {
          if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
                {
                  // Timeout occurred
                  break;
                }
         };
    }

    if (lo_result != NULL)
    {
        *lo_result = lo_result_tmp;
    }

    if (hi_result != NULL)
    {
        *hi_result = hi_result_tmp;
    }
}


dwt_config_t config ={
    // 5,                  // Channel 5
    // DWT_PLEN_128,       // Preamble length
    // DWT_PAC8,           // PAC size
    // 9,                  // TX preamble code
    // 9,                  // RX preamble code
    // DWT_SFD_IEEE_4A,    // IEEE 802.15.4-2003 SFD
    // DWT_BR_6M8,         // 6.8 Mbps
    // DWT_PHRMODE_STD,    // Standard PHR
    // DWT_PHRRATE_STD,    // Standard PHR rate
    // 129,                // SFD timeout
    // DWT_STS_MODE_OFF,   // STS disabled
    // DWT_STS_LEN_64,     // STS length (unused)
    // DWT_PDOA_M0         // PDOA disabled

    5,                 /* Channel number. */
    DWT_PLEN_128,      /* Preamble length. Used in TX only. */
    DWT_PAC8,          /* Preamble acquisition chunk size. Used in RX only. */
    9,                 /* TX preamble code. Used in TX only. */
    9,                 /* RX preamble code. Used in RX only. */
    1,                 /* 0 to use standard 8 symbol SFD, 1 to use non-standard 8 symbol, 2 for non-standard 16 symbol SFD and 3 for 4z 8 symbol SDF type */
    DWT_BR_6M8,        /* Data rate. */
    DWT_PHRMODE_STD,   /* PHY header mode. */
    DWT_PHRRATE_STD,   /* PHY header rate. */
    (128 + 1 + 8 - 8), /* SFD timeout (preamble length + 1 + SFD length - PAC size). Used in RX only. */
    DWT_STS_MODE_OFF,  /* No STS mode enabled (STS Mode 0) */
    DWT_STS_LEN_64,    /* (STS length  in blocks of 8) - 1*/
    DWT_PDOA_M0        /* PDOA mode off */
};

dwt_txconfig_t txconfig_options = {
    0x34,       /* PG delay. */
    0xfdfdfdfd, /* TX power. */
    0x0         /*PG count*/
};

void dw_setup(){
  //LL_SPI_StartMasterTransfer(SPI1); // KI sagt dass der besser in der write und read funktion gestartet wird.
  reset_DWIC();
  Sleep(2U);
  port_set_dw_ic_spi_slowrate();
  if(dwt_probe((struct dwt_probe_s *) &dw3000_probe_interf) != DWT_SUCCESS)
  {
    Error_Handler();
  }
  while (dwt_checkidlerc() == 0)
  {
    //wait until the device is in IDLE_RC state
  }
  if (dwt_initialise(DWT_READ_OTP_ALL) == DWT_ERROR)
{
    Error_Handler();
}

  if (dwt_configure(&config) == DWT_ERROR)
{
    Error_Handler();
}
  dwt_setleds(DWT_LEDS_ENABLE/* | DWT_LEDS_INIT_BLINK*/);
  dwt_configuretxrf(&txconfig_options);
  dwt_setrxantennadelay(16385);
  dwt_settxantennadelay(16385);
  dwt_setrxaftertxdelay(240);
  dwt_setrxtimeout(0); //0 für responder und 4000 für initiator
  dwt_setlnapamode(DWT_LNA_ENABLE);
  port_set_dw_ic_spi_fastrate();
}


