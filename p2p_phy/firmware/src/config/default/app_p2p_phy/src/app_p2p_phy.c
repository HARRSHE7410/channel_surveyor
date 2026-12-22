/*******************************************************************************
 P2P PHY Application based on IEEE 802.15.4 Standalone PHY Source File

  Company:
    Microchip Technology Inc.

  File Name:
    app_p2p_phy.c

  Summary:
    This file contains the P2P PHY Application functions for this project.

  Description:
   This file contains the P2P PHY Application functions for this project.
 *******************************************************************************/

// DOM-IGNORE-BEGIN
/*******************************************************************************
* Copyright (C) 2025 Microchip Technology Inc. and its subsidiaries.
*
* Subject to your compliance with these terms, you may use Microchip software
* and any derivatives exclusively with Microchip products. It is your
* responsibility to comply with third party license terms applicable to your
* use of third party software (including open source software) that may
* accompany Microchip software.
*
* THIS SOFTWARE IS SUPPLIED BY MICROCHIP "AS IS". NO WARRANTIES, WHETHER
* EXPRESS, IMPLIED OR STATUTORY, APPLY TO THIS SOFTWARE, INCLUDING ANY IMPLIED
* WARRANTIES OF NON-INFRINGEMENT, MERCHANTABILITY, AND FITNESS FOR A
* PARTICULAR PURPOSE.
*
* IN NO EVENT WILL MICROCHIP BE LIABLE FOR ANY INDIRECT, SPECIAL, PUNITIVE,
* INCIDENTAL OR CONSEQUENTIAL LOSS, DAMAGE, COST OR EXPENSE OF ANY KIND
* WHATSOEVER RELATED TO THE SOFTWARE, HOWEVER CAUSED, EVEN IF MICROCHIP HAS
* BEEN ADVISED OF THE POSSIBILITY OR THE DAMAGES ARE FORESEEABLE. TO THE
* FULLEST EXTENT ALLOWED BY LAW, MICROCHIP'S TOTAL LIABILITY ON ALL CLAIMS IN
* ANY WAY RELATED TO THIS SOFTWARE WILL NOT EXCEED THE AMOUNT OF FEES, IF ANY,
* THAT YOU HAVE PAID DIRECTLY TO MICROCHIP FOR THIS SOFTWARE.
*******************************************************************************/
// DOM-IGNORE-END
// *****************************************************************************
// *****************************************************************************
// Section: Included Files
// *****************************************************************************
// *****************************************************************************

#include "definitions.h"
#if defined(RF215V3)
#include "config/default/driver/IEEE_802154_PHY/phy/at86rf215/inc/tal_multi_trx.h"
#endif
// *****************************************************************************
// *****************************************************************************
// Section: Macros
// *****************************************************************************
// *****************************************************************************

static APP_STATES_PARAM appStatesParam;
static char consoleBuffer[APP_PAYLOAD_BUFFER_SIZE];
static SYS_CONSOLE_HANDLE uartConsoleHandle;
static ssize_t nUnreadBytes;
static uint8_t readBytesConsole[APP_PAYLOAD_BUFFER_SIZE], inc, nextLoc, len;
static uint8_t *pReadBytes, *pReadBytesConsole;
static bool payloadMaxLimitFlag, payloadFragmentLimit, contDataModeflag;
static OSAL_RESULT osalResult;
extern TaskHandle_t xSYS_CMD_Tasks;
APP_NWK_PARAM appNwkParam;
DEVICE_TABLE deviceTable[NUM_OF_DEVICES]; 
bool dataModeTimerStartFlag;
static PHY_FrameInfo_t txFrameInfo;
#if defined(ENABLE_DEVICE_DEEP_SLEEP)
static bool phyBusy = false;
static bool deviceCanSleep = false;
static bool APP_ReadyToSleep(uint32_t *sleepDuration);
#endif
// *****************************************************************************
// *****************************************************************************
// Section: Type Definitions
// *****************************************************************************
// *****************************************************************************
//DeviceTable_t deviceTable[NUM_OF_DEVICES];
static void app_P2P_Phy_EdSweepStep(void);
bool app_P2P_Phy_Init(void){

        SYS_CONSOLE_MESSAGE("\r\n=====P2P PHY APP INIT======\r\n");
        PhyCmdTable_Init();
        uartConsoleHandle = SYS_CONSOLE_HandleGet(SYS_CONSOLE_INDEX_0);
        APP_OP_STATE_T app_op_state;
        APP_NWK_PARAM *pAppnwkParam;
        pAppnwkParam = app_P2P_Phy_AssignNWKParams();
        app_op_state = app_P2P_Phy_SetNWKParams(pAppnwkParam);
        if(app_op_state == APP_PIB_ATTR_SET_FAILURE)
        {
            return false;
        }
        else
        {
            DEVICE_TABLE devtable_1;
            devtable_1.ieeeAddr = appNwkParam.ieeeAddress;
            devtable_1.shortAddr = appNwkParam.srcAddress;
            app_P2P_Phy_SetDeviceTableInfo(SOURCE_DEV_INDEX,&devtable_1);   
            DEVICE_TABLE devtable_2;
            devtable_2.ieeeAddr = appNwkParam.dstIeeeAddress;
            devtable_2.shortAddr = appNwkParam.dstAddress;
            app_P2P_Phy_SetDeviceTableInfo(DEST_DEV_INDEX,&devtable_2);
	        app_P2P_Phy_ConfigDataReception();
            app_P2P_Phy_setAddressModes(FCF_SHORT_ADDR, FCF_SHORT_ADDR);
            app_P2P_Phy_setFrameType(FCF_FRAMETYPE_DATA);
            sysTimerFlag.periodicSysTimer = 10000U;
            sysTimerFlag.singleShotSysTimer = 10000U;
            sysTimerFlag.throughputSysTimer = 1000000U;
            appNwkParam.nPerTestPackets = 100U;
#if defined(RF215V3)
            PHY_SetMod(RF09);
#endif
            return true;   
        }
}


