    

#include "meins.h"
#include "main.h"
#include "stdint.h"
#include "deca_device_api.h"
#include "deca_probe_interface.h"
#include <port.h>
#include <stdio.h>










//variablen:
static uint8_t timestamp[5];
static uint8_t timestamp2[5];
static uint8_t rx_timestamp[5];
static uint8_t rx_timestamp2[5]; 
static uint8_t timestamp_Initiator[5];
static uint8_t rx_timestamp_Initiator[5];
static uint64_t message_delay = 0;
static uint64_t delay = 0;
static uint64_t delay2 = 0;
static uint64_t round_trip = 0;
static uint64_t round_trip2 = 0;
double time_of_flight;
static double distance = 0;
static uint8_t rx_buffer[128];
int16_t clock_offset; //noch mal gucken ob da alles passt vlt mal auch im initiator einbauen


static uint8_t timeout = 0; //hilfe für debug kann also eig weg

uint32_t start; // muss nicht global sein glaube ich aber vlt besser um nicht immer wieder neu?
uint32_t status; //teilweise für debug kann also eig weg

static uint8_t tx_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE0, 0, 0 };
static uint8_t tx_msg2[] = { 0x41, 0x88, 1, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 , 0 , 0};
static uint8_t tx_msg3[] = { 0x41, 0x88, 2, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 , 0 , 0 , 0 , 0 , 0 , 0 , 0};

#define TS_MASK 0xFFFFFFFFFFULL //maske um die 40 bit timestamp overflow zu behandeln.
#define uDelay 1000 //wartezeit bis timeout in us
#define uDelayRX 10000

void send_to_pc(double distance){//sendet einen double an den PC
  char buffer[50];
  uint8_t len = snprintf(buffer, sizeof(buffer), "%.3f\r\n", distance);
  
  if (len < 0 || len >= sizeof(buffer))
    {
        return;
    }

  for (size_t i = 0; i < len; i++) {
    while (!LL_USART_IsActiveFlag_TXE_TXFNF(USART3));
    LL_USART_TransmitData8(USART3, buffer[i]);
  }
  while (!LL_USART_IsActiveFlag_TC(USART3));
}

void send_message(uint8_t *message, uint16_t message_length, uint8_t *timestamp){//sendet eine nachricht und speichert die sendezeit 
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK); //lösche das Flag
  dwt_writetxdata(message_length, message, 0);
  dwt_writetxfctrl(message_length + 2, 0, 1);
  dwt_starttx(DWT_START_TX_IMMEDIATE); //kein response expected, da die receive funktion eh receiver an macht.
  while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK)) 
  {
    //warte bis Übertragung abgeschlossen ist
  }

  if(timestamp != NULL){
    dwt_readtxtimestamp(timestamp);
  }
  
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
}

void send_message_delayed(uint8_t *message, uint16_t message_length, uint32_t delay, uint8_t *timestamp){//sendet eine nachricht verzögert und speichert die sendezeit
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK); //lösche das Flag
  dwt_writetxdata(message_length, message, 0);
  dwt_writetxfctrl(message_length + 2, 0, 1);
  dwt_setdelayedtrxtime(delay);
  dwt_starttx(DWT_START_TX_DELAYED); //hier könnte man den rückgabewert prüfen nach success oder error
  
  while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK)) 
  {
    //warte bis Übertragung abgeschlossen ist
  }
  if(timestamp != NULL){
    dwt_readtxtimestamp(timestamp);
  }
  dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);
}


//nciht in kleine funktionen aufteilen dann ist es schneller
bool receive_message(uint8_t *rx_timestamp){ //empfängt eine Nachricht und speichert die Empfangszeit gibt bool zurueck je nach erfolg
  dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR); //lösche die Flags
  dwt_rxenable(DWT_START_RX_IMMEDIATE);
  waitforsysstatus(&status, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR), 0);
  if(status & DWT_INT_RXFCG_BIT_MASK) //richtige Antwort empfangen
  {
    dwt_readrxdata(rx_buffer, dwt_getframelength(0), 0);
    
    if (rx_timestamp != NULL) {
      dwt_readrxtimestamp(rx_timestamp, DWT_COMPAT_NONE); //speicher Zeit
    }
    dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK); //lösche das Flag
  }
  else //fehlerhaftes Paket empfangen
  {
    dwt_forcetrxoff(); //manuell receive ausschalten

    dwt_writesysstatuslo(SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR);
 
    return false;
  }
  clock_offset = dwt_readclockoffset();
  if(rx_buffer[2]==1){ //die nachricht mit den timestamps Initiator ist angekommen.
    for(int i = 0; i < 5; i++) //die anderen timestamps aus dem empfangenen Paket auslesen
    {
      timestamp_Initiator[i] = rx_buffer[10 + i];
      rx_timestamp_Initiator[i] = rx_buffer[15 + i];
    }
  }
  if(rx_buffer[2]==2){ //die nachricht mit den timestamps Responder ist angekommen.
    for(int i = 0; i < 5; i++) //die anderen timestamps aus dem empfangenen Paket auslesen
    {
      timestamp_Initiator[i] = rx_buffer[10 + i];
      rx_timestamp_Initiator[i] = rx_buffer[15 + i];
      timestamp2[i] = rx_buffer[20 + i];
    }
  }
  return true;
}

