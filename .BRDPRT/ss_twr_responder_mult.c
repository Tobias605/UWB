#include <stdint.h>
#include <deca_device_api.h>
#include <deca_probe_interface.h>
#include <port.h>
#include <stdio.h>
#include <main.h>
#include <meins.h>
#include <ss_twr_responder_mult.h>
//evtl nur ein mal für responder und initiator definieren
#define TX_ANT_DLY 16385 //delay between sending the command and the signal actually leaving the antenna
#define RX_ANT_DLY 16385 //same thing but other way around. Both vales may need to be calibrated for max precision
/* UWB microsecond (uus) to device time unit (dtu, around 15.65 ps) conversion factor.
 * 1 uus = 512 / 499.2 s and 1 s = 499.2 * 128 dtu. */
#define UUS_TO_DWT_TIME 63898 //eine us = 63898 dwt time units
#define RESP_MSG_TS_LEN 4 //Länge der Timestamps im Antwortpaket
#define ID 0U //ID dieses Responders


//hier checken ob angesprochen mit eindeutiger ID
static uint8_t rx_poll_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'I', '?', 'R', ID, 0xE0, 0, 0 };
static uint8_t tx_resp_msg[] = { 0x41, 0x88, 0, 0xCA, 0xDE, 'R', ID, 'I', '?', 0xE1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };


static uint8_t frame_seq_nb = 0;

#define RX_BUF_LEN 12 //how long is the expected message
static uint8_t rx_buffer[RX_BUF_LEN]; //incoming message buffer

static uint32_t status_reg = 0; 

#define POLL_RX_TO_RESP_TX_DLY_UUS 650 // Delay between receiving a poll message and sending a response message, in UWB microseconds. May need to be adjusted.

static uint64_t poll_rx_ts;
static uint64_t resp_tx_ts;

void ss_twr_responder_tdma(){
    //set antenna delay kann im setup gemacht werden da die sich nicht ändert
    dwt_setrxantennadelay(RX_ANT_DLY);
    dwt_settxantennadelay(TX_ANT_DLY);

    //empfange nachricht
    dwt_writesysstatuslo(DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR); //lösche die Flags
    dwt_rxenable(DWT_START_RX_IMMEDIATE);
    waitforsysstatus(&status_reg, NULL, (DWT_INT_RXFCG_BIT_MASK | SYS_STATUS_ALL_RX_ERR), 0);
    if(status_reg & DWT_INT_RXFCG_BIT_MASK) //richtige Antwort empfangen
    {
        
        uint16_t frame_len = dwt_getframelength(0);
        if (frame_len <= sizeof(rx_buffer))
        {
            dwt_readrxdata(rx_buffer, frame_len, 0);
            rx_buffer[2] = 0;
            //wenn mehrere INITIATORS hier die INITIATOR ID auslesen und da auch hin antworten aber hier nicht nötig
            //INITIATOR_ID = rx_buffer[6]; //INITIATOR_ID auslesen
            //rx_poll_msg[6] = INITIATOR_ID; //hier INITIATOR_ID einfügen damit der vergleich auch mit mehreren INITIATORS klappt.
            //tx_resp_msg[8] = INITIATOR_ID; //hier INITIATOR_ID einfügen damit die Antwort an den richtigen INITIATOR geht.
            if(memcmp(rx_buffer, rx_poll_msg, 10) == 0) //prüfe ob die Nachricht die richtige ist hier wird auch nach ID gecheckt
            {
                uint32_t resp_tx_time;
                int ret;

                uint8_t ts_tab[5];
                int8_t i;
                dwt_readrxtimestamp(ts_tab, 0); //receive Timestamp und dann in 32 bit int umwandeln
                for (i = 4; i >= 0; i--)        //die anderen ignorieren und dann mit mod 32 die differenz ausrechnen
                {
                    poll_rx_ts <<= 8;
                    poll_rx_ts |= ts_tab[i];
                }
                //berechne die Zeit, zu der die Antwort gesendet werden soll mit der letzten empfangenen Zeit + der Verzögerung die verschiebung um 8 wird gemacht weil das DW3000 nur in gewissen abständen
                //einen TX planen kann und somit die untersten 9 bit immer 0 sind also reicht hier 32 bit später werden dann 0 hinzugefügt intern.
                resp_tx_time = (poll_rx_ts + (POLL_RX_TO_RESP_TX_DLY_UUS * UUS_TO_DWT_TIME)) >> 8;
                dwt_setdelayedtrxtime(resp_tx_time);

                //die gesendete zeit die sich aus der geplanten zeit + der antennenverzögerung ergibt und die 0en wieder hinzufügen
                resp_tx_ts = (((uint64_t)(resp_tx_time & 0xFFFFFFFEUL)) << 8) + TX_ANT_DLY;

                //fülle die timestamps in die Nachricht ein
                for (i = 0; i < RESP_MSG_TS_LEN; i++)
                {
                    tx_resp_msg[i+10] = (uint8_t)(poll_rx_ts >> (i * 8));
                }
                for (i = 0; i < RESP_MSG_TS_LEN; i++)
                {
                    tx_resp_msg[i+14] = (uint8_t)(resp_tx_ts >> (i * 8));
                }

                tx_resp_msg[2] = frame_seq_nb;

                //sende die Antwortnachricht mit der geplanten Zeit
                dwt_writetxdata(sizeof(tx_resp_msg), tx_resp_msg, 0); 
                dwt_writetxfctrl(sizeof(tx_resp_msg), 0, 1);          
                ret = dwt_starttx(DWT_START_TX_DELAYED);

                if (ret == DWT_SUCCESS)
                {
                    waitforsysstatus(NULL, NULL, DWT_INT_TXFRS_BIT_MASK, 0);

                    dwt_writesysstatuslo(DWT_INT_TXFRS_BIT_MASK);

                    frame_seq_nb++;
                }

            }
        }    
    }
    else {
        dwt_writesysstatuslo(SYS_STATUS_ALL_RX_ERR);
    }

}