void app_P2P_Phy_TaskHandler(APP_Msg_T *appModeSwitch){

    switch((APP_Mode_T)appModeSwitch->msgId)
    {            
        case APP_CMD_TASK_SUSPEND:
        {
            memset(readBytesConsole, 0, sizeof(readBytesConsole));
            memset(consoleBuffer, 0, sizeof(consoleBuffer));
            vTaskSuspend(xSYS_CMD_Tasks);
            nextLoc = inc = len = 0;
            payloadMaxLimitFlag = false;
            payloadFragmentLimit = false;
            pReadBytes = (uint8_t *)consoleBuffer; 
            pReadBytesConsole = readBytesConsole;
            appStatesParam.appOpModes = DATA_MODE;
            appModeSwitch->msgId = (uint8_t)APP_DATA_MODE;
            osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
            osalResult = osalResult;//MISRA C-2012 Rule 17.7
            break;
        }
                                        
        case APP_DATA_MODE:
        {
        uint8_t temp = 0;
        ssize_t sysConsoleRead;
        nUnreadBytes = SYS_CONSOLE_ReadCountGet(uartConsoleHandle);
        if((nUnreadBytes >= 1))
        {
            if( dataModeTimerStartFlag == false)
            {
               dataModeTimerStartFlag = true;
               sysTimerFlag.sysTimerDataModeHandle = SYS_TIME_CallbackRegisterUS(&app_P2P_Phy_systimerCallbackDataMode, (uintptr_t)&temp, sysTimerFlag.singleShotSysTimer, SYS_TIME_SINGLE); 
               if(sysTimerFlag.sysTimerDataModeHandle == SYS_TIME_HANDLE_INVALID)
               {
                   dataModeTimerStartFlag = false;
               }
            }
            sysConsoleRead = SYS_CONSOLE_Read(uartConsoleHandle, consoleBuffer, (size_t)nUnreadBytes);
            sysConsoleRead = sysConsoleRead;
            len = len + ((uint8_t)nUnreadBytes);
            SYS_CONSOLE_PRINT("%s",consoleBuffer);//enable local echo in teraterm
            for(uint8_t i=0; i < ((uint8_t)nUnreadBytes); i++)
            {                
                if((*(pReadBytes + i)) != ((uint8_t)'\n'))
                {
                    
                    if((*(pReadBytes + i)) == ((uint8_t)'&'))
                    {
                        inc = inc + 1U;
                        if(inc > 2U)
                        {
                            appStatesParam.appOpModes = CMD_MODE;
                            inc = 0;
                            vTaskResume(xSYS_CMD_Tasks);
                            SYS_CONSOLE_MESSAGE("\nCMD>\n");
                            app_P2P_Phy_stopActiveModes();
                        }
                    }
                    else
                    {
                        inc = 0;
                    }
                    *(pReadBytesConsole + nextLoc + i) = *(pReadBytes + i);                  
                    contDataModeflag = true;    
                }
                else
                {
                  
                    SYS_TIME_RESULT timerDestroy = SYS_TIME_TimerDestroy(sysTimerFlag.sysTimerDataModeHandle);
                    timerDestroy = timerDestroy;
                    if((len > (uint8_t)(aMaxPHYPacketSize - appNwkParam.frameOverHead)) && (len != 0U))
                    {
#if defined(ENABLE_CONSOLE)
//                        SYS_CONSOLE_MESSAGE("\r\n Data Limit reached/not within range\r\n");
#endif
                        payloadMaxLimitFlag = true;
                        if(len > 232U)
                        {
                            payloadFragmentLimit = true;
                        }
                    }

                    contDataModeflag = false;
                    break;
                }
            }
            nextLoc += ((uint8_t)nUnreadBytes);
        }
        if(appStatesParam.appOpModes == DATA_MODE)
        {
            if((contDataModeflag == true) || (nUnreadBytes == 0) || (len == 0U))
            {
                appModeSwitch->msgId = (uint8_t)APP_DATA_MODE;//MISRA C-2012 Rule 10.3
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
            }
            else if(((contDataModeflag == false) && (payloadMaxLimitFlag == true) && (payloadFragmentLimit == false)))
            {
#if defined(ENABLE_CONSOLE)
               SYS_CONSOLE_PRINT("\r\n No of Bytes %d\n",len);
               SYS_CONSOLE_PRINT("\r\n No of Bytes sent in 1st iteration %d\n",(aMaxPHYPacketSize - appNwkParam.frameOverHead));
#endif
                app_P2P_Phy_ParseUserdefinedData(readBytesConsole, (aMaxPHYPacketSize - appNwkParam.frameOverHead));    
            }
            else if((payloadMaxLimitFlag == true) && (payloadFragmentLimit == true))
            {
#if defined(ENABLE_CONSOLE)
                SYS_CONSOLE_PRINT("\r\n Payload length is beyond Limit, Discarding..\r\n");
#endif
                appModeSwitch->msgId = (uint8_t)APP_RESUME_DATA_MODE;
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
            }
            else if(((contDataModeflag == false) && (len == 1U) && (readBytesConsole[0] == 0U)))
            {
                appModeSwitch->msgId = (uint8_t)APP_DATA_MODE;
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
            }
            else
            { 
#if defined(ENABLE_CONSOLE)
               SYS_CONSOLE_PRINT("\r\n No of Bytes %d\n",len);
#endif
                app_P2P_Phy_ParseUserdefinedData(readBytesConsole, len);
            }
            osalResult = osalResult;
        }
        break;
        }
                                 
        case APP_RESUME_DATA_MODE:
        {
            memset(readBytesConsole, 0, sizeof(readBytesConsole));
            memset(consoleBuffer, 0, sizeof(consoleBuffer));
            nextLoc = inc = len = 0;
            appStatesParam.appOpModes = DATA_MODE;
            payloadMaxLimitFlag = false;
            payloadFragmentLimit = false;
            dataModeTimerStartFlag = false;
//            sysTimerFlag.sysTimerDataModeHandle = SYS_TIME_TimerCreate(0, SYS_TIME_MSToCount(sysTimerFlag.singleShotSysTimer), &app_P2P_Phy_systimerCallbackDataMode, (uintptr_t)&temp, SYS_TIME_SINGLE);
            appModeSwitch->msgId = (uint8_t)APP_DATA_MODE;
            osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
            osalResult = osalResult;
            break; 
        }
        
        case APP_FRAGMENT_DATA_MODE:
        {
            payloadMaxLimitFlag = false;
            PAL_TimerDelay(10000);
#if defined(ENABLE_CONSOLE)
            SYS_CONSOLE_PRINT("\r\n No of Bytes sent in 2nd iteration %d\n",(len - (uint8_t)(aMaxPHYPacketSize - appNwkParam.frameOverHead)));
#endif
            app_P2P_Phy_ParseUserdefinedData((readBytesConsole + (aMaxPHYPacketSize - appNwkParam.frameOverHead)), (len - (uint8_t)(aMaxPHYPacketSize - appNwkParam.frameOverHead)));     
            break;
        }
        
        case APP_SYSTIMER_EXPIRY_DATA_ENTRY:
        {
            if(appStatesParam.appOpModes == DATA_MODE)
            {

            if((len > (uint8_t)(aMaxPHYPacketSize - appNwkParam.frameOverHead)) && (len != 0U))
            {
#if defined(ENABLE_CONSOLE)
//                SYS_CONSOLE_MESSAGE("\r\n Data Limit reached\r\n");
#endif
                payloadMaxLimitFlag = true;
                if(len > 232U)
                {
                    payloadFragmentLimit = true;
                }
            }
            if((contDataModeflag == true) && (payloadMaxLimitFlag == true) && (payloadFragmentLimit == false))
            {
#if defined(ENABLE_CONSOLE)
            //    SYS_CONSOLE_PRINT("\r\n No of Bytes %d\n",len);
               SYS_CONSOLE_PRINT("\r\n No of Bytes sent in 1st iteration %d\n",(aMaxPHYPacketSize - appNwkParam.frameOverHead));
#endif
                app_P2P_Phy_ParseUserdefinedData(readBytesConsole, (aMaxPHYPacketSize - appNwkParam.frameOverHead));
            }
            else if((payloadMaxLimitFlag == true) && (payloadFragmentLimit == true))
            {
#if defined(ENABLE_CONSOLE)
                SYS_CONSOLE_PRINT("\r\n Payload length is beyond Limit, Discarding..\r\n");
#endif
                appModeSwitch->msgId = (uint8_t)APP_RESUME_DATA_MODE;
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
                osalResult = osalResult;
            }
            else if((len == 0U) || ((len == 1U) && (readBytesConsole[0] == 0U)))
            {
                appModeSwitch->msgId = (uint8_t)APP_RESUME_DATA_MODE;
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
                osalResult = osalResult;
            }
            else
            { 
#if defined(ENABLE_CONSOLE)
//                SYS_CONSOLE_PRINT("\r\n No of Bytes %d\n",len);
#endif
                app_P2P_Phy_ParseUserdefinedData(readBytesConsole, len);
            }
            }
            break;

        }
                                        
        case APP_SYSTIMER_START_PERIODIC_TEST_MODE:
        {
#ifdef ENABLE_DEVICE_DEEP_SLEEP
            if (deviceCanSleep == true) 
            {
                PHY_TrxSleep(SLEEP_MODE_1);
                APP_Msg_T sleepReq;
                sleepReq.msgId = APP_DEVICE_SLEEP;

                (void) OSAL_QUEUE_Send(&appData.appQueue, &sleepReq, 0);
            } else
#endif
            uint8_t temp = 0;
            memset(appModeSwitch->msgData, 0, sizeof(appModeSwitch->msgData));
            sysTimerFlag.sysTimerPeriodicTestModeHandle = SYS_TIME_CallbackRegisterUS(&app_P2P_Phy_systimerCallbackTestMode, (uintptr_t)&temp, sysTimerFlag.periodicSysTimer, SYS_TIME_SINGLE); 
            if(sysTimerFlag.sysTimerPeriodicTestModeHandle == SYS_TIME_HANDLE_INVALID)
            {
                appModeSwitch->msgId = (uint8_t)APP_SYSTIMER_START_PERIODIC_TEST_MODE;
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, appModeSwitch, 0);
                osalResult = osalResult;
            }
            else
            {
#if defined(ENABLE_CONSOLE)
                // SYS_CONSOLE_PRINT("\r\nTimer Started with period %x\r\n",sysTimerFlag.periodicSysTimer);
#endif
            }
            break;
        }
                               
        case APP_SYSTIMER_EXPIRY_PERIODIC_TEST_MODE:
        {
            appStatesParam.appOpModes = TEST_MODE;
            app_P2P_Phy_TestMode(PERIOD_TEST_MODE);
            break;
        }
                    
        case APP_CONTINUOUS_DATA_TEST_MODE:
        {
//            PAL_TimerDelay(1000000);
            app_P2P_Phy_TestMode(CONT_TEST_MODE);
            break;
        }
                    
        case APP_PER_TEST_MODE:
        {
            app_P2P_Phy_TestMode(PER_TEST_MODE);
            break;
        }
                    
        case APP_PROMISCUOUS_MODE:
        {
            app_P2P_Phy_TestMode(PROM_TEST_MODE);
            break;
        }
    
        case APP_THROUGHPUT_TEST_MODE:
        {
            app_P2P_Phy_TestMode(THROUGHPUT_TEST_MODE);
            break;
        }                     
                    
        case APP_ED_SWEEP_STEP:
        {
            app_P2P_Phy_EdSweepStep();
            break;
        }
        case APP_PACKET_DISP_EVENT:
        {
            appPacketDisplay(appModeSwitch);
            break;
        }
#ifdef ENABLE_DEVICE_DEEP_SLEEP       
        case APP_DEVICE_SLEEP:
        {
            Handle_DeviceSleep();
        }
            break;
#endif           
        default:
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_MESSAGE("\r\nIDLE MODE\r\n");
#endif
            break; 
        }
                    
    }
}
#ifdef ENABLE_DEVICE_DEEP_SLEEP

typedef __PACKED_STRUCT phy_ds_param{
    uint32_t channel;
    uint32_t channelPage;
    uint32_t srcPanId;
    uint32_t dstPanId;
    uint32_t srcAddress;
    uint32_t srcAddrMode;
    uint32_t dstAddress;
    uint32_t dstAddrMode;
    uint32_t txPowerDBm;
    uint32_t txPower;
    uint32_t unicastFlagPredefData;
    uint32_t unicastFlagUserDefData;
    uint32_t pibAttributeStatus;
    uint32_t edScan;
    uint32_t cca;
    uint32_t csma;
    uint32_t PromiscuousMode;
    uint32_t frameRetry;
    uint32_t maxBE;
    uint32_t minBE;
    uint32_t ackReq;
    uint32_t frameType;
    uint32_t frameOverHead;
    uint32_t txStatusFrameSent;
    uint32_t txDoneCbStatus;
    uint64_t extendedSrcAddress;
    uint64_t ieeeAddress;
    uint64_t extendedDstAddress;
    uint64_t dstIeeeAddress;
    uint64_t nPacketsSent;
    uint64_t nBytesSent;
    uint64_t nPacketsRcvdAck;
    uint64_t nPerTestPackets;

}
PHY_Ds_Param_t;
static PHY_Ds_Param_t __attribute__((persistent)) mdsParam;
static PHY_Ds_Param_t param1;
static void memcpy4ByteAligned(void* outbuf, void* inbuf, uint16_t length) {
    static uint16_t mod_size;
    static uint16_t size;
    static uint16_t k;
    uint32_t* src = (uint32_t*) inbuf;
    uint32_t* dst = (uint32_t*) outbuf;

    mod_size = (length % 4U);
    // total_length is in multiple of 4
    if (mod_size != 0U) {
        size = length + 4U - mod_size;
    } else {
        size = length;
    }

    size = size >> 2;
    for (k = 0; k < size; k++) {
        *dst = *src;
        src++;
        dst++;
    }
}