bool calculate_distance(void){//rechnet aus den Timestamps die Distanz aus und speichert sie in der globalen Variable distance
  
  //berechne den Delay
  delay = (timestamp_to_64bit(timestamp) - timestamp_to_64bit(rx_timestamp)) & TS_MASK; 
  //berechne round trip
  round_trip = ((timestamp_to_64bit(rx_timestamp_Initiator) - timestamp_to_64bit(timestamp_Initiator)) & TS_MASK);
  //wenn der round trip kleiner als der delay ist, dann ist die Distanz negativ und wir können keine Distanz berechnen.
  if(round_trip <= delay){
    return false;
  }
  //gesamte zeit zwichen ersten sendung und dem ankommen der antwort minus dem delay im DW selber also nur die flugzeit
  time_of_flight = ((timestamp_to_64bit(rx_timestamp_Initiator) - timestamp_to_64bit(timestamp_Initiator)) - delay*(1+clock_offset/67108864.0)) ; 
  //flugzeit*lightspeed /2 *conversion from UWB time units to seconds also sollte hier die Distanz in Metern rauskommen
  distance = (double) time_of_flight * 149896229 * (1.0 / (499.2e6 * 128.0)); 
  return true;
}

bool calculate_distance_double(void){//rechnet aus den Timestamps die Distanz aus und speichert sie in der globalen Variable distance
  //berechne den Delay1
  delay = (timestamp_to_64bit(timestamp) - timestamp_to_64bit(rx_timestamp)) & TS_MASK; 
  //berechne round trip2
  round_trip2 = ((timestamp_to_64bit(rx_timestamp2) - timestamp_to_64bit(timestamp)) & TS_MASK);
  //berechne den Delay2
  delay2=(timestamp_to_64bit(timestamp2) - timestamp_to_64bit(rx_timestamp_Initiator)) & TS_MASK;
  //berechne round trip1
  round_trip = ((timestamp_to_64bit(rx_timestamp_Initiator) - timestamp_to_64bit(timestamp_Initiator)) & TS_MASK);
  //gesamte zeit zwichen ersten sendung und dem ankommen der antwort minus dem delay im DW selber also nur die flugzeit
  time_of_flight =((double)round_trip*(double)round_trip2 - (double)delay*(double)delay2)/((double)round_trip + (double)round_trip2 + (double)delay + (double)delay2); 
  //flugzeit*lightspeed /2 *conversion from UWB time units to seconds also sollte hier die Distanz in Metern rauskommen
  distance = (double) time_of_flight * 299792458 * (1.0 / (499.2e6 * 128.0)); 
  return true;
}
void encode_timestamps(uint8_t *message){//füllt die timestamps in die Nachricht ein
  for(int i = 0; i < 5; i++) //die timestamps in das zu sendende Paket schreiben
  {
    message[10 + i] = timestamp[i]; //10 stellen nach DECAWAVE ersten 5 die sendezeit des ersten und danach die empfangszeit des antwortpakets
    message[15 + i] = rx_timestamp[i]; 
  }
}









void send_ranging(void){//INITIATOR seite ohne delayed TX
  
  dwt_forcetrxoff(); //drin lassen?

  send_message(tx_msg, sizeof(tx_msg), timestamp); //speichert auch timestamp
  
  if(receive_message(rx_timestamp)){//speichert auch rx_timestamp
    
    encode_timestamps(tx_msg2); //füllt die timestamps in die Nachricht ein
  
    send_message(tx_msg2, sizeof(tx_msg2), NULL); //sendet die Nachricht mit den timestamps
  }  
}

