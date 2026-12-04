#include <stdint.h>
#include <deca_device_api.h>
#include <deca_probe_interface.h>
#include <port.h>
#include <stdio.h>
#include <main.h>
#include <ss_twr_initiator.h>
#include <meins.h>



#define TX_ANT_DELAY 16385U  //Antenna delay TX
#define RX_ANT_DELAY 16385U  //Antenna delay RX

#define RX_BUF_LEN 20 //Länge des Empfangspuffers
#define RESP_MSG_TS_LEN 4 //Länge der Timestamps im Antwortpaket
#define SPEED_OF_LIGHT 299702547 //in m/s
#define POLL_TX_TO_RESP_RX_DLY_UUS 240 // Delay between frames, in UWB microseconds. See NOTE 1 below. 
#define RESP_RX_TIMEOUT_UUS 400 // Receive response timeout. See NOTE 5 below. 



static uint8_t tx_poll_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'W', 'A', 'V', 'E', 0xE0, 0, 0 };
static uint8_t rx_resp_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'V', 'E', 'W', 'A', 0xE1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static double tof;
double distance;
static uint8_t rx_buffer[RX_BUF_LEN];
static uint32_t status_reg;
static uint8_t frame_seq_nb = 0;

void ss_twr_initiator(){
    dwt_setrxantennadelay(RX_ANT_DELAY);
    dwt_settxantennadelay(TX_ANT_DELAY);
    dwt_setrxaftertxdelay(POLL_TX_TO_RESP_RX_DLY_UUS);
    dwt_setrxtimeout(1000);
    tx_poll_msg[2] = frame_seq_nb; //brauche ich hier nicht kann also eig weg
    dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK); //lösche das Flag
    dwt_writetxdata(sizeof(tx_poll_msg), tx_poll_msg, 0);
    dwt_writetxfctrl(sizeof(tx_poll_msg) + 2, 0, 1);
    dwt_starttx(DWT_START_TX_IMMEDIATE); //kein response expected, da die receive funktion eh receiver an macht.
    while (!(dwt_readsysstatuslo() & DWT_INT_TXFRS_BIT_MASK)) 
    {
        //warte bis Übertragung abgeschlossen ist
    }
    dwt_rxenable(DWT_START_RX_IMMEDIATE);
    waitforsysstatus(&status_reg, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR), 0);
    
    

    frame_seq_nb++;
  
    if(status_reg & DWT_INT_RXFCG_BIT_MASK) //richtige Antwort empfangen
    {
        uint16_t frame_len = dwt_getframelength(0);
        dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK); //lösche das Flag
        dwt_readrxdata(rx_buffer, frame_len, 0);
        rx_buffer[2] = 0;
        if(memcmp(rx_buffer, rx_resp_msg, 10) == 0) //prüfe ob die Nachricht die richtige ist
        {
            uint32_t poll_tx_ts, resp_rx_ts, poll_rx_ts, resp_tx_ts;
            int32_t rtd_init, rtd_resp;
            float clockOffsetRatio;

            poll_tx_ts = dwt_readtxtimestamplo32();
            resp_rx_ts = dwt_readrxtimestamplo32(0);

            clockOffsetRatio = ((float)dwt_readclockoffset()) / (uint32_t)(1 << 26); //geteilt durch 2^26 um den Clock Offset zu berechnen


            //zeiten von der nachricht lesen
            int i;
            poll_rx_ts = 0;
            for (i = 0; i < RESP_MSG_TS_LEN; i++)
            {
                poll_rx_ts += (uint32_t)rx_buffer[10+i] << (i * 8);
            }
            
            resp_tx_ts = 0;
            for (i = 0; i < RESP_MSG_TS_LEN; i++)
            {
                resp_tx_ts += (uint32_t)rx_buffer[14+i] << (i * 8);
            }

            //ausrechnen der Distanz
            rtd_init = resp_rx_ts - poll_tx_ts; //zeit zwischen senden der ersten und empfangen der final nachricht
            rtd_resp = resp_tx_ts - poll_rx_ts; //zeit im Responder
            tof = ((rtd_init - rtd_resp * (1 - clockOffsetRatio)) / 2.0) * DWT_TIME_UNITS;
            distance = tof * SPEED_OF_LIGHT;
            

            //an PC senden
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
        

        
        
    }
    else //fehlerhaftes Paket empfangen
    {
        dwt_forcetrxoff(); //manuell receive ausschalten

        dwt_writesysstatuslo(SYS_STATUS_ALL_RX_TO | SYS_STATUS_ALL_RX_ERR);
 
        
    }

    Sleep(100); //warte 1 sekunde bis zum nächsten Durchlauf


}