static void PHY_ReadyToDeepSleep(void) {
    PHY_Ds_Param_t param;
    PHY_Retval_t pibStatus = PHY_FAILURE;

    param.channelPage = appNwkParam.channelPage;
    param.dstAddress = appNwkParam.dstAddress;

    
    pibStatus = PHY_PibGet(macPANId, (uint8_t *) & appNwkParam.srcPanId);
    param.srcPanId = (uint32_t) appNwkParam.srcPanId;

    pibStatus = PHY_PibGet(macShortAddress, (uint8_t *) & appNwkParam.srcAddress);
    param.srcAddress = (uint32_t) appNwkParam.srcAddress;

    pibStatus = PHY_PibGet(macIeeeAddress, (uint8_t *) & appNwkParam.ieeeAddress);
    param.ieeeAddress = appNwkParam.ieeeAddress;

    uint8_t channelBeforeSleep;
    pibStatus = PHY_PibGet(phyCurrentChannel, &channelBeforeSleep);
    param.channel = (uint32_t) channelBeforeSleep;

    memcpy4ByteAligned(&mdsParam, &param, ((uint16_t)sizeof (mdsParam)));
    (void) pibStatus;

}

static void PHY_WakeUpFromDeepSleep(void) {

    memcpy4ByteAligned(&param1, &mdsParam, ((uint16_t)sizeof (mdsParam)));

    appNwkParam.channel = param1.channel;
    appNwkParam.channelPage = param1.channelPage;
    appNwkParam.dstAddress = param1.dstAddress;

    PibValue_t pibValue;
    PHY_Retval_t pibStatus = PHY_FAILURE;

    pibValue.pib_value_8bit = appNwkParam.channel;
    pibStatus = PHY_PibSet(phyCurrentChannel, &pibValue);
    SYS_CONSOLE_PRINT("INSIDE WAKEUP %d",appNwkParam.channel);
    
    pibValue.pib_value_8bit = appNwkParam.channelPage;
    pibStatus = PHY_PibSet(phyCurrentPage, &pibValue);

    pibValue.pib_value_16bit = param1.srcAddress;
    pibStatus = PHY_PibSet(macShortAddress, &pibValue);

    pibValue.pib_value_64bit = param1.ieeeAddress;
    pibStatus = PHY_PibSet(macIeeeAddress, &pibValue);

    pibValue.pib_value_16bit = param1.srcPanId;
    pibStatus = PHY_PibSet(macPANId, &pibValue);

    (void) pibStatus;
}
void retainParams(void)
{
    PHY_WakeUpFromDeepSleep();
}
void PHY_Wakeup(void) {
    /* Retrieve MAC Parameters from Retention RAM after Deepsleep wakeup*/
    PHY_WakeUpFromDeepSleep();
}

#endif
#ifdef ENABLE_DEVICE_DEEP_SLEEP

void Handle_DeviceSleep(void) 
{
    uint32_t sleepDuration;
    if (APP_ReadyToSleep(&sleepDuration)) 
    {
        /* Enter system sleep mode */
        DEVICE_EnterDeepSleep(true, sleepDuration);
    }

}


static bool APP_ReadyToSleep(uint32_t *sleepDuration) 
{
    bool sleep = false;

    if (deviceCanSleep) {
        if ((bool) (PHY_ReadyToSleep())) {
            *sleepDuration = SLEEP_DURATION_MS;
            sleep = true;
        }
#ifdef ENABLE_DEVICE_DEEP_SLEEP
        else {
            APP_Msg_T sleepReq;
            sleepReq.msgId = APP_DEVICE_SLEEP;
            PHY_TrxSleep(SLEEP_MODE_1);
            (void) OSAL_QUEUE_Send(&appData.appQueue, &sleepReq, 0);
        }
#endif

    }
    return sleep;
}

uint32_t PHY_ReadyToSleep(void) {
    uint32_t sleepTime = 0;
    PHY_TrxStatus_t trxStatus = PHY_GetTrxStatus();
    if (phyBusy || (trxStatus != PHY_TRX_SLEEP)) {
        sleepTime = 0;
    }
    else {
        sleepTime = 1UL;
#ifdef ENABLE_DEVICE_DEEP_SLEEP
        PHY_ReadyToDeepSleep();
#endif
    }
    return sleepTime;
}
#endif
void appPacketDisplay(APP_Msg_T *appMess)
{
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_MESSAGE("\r\n RX PKT\r\n");
    SYS_CONSOLE_MESSAGE("\r\n");
    for(uint8_t i = 1; i <= appMess->msgData[0]; i++)
    {
        SYS_CONSOLE_PRINT("%c",appMess->msgData[i]);
    }
    SYS_CONSOLE_MESSAGE("\r\n");
#endif
}
//If device index is 0xff/255 all the valid entries in the table will be displayed
void app_P2P_Phy_GetDeviceTableInfo(uint8_t dev_index)
{  
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n Device Index is : %d\n",dev_index);
#endif
    if(dev_index != 15U)
    {
            if(deviceTable[dev_index].valid == true)
            {
                SYS_CONSOLE_MESSAGE("\r\nDEVINDX\tSHORTADDR\tLQI\tRSSI\tTXPKTCNT\tRXPKTCNT\tIEEEADDR\r\n");
                SYS_CONSOLE_PRINT("%d\t",dev_index);
                SYS_CONSOLE_PRINT("0x%x\t\t",deviceTable[dev_index].shortAddr); 
                SYS_CONSOLE_PRINT("%d\t",deviceTable[dev_index].lqi);
                SYS_CONSOLE_PRINT("%d\t",deviceTable[dev_index].rssiVal);
                SYS_CONSOLE_PRINT("%8x\t",deviceTable[dev_index].txPacketCnt);
                SYS_CONSOLE_PRINT("%8x\t",deviceTable[dev_index].rxPacketCnt);
                SYS_CONSOLE_PRINT("%8x",deviceTable[dev_index].ieeeAddr);
            }
            else
            {
                SYS_CONSOLE_MESSAGE("\r\nDevice Index is empty\r\n");
            }

    }
    else
    {
        SYS_CONSOLE_MESSAGE("\r\nDEVINDX\tSHORTADDR\tLQI\tRSSI\tTXPKTCNT\tRXPKTCNT\tIEEEADDR\r\n");
        for(uint8_t i = 0; i<NUM_OF_DEVICES; i++)
        {
            if(deviceTable[i].valid == true)
            {
                SYS_CONSOLE_PRINT("%d\t",i);
                SYS_CONSOLE_PRINT("0x%x\t\t",deviceTable[i].shortAddr); 
                SYS_CONSOLE_PRINT("%d\t",deviceTable[i].lqi);
                SYS_CONSOLE_PRINT("%d\t",deviceTable[i].rssiVal);
                SYS_CONSOLE_PRINT("%8x\t",deviceTable[DEST_DEV_INDEX].txPacketCnt);
                SYS_CONSOLE_PRINT("%8x\t",deviceTable[DEST_DEV_INDEX].rxPacketCnt);
                SYS_CONSOLE_PRINT("%8x",deviceTable[i].ieeeAddr);
            }
           
        }
    }
}

void app_P2P_Phy_SetDeviceTableInfo(uint8_t dev_index, DEVICE_TABLE *devTable)
{
    deviceTable[dev_index].ieeeAddr = devTable->ieeeAddr;
    deviceTable[dev_index].shortAddr = devTable->shortAddr; 
    deviceTable[dev_index].valid = true;
}