void send_ranging_double(void){//INITIATOR seite mit delayed TX umbenennen
  
  dwt_forcetrxoff(); //drin lassen?

  send_message(tx_msg, sizeof(tx_msg), timestamp); //speichert auch timestamp
  
  if(receive_message(rx_timestamp)){//speichert auch rx_timestamp
    message_delay = (timestamp_to_64bit(rx_timestamp) + (650 * 63898)) >> 8; //speichert auch timestamp2
    
    //16.. antenna delay  besser an einer stelle defnieren um anzupassen
    bit_to_timestamp(((message_delay & 0xFFFFFFFEUL) << 8) + 16385, timestamp2);

    

    for(int i = 0; i < 5; i++) //die timestamps in das zu sendende Paket schreiben
    {
      tx_msg3[10 + i] = timestamp[i]; //10 stellen nach DECAWAVE ersten 5 die sendezeit des ersten und danach die empfangszeit des antwortpakets
      tx_msg3[15 + i] = rx_timestamp[i]; 
      tx_msg3[20 + i] = timestamp2[i];
    }
    send_message_delayed(tx_msg3, sizeof(tx_msg3), message_delay, NULL); //sendet die Nachricht mit den timestamps
  }  
}

bool receive_ranging(void){//RESPONDER seite ohne delayed TX

  if(receive_message(rx_timestamp)){
    
   //empfange die erste Nachricht und speichere die timestamps
  
    usleep(50); //warte ? bis die Antwort rausgeht, damit der andere auch Zeit hat zu empfangen und die Zeit zu speichern 
    
    send_message(tx_msg, sizeof(tx_msg), timestamp); //response

    start = LL_TIM_GetCounter(TIM1);

    while(rx_buffer[2] != 1){//empfange pakete bis das richtige kommt oder timeout
      
      receive_message(NULL);//empfange die zweite Nachricht und speichere die timestamps


      if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
        {
          // Timeout occurred
          return false;
        }
    
    }

    if(!calculate_distance()){ //berechne die Distanz
      return false;
  }
  return true;
} else {
    return false;
  } 
}

bool receive_ranging_double(void){ //RESPONDER seite mit delayed TX
  //hier bei den receive funktionen auch abfragen ob die geklappt haben?
  if(receive_message(rx_timestamp)){ //empfange die erste Nachricht und speichere die timestamps
    
    //usleep(50); //klappt auch ohne sleep
    
    send_message(tx_msg, sizeof(tx_msg), timestamp); //response

    start = LL_TIM_GetCounter(TIM1);

    while(rx_buffer[2] != 2){//empfange pakete bis das richtige kommt oder timeout
      
      receive_message(rx_timestamp2); //empfange die zweite Nachricht und speichere die timestamps

      if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
        {
          // Timeout occurred
          return false;
        }
    
    }

    if(!calculate_distance_double()){ //berechne die Distanz
      return false;
    }
    return true;
} else {
    return false;
}
  
} 


uint64_t timestamp_to_64bit(uint8_t *timestamp) //wandelt die 5 Byte Timestamp in eine 64 Bit Zahl um, damit man damit rechnen kann. Die oberen 24 Bit sind immer 0.
{
  uint64_t ts = 0;
  for (int i = 4; i >= 0; i--)
  {
    ts <<= 8;
    ts |= timestamp[i];
  }
  return ts & TS_MASK; //maske um die 40 bit timestamp overflow zu behandeln.
}

void bit_to_timestamp(uint64_t ts, uint8_t *timestamp) //wandelt eine 64 Bit Zahl in eine 5 Byte Timestamp um, damit man sie in die Nachricht schreiben kann. Die oberen 24 Bit werden verworfen.
{
  for (int i = 4; i >= 0; i--)
  {
    timestamp[i] = (ts >> (i * 8)) & 0xFF;
  }
  
}

void waitforsysstatus(uint32_t *lo_result, uint32_t *hi_result, uint32_t lo_mask, uint32_t hi_mask) //wartet auf einen bestimmten Status im Systemstatusregister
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
            //timeout unnötig da automatisch eine flag gesetzt wird wenn der receive timeout erreicht ist.also die while schleife terminiert wenn diese timeout flag abgefragt wird.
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
          
          //timeout unnötig da automatisch eine flag gesetzt wird wenn der receive timeout erreicht ist.also die while schleife terminiert wenn diese timeout flag abgefragt wird.
          if(((LL_TIM_GetCounter(TIM1)-start) & UINT16_MAX) > uDelay)
                {
                  timeout=1;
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
  //wird für responder und initiator einzeln gemacht
  //dwt_setrxantennadelay(16385);
  //dwt_settxantennadelay(16385);
  //dwt_setrxaftertxdelay(240);
  //dwt_setrxtimeout(0); //0 für responder und 4000 für initiator
  dwt_setlnapamode(DWT_LNA_ENABLE);
  port_set_dw_ic_spi_fastrate();
}