APP_OP_STATE_T app_P2P_Phy_SetNWKParams(APP_NWK_PARAM *appnwkParam)
{
    PibValue_t pibValue;
    uint8_t tempVar;
    PHY_Retval_t attributeStatus;
    
        pibValue.pib_value_16bit = appnwkParam->srcAddress;
        attributeStatus = PHY_PibSet(macShortAddress, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(macShortAddress,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.srcAddress = pibValue.pib_value_16bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n Source Address : %d \r\n",appNwkParam.srcAddress);
#endif        
        }
    

        pibValue.pib_value_16bit = appnwkParam->srcPanId;
        attributeStatus = PHY_PibSet(macPANId, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(macPANId,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.srcPanId = pibValue.pib_value_16bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n PAN ID : %x \r\n",appNwkParam.srcPanId);
#endif
        }

    
    if(appnwkParam->cca.ccaMode > 0xdU)
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
    {
        pibValue.pib_value_8bit = appnwkParam->cca.ccaMode;
        attributeStatus = PHY_PibSet(phyCCAMode, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(phyCCAMode,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.cca.ccaMode = pibValue.pib_value_8bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n CCA mode : %d \r\n",appNwkParam.cca.ccaMode);
#endif
        }
    }
        
#if !defined(RF215V3) 
#if defined(PHY_AT86RF212B)
    if((appnwkParam->channelPage != 0x0U) && (appnwkParam->channelPage != 0x2U) && (appnwkParam->channelPage != 0x5U) && (appnwkParam->channelPage != 0x10U) && (appnwkParam->channelPage != 0x11U) && (appnwkParam->channelPage != 0x12U) && (appnwkParam->channelPage != 0x13U)) 
#else
    if((appnwkParam->channelPage != 0x0U) && (appnwkParam->channelPage != 0x2U) && (appnwkParam->channelPage != 0x10U) && (appnwkParam->channelPage != 0x11U))
#endif
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
#endif
    {
        pibValue.pib_value_8bit = appnwkParam->channelPage;
        attributeStatus = PHY_PibSet(phyCurrentPage, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
       { 
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(phyCurrentPage,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.channelPage = pibValue.pib_value_8bit;
#if defined(ENABLE_CONSOLE)
//        SYS_CONSOLE_PRINT("\r\n Channel pg : %d \r\n",appNwkParam.channelPage);
#endif
        }
    }
        
#if !defined(RF215V3)
#if defined(PHY_AT86RF212B)
    if((appnwkParam->channel < 0x0U) || (appnwkParam->channel > 0x0aU))   
#else
    if((appnwkParam->channel < 0xbU) || (appnwkParam->channel > 0x1aU))
#endif
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
#endif
    {
#ifdef RF215V3
        pibValue.pib_value_16bit = appnwkParam->channel;
#else
        pibValue.pib_value_8bit = appnwkParam->channel;
#endif
        attributeStatus = PHY_PibSet(phyCurrentChannel, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(phyCurrentChannel,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
       {
        appNwkParam.channel = pibValue.pib_value_8bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n Channel : %d \r\n",appNwkParam.channel);
#endif
       }
    }

        pibValue.pib_value_64bit = appnwkParam->ieeeAddress;
        attributeStatus = PHY_PibSet(macIeeeAddress,&pibValue);
    if(attributeStatus != PHY_SUCCESS)
    {
        appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
        appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
        return appStatesParam.appOpStates;
    }
    attributeStatus = PHY_PibGet(macIeeeAddress,(uint8_t *)&pibValue);
    if(attributeStatus == PHY_SUCCESS)
    {
        appNwkParam.extendedSrcAddress = appNwkParam.ieeeAddress = pibValue.pib_value_64bit;
#if defined(ENABLE_CONSOLE)
//        SYS_CONSOLE_PRINT("%8x",appNwkParam.ieeeAddress);
//        memcpy (&appNwkParam.ieeeAddress, &pibValue.pib_value_64bit, sizeof(pibValue.pib_value_64bit));
#endif
    }
    
    if((appnwkParam->maxBE < 0x3U) || (appnwkParam->maxBE > 0x8U) )
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
    {
        pibValue.pib_value_8bit = appnwkParam->maxBE;
        attributeStatus = PHY_PibSet(macMaxBE, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(macMaxBE,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.maxBE = pibValue.pib_value_8bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n MAX BE : %d \r\n",appNwkParam.maxBE);
#endif
        }
    }
    
    if(appnwkParam->minBE > 0x3U)
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
    {
        pibValue.pib_value_8bit = appnwkParam->minBE;
        attributeStatus = PHY_PibSet(macMinBE, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(macMinBE,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.minBE = pibValue.pib_value_8bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n MIN BE : %d \r\n",appNwkParam.minBE);
#endif
        }
    }
#if defined(RF215V3)
    if((appnwkParam->txPowerDBm < -17) || (appnwkParam->txPowerDBm > 14))    
#elif defined(PHY_AT86RF212B)
    if((appnwkParam->txPowerDBm < -25) || (appnwkParam->txPowerDBm > 11)) 
#else
   if((appnwkParam->txPowerDBm < -12) || (appnwkParam->txPowerDBm > 14))   
#endif
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
    {
        appNwkParam.txPowerDBm = appnwkParam->txPowerDBm;
        tempVar = (uint8_t)CONV_DBM_TO_phyTransmitPower(appnwkParam->txPowerDBm);
        pibValue.pib_value_8bit = tempVar;
        attributeStatus = PHY_PibSet(phyTransmitPower, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(phyTransmitPower,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
       {
            appNwkParam.txPower = pibValue.pib_value_8bit;	
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n TX Power : %d \r\n",appNwkParam.txPowerDBm);
#endif
       }        
    }

    appNwkParam.csma.csmaMode = appnwkParam->csma.csmaMode;
    appNwkParam.dstAddress = appnwkParam->dstAddress;
    appNwkParam.edScan.edscanDurationSYMBOLS = appnwkParam->edScan.edscanDurationSYMBOLS;
    appNwkParam.dstIeeeAddress = appnwkParam->dstIeeeAddress;
    if(appnwkParam->frameRetry > 7U)
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
    {
        pibValue.pib_value_8bit = appnwkParam->frameRetry;
        attributeStatus = PHY_PibSet(macMaxFrameRetries, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(macMaxFrameRetries,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
       {
            appNwkParam.frameRetry = pibValue.pib_value_8bit;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n MIN BE : %d \r\n",appNwkParam.minBE);
#endif
       }       
    }

#ifdef PROMISCUOUS_MODE
    
    pibValue.pib_value_bool = appnwkParam->PromiscuousMode;
    attributeStatus = PHY_PibSet(macPromiscuousMode, &pibValue);
    if(attributeStatus != PHY_SUCCESS){
        appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
        appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
        return appStatesParam.appOpStates;
    }
    attributeStatus = PHY_PibGet(macPromiscuousMode,(uint8_t *)&pibValue);
    if(attributeStatus == PHY_SUCCESS){
        appNwkParam.PromiscuousMode = pibValue.pib_value_bool;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\n MIN BE : %d \r\n",appNwkParam.minBE);
#endif
    }
#endif
    
    if(appnwkParam->csma.csmaBackoff > 5U)
    {
        appStatesParam.appOpStates = APP_PIB_ATTR_OUT_OF_RANGE; 
        return appStatesParam.appOpStates;
    }
    else
    {
        pibValue.pib_value_8bit = appnwkParam->csma.csmaBackoff;
        attributeStatus = PHY_PibSet(macMaxCSMABackoffs, &pibValue);
        if(attributeStatus != PHY_SUCCESS)
        {
            appPhyCmdProcessor_PhyStatusPrint(attributeStatus);
            appStatesParam.appOpStates = APP_PIB_ATTR_SET_FAILURE; 
            return appStatesParam.appOpStates;
        }
        attributeStatus = PHY_PibGet(macMaxCSMABackoffs,(uint8_t *)&pibValue);
        if(attributeStatus == PHY_SUCCESS)
        {
            appNwkParam.csma.csmaBackoff = pibValue.pib_value_8bit;
//    SYS_CONSOLE_PRINT("\r\n MIN BE : %d \r\n",appNwkParam.minBE);
        }  
    }

    appNwkParam.ackReq = appnwkParam->ackReq;
    
    appStatesParam.appOpStates = APP_PIB_ATTR_SET_SUCCESS;
    return appStatesParam.appOpStates;
}

void app_P2P_Phy_TestMode(APP_TEST_MODE_T testStates)
{
//    SYS_CONSOLE_MESSAGE("\n===============================================\n");
    appStatesParam.appOpModes = TEST_MODE;
    switch(testStates)
    {
        case PER_TEST_MODE:
        {
            app_P2P_Phy_TransmitPredefinedData(true);
            break;
        }
        
        case PERIOD_TEST_MODE:
        {     
            app_P2P_Phy_TransmitPredefinedData(true);           
            break;
        }
        
        case CONT_TEST_MODE:
        {
            app_P2P_Phy_TransmitPredefinedData(true);
            break;
        }
        case PROM_TEST_MODE:
        {
            PibValue_t pibValue;
            PHY_Retval_t retVal;
            PHY_TrxStatus_t rxStatus;
            bool mode = true;
            retVal = PHY_ConfigRxPromiscuousMode(true);
            pibValue.pib_value_bool = mode;
            retVal = PHY_PibSet(macPromiscuousMode, &pibValue);
            retVal = retVal;
            /*RX_AACK_ON Mode is enabled if Promiscuous Mode is not used,else RX is switched on in RX_ON Mode*/
            rxStatus = PHY_RxEnable(PHY_STATE_RX_ON); 
            appPhyCmdProcessor_PhyTrxStatusPrint(rxStatus);
            break;
        }
        case THROUGHPUT_TEST_MODE:
        {
            app_P2P_Phy_TransmitPredefinedData(true);
            break;
        }
        default:
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_MESSAGE("\r\nNo test mode selected\r\n");
#endif
            break;
        }
    }
}

void app_P2P_Phy_TransmitPredefinedData(bool isAckReq)
{
        
    static uint8_t seqNum = 0; 
    uint8_t txData[TX_BUFFER_SIZE];
    memset(txData, 0, 116);
    memset(txData, (int)'a', 116);
    if(isAckReq == true)
    {
        if(deviceTable[DEST_DEV_INDEX].valid == true)
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Unicast Data to first device in device table\n");
#endif            
            appNwkParam.unicastFlagPredefData = true;
            app_P2P_Phy_TransmitFrame(txData, MAX_PAYLOAD_SIZE, 1, seqNum++, true, true, true);
        }    
        else
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Broadcast Data\n");
#endif  
            appNwkParam.unicastFlagPredefData = false;
            app_P2P_Phy_TransmitFrame(txData, MAX_PAYLOAD_SIZE, 0xf, seqNum++, false, false, false);
        } 
    }
    else
    {
        if(deviceTable[DEST_DEV_INDEX].valid == true)
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Unicast Data to first device in device table\n");
#endif  
            appNwkParam.unicastFlagPredefData = true;
            app_P2P_Phy_TransmitFrame(txData, MAX_PAYLOAD_SIZE, 1, seqNum++, true, false, true);
        }    
        else
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Broadcast Data\n");
#endif  
            appNwkParam.unicastFlagPredefData = false;
            app_P2P_Phy_TransmitFrame(txData, MAX_PAYLOAD_SIZE, 0xf, seqNum++, false, false, false);
        } 
    }
}

void app_P2P_Phy_ParseUserdefinedData(uint8_t *userData, uint8_t userDataLen){
    
    
    uint8_t txBuffer[TX_BUFFER_SIZE], deviceIndex, txBufferLen=0;//use global buffer better to make that buffer as local
    static uint8_t seqNum = 0;   
    memset(txBuffer, 0, sizeof(txBuffer));   
    if(*(userData+3) == 58U)
    {
        for(uint8_t i = 4; i<userDataLen; i++)
        {
            txBuffer[i-4U] = *(userData+i);   
        }
        txBufferLen = userDataLen - 4U;
        if(((*userData == 102U) && (*(userData+1) == 102U)) || ((*userData == 70U) && (*(userData+1) == 70U)))
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Broadcast Data\n");
#endif  
            appNwkParam.unicastFlagUserDefData = false;
            app_P2P_Phy_TransmitFrame(txBuffer, txBufferLen, 0xfU, seqNum++, false, false, false);               
        }
        else
        {
            deviceIndex = (((*userData) - 48U)*10U) + ((*(userData+1)) - 48U);
            if(deviceIndex < NUM_OF_DEVICES)
            {
                if(deviceTable[deviceIndex].valid == true)
                {
#if defined(ENABLE_CONSOLE)
//                    SYS_CONSOLE_PRINT("\r Unicast Data to device %d in device table\n",deviceIndex);
#endif  
                    appNwkParam.unicastFlagUserDefData = true;
                    app_P2P_Phy_TransmitFrame(txBuffer, txBufferLen, deviceIndex, seqNum++, true, true, true);
                }
                else
                {
#if defined(ENABLE_CONSOLE)
//                    SYS_CONSOLE_PRINT("\r Broadcast Data\n");
#endif  
                    appNwkParam.unicastFlagUserDefData = false;
                    app_P2P_Phy_TransmitFrame(txBuffer, txBufferLen, 0xfU, seqNum++, false, false, false);
                }
            }
            else
            {
#if defined(ENABLE_CONSOLE)
//                SYS_CONSOLE_PRINT("\r Device Index Out of Range\n");
#endif  
                if(deviceTable[DEST_DEV_INDEX].valid == true)
                {
#if defined(ENABLE_CONSOLE)
//                    SYS_CONSOLE_PRINT("\r Unicast Data to first device in device table\n");
#endif  
                    appNwkParam.unicastFlagUserDefData = true;
                    app_P2P_Phy_TransmitFrame(txBuffer, txBufferLen, DEST_DEV_INDEX, seqNum++, true, true, true);
                }
                else
                {
#if defined(ENABLE_CONSOLE)
//                    SYS_CONSOLE_PRINT("\r Broadcast Data\n");
#endif
                    appNwkParam.unicastFlagUserDefData = false;
                    app_P2P_Phy_TransmitFrame(txBuffer, txBufferLen, 0xfU, seqNum++, false, false, false);
                } 
            }
        }
    }
    else
    {
        if(deviceTable[DEST_DEV_INDEX].valid == true)
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Unicast Data to first device in device table\n");
#endif           
            appNwkParam.unicastFlagUserDefData = true;
            app_P2P_Phy_TransmitFrame(userData, userDataLen, DEST_DEV_INDEX, seqNum++, true, true, true);
        }
        else
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r Broadcast Data\n");
#endif
            app_P2P_Phy_TransmitFrame(userData, userDataLen, 0xfU, seqNum++, false, false, false);
        }          
    }
    memset(txBuffer, 0, sizeof(txBuffer));  
}
/*
 * \brief Function to transmit frames as per 802.15.4 std.
 *
 * \param dst_addr_mode     destination address mode - can be 16 or 64 bit
 * \param dst_addr          destination address
 * \param src_addr_mode     source address mode - can be 16 or 64 bit
 * \param msdu_handle       msdu handle for the upper layers to track packets
 * \param payload           data payload pointer
 * \param payload_length    data length
 * \param ack_req           specifies ack requested for frame if set to 1
 * \param csma_mode         specifies the csma mode for transmission
 * \param frame_retry       specifies whether frame retry is required or not
 *
 * \return PHY_SUCCESS      if the PHY has accepted the data for frame
 * transmission
 *         PHY_BUSY         if the PHY is busy servicing the previous tx request
 */
void app_P2P_Phy_TransmitFrame(uint8_t *payload, uint8_t payloadLength, uint8_t devIndex, uint8_t msduHandle, bool unicast, bool ackReq, bool frameRetry)
{     
//    PHY_FrameInfo_t txFrameInfo;//naming convention shd be taken care
	uint8_t frameLength = 0;
	uint8_t *framePtr, *tempFramePtr;
	uint16_t tempValue = 0, frameControlField = 0, dstShortAddr = 0, srcShortAddr = 0;
    uint64_t dstLongAddr = 0, srcLongAddr = 0;
    static uint8_t storage_buffer[LARGE_BUFFER_SIZE];
//	txFrameInfo = (PHY_FrameInfo_t *)storage_buffer;
	/* Get length of current frame. */
	frameLength = (appNwkParam.frameOverHead + payloadLength); 
	/* Set payload pointer. */     
	framePtr = tempFramePtr = storage_buffer + LARGE_BUFFER_SIZE - payloadLength - FCS_LEN;
	/*Payload is stored to the end of the buffer avoiding payload copying by TAL.*/
	for (uint8_t i = 0; i < payloadLength; i++) 
    {
	    *tempFramePtr++ = *(payload + i);
	}
	/* Source address */
	if (appNwkParam.srcAddrMode == FCF_SHORT_ADDR)
    {
	    framePtr -= SHORT_ADDR_LEN;
        srcShortAddr = appNwkParam.srcAddress;
	    convert_16_bit_to_byte_array(srcShortAddr, framePtr);
	    frameControlField |= FCF_SET_SOURCE_ADDR_MODE(FCF_SHORT_ADDR);
	} 
    else 
    {
	   framePtr -= EXT_ADDR_LEN;
	   frameLength += (uint8_t)FCF_2_SOURCE_ADDR_OFFSET;
       srcLongAddr = appNwkParam.extendedSrcAddress;
	   convert_64_bit_to_byte_array(srcLongAddr, framePtr);
	   frameControlField |= FCF_SET_SOURCE_ADDR_MODE(FCF_LONG_ADDR);
	}
    /* Source PAN-Id */
	#if (DST_PAN_ID == SRC_PAN_ID)
		/* No source PAN-Id included, but FCF updated. */
		frameControlField |= FCF_PAN_ID_COMPRESSION;
	#else
		framePtr -= PAN_ID_LEN;
		tempValue = (SRC_PAN_ID);
		convert_16_bit_to_byte_array(tempValue, framePtr);
	#endif
	/* Destination address */
	if (appNwkParam.dstAddrMode == FCF_SHORT_ADDR) 
    {
		framePtr -= SHORT_ADDR_LEN;
        if(unicast == false)
        {
            dstShortAddr = appNwkParam.dstAddress = (uint16_t)BROADCAST;
        }
        else
        {
            dstShortAddr = appNwkParam.dstAddress = deviceTable[devIndex].shortAddr;    
        }    
		convert_16_bit_to_byte_array(dstShortAddr,framePtr);
		frameControlField |= FCF_SET_DEST_ADDR_MODE(FCF_SHORT_ADDR);
	}
    else 
    {
		framePtr -= EXT_ADDR_LEN;
        if(unicast == false)
        {
            dstLongAddr = appNwkParam.extendedDstAddress = (uint64_t)BROADCAST;
        }
        else
        {
            dstLongAddr = appNwkParam.extendedDstAddress = deviceTable[devIndex].ieeeAddr;    
        }  
		frameLength += (uint8_t)PL_POS_DST_ADDR_START;
		convert_64_bit_to_byte_array(dstLongAddr,framePtr);
		frameControlField |= FCF_SET_DEST_ADDR_MODE(FCF_LONG_ADDR);
	}
	/* Destination PAN-Id */
	tempValue = DST_PAN_ID;
	framePtr -= PAN_ID_LEN;
	convert_16_bit_to_byte_array(tempValue, framePtr);

	/* Set DSN. */
	framePtr--;
	*framePtr = msduHandle;

	/* Set the FCF. */
	frameControlField |= FCF_FRAMETYPE_DATA;
	if (ackReq) 
    {
        appNwkParam.ackReq = true;
	    frameControlField |= FCF_ACK_REQUEST;
	}
	framePtr -= (uint8_t)FCF_LEN;
	convert_16_bit_to_byte_array(frameControlField, framePtr);
//#if !defined(RF215V3)
	/* First element shall be length of PHY frame. */
	framePtr--;
	*framePtr = frameLength;
// #else
//     txFrameInfo.len_no_crc = (uint16_t)(frameLength-FCF_LEN);
// #endif
	/* Finished building of frame. */
	txFrameInfo.mpdu = framePtr;
	appNwkParam.txStatusFrameSent = PHY_TxFrame(&txFrameInfo, appNwkParam.csma.csmaMode, frameRetry);
    if(appNwkParam.txStatusFrameSent == PHY_SUCCESS)
    {
        appNwkParam.nPacketsSent += 1U;
        if((modeSwitchFlag.enterPerTestMode == true) && (appNwkParam.nPacketsSent == appNwkParam.nPerTestPackets))
        {
            modeSwitchFlag.perTestMode = true;
        }
#if defined(ENABLE_CONSOLE)
//        SYS_CONSOLE_PRINT("\r\nTX Done, PKT No. %d\r\n", msduHandle);
#endif
    }
    else
    {
#if defined(ENABLE_CONSOLE)
//        SYS_CONSOLE_PRINT("\r\nPHY Busy, PKT No. %d\r\n", msduHandle);
#endif
    } 
    app_P2P_Phy_appModePostDataTxSwitchHandler();
}

void app_P2P_Phy_setAddressModes(uint8_t srcAddressMode, uint8_t dstAddressMode)
{    
    if((srcAddressMode <= 3U) && (dstAddressMode <= 3U))
    {
        appNwkParam.srcAddrMode = srcAddressMode;
        appNwkParam.dstAddrMode = dstAddressMode;  
    }
    else
    {
#if defined(ENABLE_CONSOLE)
        SYS_CONSOLE_PRINT("\r\n Address Mode Out of Range\r\n");
#endif
    }
    
    if((srcAddressMode == (uint8_t)FCF_SHORT_ADDR) && (dstAddressMode == (uint8_t)FCF_SHORT_ADDR))
    {
        appNwkParam.frameOverHead = 11U;
    }
    else if((srcAddressMode == (uint8_t)FCF_LONG_ADDR) && (dstAddressMode == (uint8_t)FCF_LONG_ADDR))
    {
        appNwkParam.frameOverHead = 23U;
    }
    else
    {
        appNwkParam.frameOverHead = 18U;
    }
}

void app_P2P_Phy_setFrameType(uint8_t frameType)
{
    if(frameType <= 5U)
    {
        appNwkParam.frameType = frameType;  
    }
    else
    {
#if defined(ENABLE_CONSOLE)
        SYS_CONSOLE_PRINT("\r\n FrameType Out of Range\r\n");
#endif
    }
}


void PHY_TxDoneCallback(PHY_Retval_t status, PHY_FrameInfo_t *frame)
{
    
    appNwkParam.txDoneCbStatus = status;
//    appPhyCmdProcessor_PhyStatusPrint(appNwkParam.txDoneCbStatus);
    appNwkParam.nBytesSent += frame->mpdu[0];

//    appNwkParam.nBytesSent += frame->mpdu[0];
    if(appNwkParam.ackReq == true)
    {
        if((appNwkParam.txDoneCbStatus == PHY_SUCCESS) && ((appNwkParam.unicastFlagUserDefData == true) || (appNwkParam.unicastFlagPredefData == true)))
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r\nACK RCVD for PKT: %d\r\n", frame->mpdu[3]);
#endif            
            appNwkParam.nPacketsRcvdAck += 1U;
            deviceTable[SOURCE_DEV_INDEX].txPacketCnt += 1U;
        }
        else
        {
#if defined(ENABLE_CONSOLE)
//            SYS_CONSOLE_PRINT("\r\nNo ACK for PKT: %d\r\n", frame->mpdu[3]);
#endif  
        }
    }
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\nTXPKTCNT: ");
//    SYS_CONSOLE_PRINT("%8x\n",deviceTable[SOURCE_DEV_INDEX].txPacketCnt);
//    SYS_CONSOLE_MESSAGE("\r\n");
#endif   
    app_P2P_Phy_appModePostDataTxDoneCbSwitchHandler();
}

void PHY_RxFrameCallback(PHY_FrameInfo_t *rxFrame)
{
    APP_Msg_T *p_appMes;
    APP_Msg_T appMes;
    p_appMes = &appMes;
    uint8_t recBuffer[LARGE_BUFFER_SIZE], seqNumber=0;
    memset(recBuffer, 0, sizeof(recBuffer));
    uint8_t payloadLength = (uint8_t)rxFrame->mpdu[0];
    for(uint8_t i = 0; i<payloadLength; i++)
    {
        recBuffer[i] = rxFrame->mpdu[appNwkParam.frameOverHead-FCS_LEN+1U+i];
    }
    int8_t recRSSI =  (int8_t )(rxFrame->mpdu[payloadLength + LQI_LEN + ED_VAL_LEN]) + PHY_GetRSSIBaseVal();
    uint8_t LQI = rxFrame->mpdu[payloadLength + LQI_LEN];
    seqNumber = rxFrame->mpdu[3];
    seqNumber = seqNumber;
    // Free-up the buffer which was used for reception once the frame is extracted.
	bmm_buffer_free(rxFrame->buffer_header);
    payloadLength = payloadLength - appNwkParam.frameOverHead;
//#if defined(ENABLE_CONSOLE)
    SYS_CONSOLE_PRINT("\r\nRXPKT <pktno: %d>\n", seqNumber);
    SYS_CONSOLE_PRINT("\r\nLen %d\r\n",payloadLength);
    SYS_CONSOLE_PRINT("\r\n");
    for(uint8_t i = 0; i<payloadLength; i++)
    {
        SYS_CONSOLE_PRINT("%c",recBuffer[i]);
    }
    SYS_CONSOLE_MESSAGE("\n"); 
//#endif
    deviceTable[SOURCE_DEV_INDEX].rxPacketCnt  +=  1U;
    deviceTable[SOURCE_DEV_INDEX].lqi = LQI;
    deviceTable[SOURCE_DEV_INDEX].rssiVal = recRSSI;
        p_appMes->msgId = (uint8_t)APP_PACKET_DISP_EVENT;
        p_appMes->msgData[0] = payloadLength;
        for(int8_t i = 0; i<((int8_t)payloadLength); i++)
        {
            p_appMes->msgData[i+1] = recBuffer[i]; 
        }
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appMes, 0);     
        osalResult = osalResult;
#if defined(ENABLE_CONSOLE)
//    SYS_CONSOLE_PRINT("\r\nLQI:%i", LQI);    
//    SYS_CONSOLE_PRINT("\r\nRSSI:%i", recRSSI);
//    SYS_CONSOLE_PRINT("\r\nPKTCNT:");
//    SYS_CONSOLE_PRINT("%8x\n",deviceTable[SOURCE_DEV_INDEX].rxPacketCnt);
//    SYS_CONSOLE_MESSAGE("\r\n");
#endif
}

/** 
 * \brief The Receiver is switched on Using this function,
  * When PROMISCUOUS_MODE is enabled the receiver is put in RX_ON mode ,else it is switched on in RX_AACK_ON Mode
 */
void app_P2P_Phy_ConfigDataReception(void)
{
   /*Enable Promiscuous Mode pib attribute to put the transceiver in RX_ON mode.*/
   PHY_TrxStatus_t rxStatus;
   #ifdef PROMISCUOUS_MODE
       PibValue_t pibVal;
       PHY_Retval_t retVal;
#ifdef RF215V3
       if(appNwkParam.PromiscuousMode == true)
#endif
       {
       appNwkParam.PromiscuousMode = true;
       pibVal.pib_value_bool = true;
       retVal = PHY_ConfigRxPromiscuousMode(true);
       retVal = PHY_PibSet(macPromiscuousMode, &pibVal);
       retVal = retVal;
       }
   #endif
   /*RX_AACK_ON Mode is enabled if Promiscuous Mode is not used,else RX is switched on in RX_ON Mode*/
   rxStatus = PHY_RxEnable(PHY_STATE_RX_ON); 
   if(rxStatus != PHY_RX_ON)
   {
       return;
   }
   
}


/**
 *
 * \brief This function starts the ED scan on the current channel
 */
PHY_Retval_t app_P2P_Phy_StartEdScan(void)
{
    PHY_Retval_t status;
    appNwkParam.edScan.edscanDurationSYMBOLS = ED_SCAN_DURATION;
    status = PHY_EdStart(ED_SCAN_DURATION);
    appNwkParam.edScan.edStatus = status;
    return status;
}

void app_P2P_Phy_systimerCallbackTestMode(uintptr_t context)
{
    context = context;
    APP_Msg_T *p_appModes;
    APP_Msg_T appModes;
    p_appModes = &appModes;
    p_appModes->msgId = (uint8_t)APP_SYSTIMER_EXPIRY_PERIODIC_TEST_MODE;
    osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);   
    osalResult = osalResult;
}

void app_P2P_Phy_systimerCallbackDataMode(uintptr_t context)
{
    context = context;
    APP_Msg_T *p_appModes;
    APP_Msg_T appModes;
    p_appModes = &appModes;
    p_appModes->msgId = (uint8_t)APP_SYSTIMER_EXPIRY_DATA_ENTRY;
    osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    osalResult = osalResult;
}

void app_P2P_Phy_systimerCallbackThroughputTestMode(uintptr_t context)
{
    context = context;
    modeSwitchFlag.throughputTimerCallback = true;
}

void app_P2P_Phy_packetErrorRateCal(uint64_t nPacketsSent, uint64_t nBytesSent, uint64_t nPacketsRecAck)
{
    uint64_t nBytes=0;
    double perValIntm = 0.0;
    double per_val;
    SYS_CONSOLE_PRINT("\r\n PKTS SENT 0x%8x\r\n",nPacketsSent);
    nBytes = nBytesSent;
    SYS_CONSOLE_PRINT("\r\n Bytes 0x%8x\r\n",nBytes);
    SYS_CONSOLE_PRINT("\r\n PKTS WITH ACK 0x%8x\r\n",nPacketsRecAck);
    perValIntm = (((double)nPacketsSent - (double)nPacketsRecAck)/(double)(nPacketsSent));
    per_val = perValIntm * (double)100;
    SYS_CONSOLE_PRINT("\r\n PER Value %f percent\n",per_val);
    SYS_CONSOLE_MESSAGE("\r\n");
}

void app_P2P_Phy_appModePostDataTxSwitchHandler(void)
{
    APP_Msg_T *p_appModes;
    APP_Msg_T appModes;
    p_appModes = &appModes;
    if((modeSwitchFlag.enterDataMode == true) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
        if(payloadMaxLimitFlag == false)
        {
            p_appModes->msgId = (uint8_t)APP_RESUME_DATA_MODE;
            osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
        }
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == true) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
#ifdef ENABLE_DEVICE_DEEP_SLEEP
        deviceCanSleep = true;
#endif
        p_appModes->msgId = (uint8_t)APP_SYSTIMER_START_PERIODIC_TEST_MODE;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    }
    else
    {
        //Do nothing
    }
            osalResult = osalResult;
}
void app_P2P_Phy_appModePostDataTxDoneCbSwitchHandler(void)
{
    APP_Msg_T *p_appModes;
    APP_Msg_T appModes;
    p_appModes = &appModes;
    if((modeSwitchFlag.enterDataMode == true) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
        if(payloadMaxLimitFlag == true)
        {
            if(appNwkParam.txDoneCbStatus == PHY_SUCCESS)
            {
                p_appModes->msgId = (uint8_t)APP_FRAGMENT_DATA_MODE;
                osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
            }
        }
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == true) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
        p_appModes->msgId = (uint8_t)APP_CONTINUOUS_DATA_TEST_MODE;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == true) && (modeSwitchFlag.enterPerTestMode == false))
    {
        if(modeSwitchFlag.throughputTimerCallback == true)
        {
            PAL_TimerDelay(1500000);
            appPhyCmdProcessor_calculateDevicePerfParams();
        }
        else
        {
            p_appModes->msgId = (uint8_t)APP_THROUGHPUT_TEST_MODE;
            osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
        } 
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == true))
    {
        if(modeSwitchFlag.perTestMode == true)
        {
            PAL_TimerDelay(1500000);
            appPhyCmdProcessor_calculateDevicePerfParams();
        }
        else
        {
            p_appModes->msgId = (uint8_t)APP_PER_TEST_MODE;
            osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
        }
    }
    else
    {
        //do nothing
    }
            osalResult = osalResult;
}
void app_P2P_Phy_appModeSwitchHandler(void)
{
    APP_Msg_T *p_appModes;
    APP_Msg_T appModes;
    p_appModes = &appModes;
    if((modeSwitchFlag.enterDataMode == true) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
        p_appModes->msgId = (uint8_t)APP_CMD_TASK_SUSPEND;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == true) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
        p_appModes->msgId = (uint8_t)APP_CONTINUOUS_DATA_TEST_MODE;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == true) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == false))
    {
        p_appModes->msgId = (uint8_t)APP_SYSTIMER_START_PERIODIC_TEST_MODE;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == true) && (modeSwitchFlag.enterPerTestMode == false))
    {
        p_appModes->msgId = (uint8_t)APP_THROUGHPUT_TEST_MODE;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0); 
    }
    else if((modeSwitchFlag.enterDataMode == false) && (modeSwitchFlag.enterContTestMode == false) && (modeSwitchFlag.enterPeriodicTestMode == false) && (modeSwitchFlag.enterThroughputTestMode == false) && (modeSwitchFlag.enterPerTestMode == true))
    {
        p_appModes->msgId = (uint8_t)APP_PER_TEST_MODE;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, p_appModes, 0);
    }
    else
    {
        //handle error
    }
            osalResult = osalResult;
}

void app_P2P_Phy_stopActiveModes(void)
{
    SYS_TIME_RESULT timerDestroy;
    timerDestroy = SYS_TIME_TimerDestroy(sysTimerFlag.sysTimerPeriodicTestModeHandle);
    timerDestroy = SYS_TIME_TimerDestroy(sysTimerFlag.sysTimerDataModeHandle);
    timerDestroy = SYS_TIME_TimerDestroy(sysTimerFlag.sysTimerThroughputHandle);
    appPhyCmdProcessor_SetModeFlags(false,false,false,false,false,false,false);
    PAL_TimerDelay(1700000);
    appPhyCmdProcessor_calculateDevicePerfParams();
    timerDestroy = timerDestroy;
}

APP_NWK_PARAM *app_P2P_Phy_AssignNWKParams(void)
{
        static APP_NWK_PARAM appnwkparam;
        APP_NWK_PARAM *pAppNwkParam;
        pAppNwkParam = &appnwkparam;
        appnwkparam.srcPanId = (uint16_t)SRC_PAN_ID;
#if defined(RF215V3)
        if(trx_id == RF24)
        {
            appnwkparam.channel = CHANNEL_TRANSMIT_RECEIVE_2_4_GHZ;
        }
        else
        {
            appnwkparam.channel = CHANNEL_TRANSMIT_RECEIVE_SUB_GHZ;
        }
        if(trx_id == RF24)
        {
            appnwkparam.channelPage = CHANNEL_PAGE_TRANSMIT_RECEIVE_2_4_GHZ;
        }
        else
        {
            appnwkparam.channelPage = CHANNEL_PAGE_TRANSMIT_RECEIVE_SUB_GHZ;
        }
#else
        appnwkparam.channel = CHANNEL_TRANSMIT_RECEIVE;
        appnwkparam.channelPage = CHANNEL_PAGE_TRANSMIT_RECEIVE;
#endif
        appnwkparam.cca.ccaMode = CCA_MODE;
        appnwkparam.txPowerDBm = TRANSMIT_POWER;
        appnwkparam.srcAddress = (uint16_t)SRC_ADDR;
        appnwkparam.ieeeAddress = (uint64_t)IEEE_ADDR;
        appnwkparam.ackReq = ACK_REQ;
        appnwkparam.frameRetry = FRAME_RETRY;
        appnwkparam.csma.csmaMode = CSMA_MODE;
        appnwkparam.dstAddress = (uint16_t)DST_ADDR;
        appnwkparam.csma.csmaBackoff = CSMA_BACKOFF;
        appnwkparam.edScan.edscanDurationSYMBOLS = ED_SCAN_DURATION;
        appnwkparam.maxBE = MAXBE;
        appnwkparam.minBE = MINBE;
        appnwkparam.PromiscuousMode = false;
        appNwkParam.extendedDstAddress = appnwkparam.dstIeeeAddress = (uint64_t)DST_IEEE_ADDR;
        return pAppNwkParam;
}


/* ==========================================================================
 * ADDED: ED channel sweep (channels 11-26)
 *
 * Original Microchip example: "phyEdScan" starts ONE scan on the CURRENT
 * channel, and PHY_EdEndCallback() is an empty weak stub, so no reading is
 * ever printed.  The code below
 *   1. defines PHY_EdEndCallback() so a reading is printed,
 *   2. adds a sweep that visits channels 11..26 repeatedly.
 *
 * Output lines (one per reading), easy to parse from Python:
 *   SWEEP_START,<duration>,<rounds>,<rssi_base_dBm>,<thr>,<reps>
 *   SEL,<round>,<single>,<avg>,<busy>   (on-board selection, from round 5)
 *   ED,<ms>,<round>,<channel>,<level>
 *   SWEEP_END
 * A plain "phyEdScan,<n>" now prints:  ED_SINGLE,<channel>,<level>
 * Power estimate (per Microchip docs): dBm = rssi_base + level
 * ========================================================================== */
#define ED_SWEEP_FIRST_CH   11U
#define ED_SWEEP_LAST_CH    26U
#define ED_NUM_CH           16U
#define ED_HIST             5U      /* sweeps kept per channel for on-board selection */

typedef struct
{
    volatile bool active;
    uint8_t  channel;
    uint8_t  duration;
    uint8_t  thr;         /* busy threshold (ED level) */
    uint8_t  reps;        /* scans per channel per round (last one is stored) */
    uint8_t  repIdx;
    uint32_t round;       /* 1-based round counter */
    uint32_t rounds;      /* 0 = run until sweepStop */
    volatile uint8_t level;
} ED_SWEEP_T;

static ED_SWEEP_T edSweep;
static uint8_t edHist[ED_NUM_CH][ED_HIST];

/* ADAPTIVE_SELECTOR_BEGIN */
static uint32_t ewmaX4[ED_NUM_CH];
static bool ewmaValid[ED_NUM_CH];
static uint8_t adaptiveChannel = ED_SWEEP_FIRST_CH;
static uint32_t adaptiveLastSwitchRound;
static bool adaptiveInitialized;
/* ADAPTIVE_SELECTOR_END */   /* ring buffer, fixed memory, no malloc */

static bool app_P2P_Phy_EdSweepScanCurrent(void)
{
    PibValue_t pibValue;
    pibValue.pib_value_8bit = edSweep.channel;
    if (PHY_PibSet(phyCurrentChannel, &pibValue) != PHY_SUCCESS)
    {
        return false;
    }
    appNwkParam.channel = edSweep.channel;
    return (PHY_EdStart(edSweep.duration) == PHY_SUCCESS);
}

bool app_P2P_Phy_EdSweepStart(uint8_t scanDuration, uint32_t rounds, uint8_t busyThr, uint8_t reps)
{
    if (PHY_Init() != PHY_SUCCESS)
    {
        return false;
    }
    (void)memset(edHist, 0, sizeof(edHist));
(void)memset(ewmaX4, 0, sizeof(ewmaX4));
(void)memset(ewmaValid, 0, sizeof(ewmaValid));
adaptiveChannel = ED_SWEEP_FIRST_CH;
adaptiveLastSwitchRound = 0U;
adaptiveInitialized = false;
    edSweep.duration = scanDuration;
    edSweep.rounds   = rounds;
    edSweep.thr      = busyThr;
    edSweep.reps     = reps;
    edSweep.repIdx   = 0U;
    edSweep.round    = 1U;
    edSweep.channel  = ED_SWEEP_FIRST_CH;
    edSweep.active   = true;
    SYS_CONSOLE_PRINT("SWEEP_START,%u,%u,%d,%u,%u\r\n", (unsigned)scanDuration,
                      (unsigned)rounds, (int)PHY_GetRSSIBaseVal(),
                      (unsigned)busyThr, (unsigned)reps);
    if (!app_P2P_Phy_EdSweepScanCurrent())
    {
        edSweep.active = false;
        SYS_CONSOLE_PRINT("SWEEP_ERROR,could not start scan\r\n");
        return false;
    }
    return true;
}

void app_P2P_Phy_EdSweepStop(void)
{
    if (edSweep.active)
    {
        edSweep.active = false;
        SYS_CONSOLE_PRINT("SWEEP_END\r\n");
    }
}

/* On-board channel selection over the last ED_HIST sweeps (integer maths only).
 * Ties go to the lowest channel number.
 *   single : lowest latest reading
 *   avg    : lowest sum over the window
 *   busy   : fewest readings above threshold, then lowest sum
 * Output: SEL,<round>,<single>,<avg>,<busy>   */
static void app_P2P_Phy_EdSelect(void)
{
    uint8_t  slot = (uint8_t)((edSweep.round - 1U) % ED_HIST);
    uint8_t  bestS = 0U, bestA = 0U, bestB = 0U;
    uint8_t  latestS = 0U, busyB = 0U;
    uint16_t sumA = 0U, sumB = 0U;
    uint8_t  i, k;

    for (i = 0U; i < ED_NUM_CH; i++)
    {
        uint16_t sum = 0U;
        uint8_t  busy = 0U;
        uint8_t  latest = edHist[i][slot];
        for (k = 0U; k < ED_HIST; k++)
        {
            uint8_t v = edHist[i][k];
            sum = (uint16_t)(sum + v);
            if (v > edSweep.thr)
            {
                busy++;
            }
        }
        if ((i == 0U) || (latest < latestS))
        {
            bestS = i; latestS = latest;
        }
        if ((i == 0U) || (sum < sumA))
        {
            bestA = i; sumA = sum;
        }
        if ((i == 0U) || (busy < busyB) || ((busy == busyB) && (sum < sumB)))
        {
            bestB = i; busyB = busy; sumB = sum;
        }
    }
    SYS_CONSOLE_PRINT("SEL,%u,%u,%u,%u\r\n", (unsigned)edSweep.round,
                      (unsigned)(bestS + ED_SWEEP_FIRST_CH),
                      (unsigned)(bestA + ED_SWEEP_FIRST_CH),
                      (unsigned)(bestB + ED_SWEEP_FIRST_CH));

    /* ADAPTIVE_SELECTOR_BEGIN */
    {
        uint8_t i;
        uint8_t candidateIdx = 0U;
        uint8_t currentIdx;
        uint32_t candidateScore = 0xFFFFFFFFUL;
        uint32_t currentScore;
        bool switched = false;

        /* Find the channel with the lowest EWMA energy. */
        for (i = 0U; i < ED_NUM_CH; i++)
        {
            if (ewmaValid[i] && (ewmaX4[i] < candidateScore))
            {
                candidateScore = ewmaX4[i];
                candidateIdx = i;
            }
        }

        if (candidateScore != 0xFFFFFFFFUL)
        {
            if (!adaptiveInitialized)
            {
                adaptiveChannel = (uint8_t)(ED_SWEEP_FIRST_CH + candidateIdx);
                adaptiveLastSwitchRound = edSweep.round;
                adaptiveInitialized = true;
            }
            else
            {
                currentIdx = (uint8_t)(adaptiveChannel - ED_SWEEP_FIRST_CH);
                currentScore = ewmaX4[currentIdx];

                /* Switch only for >=8-level improvement and after 3 rounds. */
                if ((candidateIdx != currentIdx) &&
                    (currentScore >= (candidateScore + 32U)) &&
                    ((edSweep.round - adaptiveLastSwitchRound) >= 3U))
                {
                    adaptiveChannel = (uint8_t)(ED_SWEEP_FIRST_CH + candidateIdx);
                    adaptiveLastSwitchRound = edSweep.round;
                    switched = true;
                }
            }

            currentIdx = (uint8_t)(adaptiveChannel - ED_SWEEP_FIRST_CH);
            currentScore = ewmaX4[currentIdx];

            SYS_CONSOLE_PRINT("ADAPT,%u,%u,%u,%lu,%lu,%u\r\n",
                (unsigned)edSweep.round,
                (unsigned)(ED_SWEEP_FIRST_CH + candidateIdx),
                (unsigned)adaptiveChannel,
                (unsigned long)candidateScore,
                (unsigned long)currentScore,
                (unsigned)switched);
        }
    }
    /* ADAPTIVE_SELECTOR_END */}

/* Runs in the application task (not in the PHY callback). */
static void app_P2P_Phy_EdSweepStep(void)
{
    if (!edSweep.active)
    {
        return;
    }
    SYS_CONSOLE_PRINT("ED,%u,%u,%u,%u\r\n",
                      (unsigned)SYS_TIME_CountToMS(SYS_TIME_CounterGet()),
                      (unsigned)edSweep.round,
                      (unsigned)edSweep.channel,
                      (unsigned)edSweep.level);

    if ((uint8_t)(edSweep.repIdx + 1U) < edSweep.reps)
    {
        edSweep.repIdx++;          /* settle-time test: scan the same channel again */
    }
    else
    {
        edSweep.repIdx = 0U;
        edHist[edSweep.channel - ED_SWEEP_FIRST_CH][(edSweep.round - 1U) % ED_HIST] = edSweep.level;

/* Update EWMA: alpha = 0.25; scores are stored multiplied by 4. */
{
    uint8_t idx = (uint8_t)(edSweep.channel - ED_SWEEP_FIRST_CH);
    uint32_t sampleX4 = (uint32_t)edSweep.level * 4U;

    if (!ewmaValid[idx])
    {
        ewmaX4[idx] = sampleX4;
        ewmaValid[idx] = true;
    }
    else
    {
        ewmaX4[idx] = (3U * ewmaX4[idx] + sampleX4) / 4U;
    }
}

        if (edSweep.channel >= ED_SWEEP_LAST_CH)
        {
            if (edSweep.round >= ED_HIST)
            {
                app_P2P_Phy_EdSelect();
            }
            edSweep.channel = ED_SWEEP_FIRST_CH;
            if ((edSweep.rounds != 0U) && (edSweep.round >= edSweep.rounds))
            {
                app_P2P_Phy_EdSweepStop();
                return;
            }
            edSweep.round++;
        }
        else
        {
            edSweep.channel++;
        }
    }

    if (!app_P2P_Phy_EdSweepScanCurrent())
    {
        edSweep.active = false;
        SYS_CONSOLE_PRINT("SWEEP_ERROR,scan start failed on channel %u\r\n",
                          (unsigned)edSweep.channel);
    }
}

/* Strong definition: overrides the empty weak stub in phy_ed_end_cb.c */
void PHY_EdEndCallback(uint8_t energyLevel)
{
    if (edSweep.active)
    {
        APP_Msg_T msg;
        edSweep.level = energyLevel;
        msg.msgId = (uint8_t)APP_ED_SWEEP_STEP;
        osalResult = OSAL_QUEUE_Send(&appData.appQueue, &msg, 0);
        osalResult = osalResult;
    }
    else
    {
        SYS_CONSOLE_PRINT("ED_SINGLE,%u,%u\r\n", (unsigned)appNwkParam.channel,
                          (unsigned)energyLevel);
    }
}

/* ======================= ADDED: dwell (fast energy sampling on ONE channel) =======================
   PHY_EdSample() measures one channel for 8 symbols (128 us), so a tight loop sees Wi-Fi bursts
   (packet scale) that the 30 ms+ PHY_EdStart() scan averages away. All statistics are integer maths
   computed on the board; only a short summary is sent over UART.
   Output lines:
     DWELL,ch,n,elapsed_us,thr,busy_cnt,busy_runs,max_busy_run,max_idle_run,lvl_mean,lvl_max
     DWB,b0..b9   histogram of busy-run lengths  (bin k = runs of 2^k .. 2^(k+1)-1 samples)
     DWI,b0..b9   histogram of idle-run lengths
     DWR,ch,idx,v,v,...   (optional) raw levels of the first 512 samples
     DWELL_END
*/
#define DWELL_RAW_MAX   512U
#define DWELL_BINS      10U
#define DWELL_RAW_LINE  32U

static uint8_t dwellRaw[DWELL_RAW_MAX];

static void app_P2P_Phy_DwellBin(uint32_t run, uint32_t *bins)
{
    uint8_t k = 0U;
    while ((run > 1U) && (k < (DWELL_BINS - 1U)))
    {
        run >>= 1;
        k++;
    }
    bins[k]++;
}


static void app_P2P_Phy_DwellPrintBins(const char *tag, const uint32_t *bins)
{
    for (uint32_t i = 0; i < DWELL_BINS; i++)
    {
        SYS_CONSOLE_PRINT("%s,%lu\r\n", tag, (unsigned long)bins[i]);
        (void)SYS_CONSOLE_Flush(SYS_CONSOLE_INDEX_0);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}


bool app_P2P_Phy_Dwell(uint8_t channel, uint32_t samples, uint8_t thr, bool raw)
{
    PibValue_t pibValue;
    uint32_t busyBins[DWELL_BINS] = {0U};
    uint32_t idleBins[DWELL_BINS] = {0U};
    uint32_t i, run = 0U, busyCnt = 0U, busyRuns = 0U, maxBusy = 0U, maxIdle = 0U, sumLvl = 0U;
    uint32_t t0, t1, elapsedUs;
    uint8_t  lvl, maxLvl = 0U;
    bool     busy, prevBusy = false;

    app_P2P_Phy_EdSweepStop();               /* a running sweep would fight for the radio */
    if (PHY_Init() != PHY_SUCCESS)
    {
        SYS_CONSOLE_PRINT("DWELL_ERROR,PHY_Init failed\r\n");
        return false;
    }
    pibValue.pib_value_8bit = channel;
    if (PHY_PibSet(phyCurrentChannel, &pibValue) != PHY_SUCCESS)
    {
        SYS_CONSOLE_PRINT("DWELL_ERROR,cannot set channel %u\r\n", (unsigned)channel);
        return false;
    }

    t0 = SYS_TIME_CounterGet();
    for (i = 0U; i < samples; i++)
    {
        lvl = PHY_EdSample();
        if (raw && (i < DWELL_RAW_MAX))
        {
            dwellRaw[i] = lvl;
        }
        sumLvl += lvl;
        if (lvl > maxLvl) { maxLvl = lvl; }
        busy = (lvl > thr);
        if (busy) { busyCnt++; }
        if (i == 0U)
        {
            prevBusy = busy;
            run = 1U;
        }
        else if (busy == prevBusy)
        {
            run++;
        }
        else
        {
            if (prevBusy)
            {
                app_P2P_Phy_DwellBin(run, busyBins);
                busyRuns++;
                if (run > maxBusy) { maxBusy = run; }
            }
            else
            {
                app_P2P_Phy_DwellBin(run, idleBins);
                if (run > maxIdle) { maxIdle = run; }
            }
            prevBusy = busy;
            run = 1U;
        }
    }
    t1 = SYS_TIME_CounterGet();
    if (prevBusy)                            /* close the last run */
    {
        app_P2P_Phy_DwellBin(run, busyBins);
        busyRuns++;
        if (run > maxBusy) { maxBusy = run; }
    }
    else
    {
        app_P2P_Phy_DwellBin(run, idleBins);
        if (run > maxIdle) { maxIdle = run; }
    }
    elapsedUs = (uint32_t)(((uint64_t)(t1 - t0) * 1000000ULL) / (uint64_t)SYS_TIME_FrequencyGet());

    SYS_CONSOLE_PRINT("DWELL,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\r\n",
                  (unsigned)channel, (unsigned)samples,
                  (unsigned)elapsedUs, (unsigned)thr, (unsigned)busyCnt,
                  (unsigned)busyRuns, (unsigned)maxBusy, (unsigned)maxIdle,
                  (unsigned)(sumLvl / samples), (unsigned)maxLvl);

    vTaskDelay(pdMS_TO_TICKS(20));
    (void)SYS_CONSOLE_Flush(SYS_CONSOLE_INDEX_0);

    app_P2P_Phy_DwellPrintBins("DWB", busyBins);
    app_P2P_Phy_DwellPrintBins("DWI", idleBins);
    if (raw)
    {
        uint32_t n = (samples < DWELL_RAW_MAX) ? samples : DWELL_RAW_MAX;
        uint32_t j, k;

        for (j = 0; j < n; j += DWELL_RAW_LINE)
        {
            SYS_CONSOLE_PRINT("DWR,%u", (unsigned)j);

            for (k = j; k < n && k < j + DWELL_RAW_LINE; k++)
            {
                SYS_CONSOLE_PRINT(",%u", (unsigned)dwellRaw[k]);
            }

            SYS_CONSOLE_PRINT("\r\n");
            (void)SYS_CONSOLE_Flush(SYS_CONSOLE_INDEX_0);
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    SYS_CONSOLE_PRINT("DWELL_END\r\n");
    return true;
}