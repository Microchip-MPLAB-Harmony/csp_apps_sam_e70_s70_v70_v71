/*******************************************************************************
  Main Source File

  Company:
    Microchip Technology Inc.

  File Name:
    main.c

  Summary:
    This file contains the "main" function for a project.

  Description:
    This file contains the "main" function for a project.  The
    "main" function calls the "SYS_Initialize" function to initialize the state
    machines of all modules in the system
 *******************************************************************************/

//DOM-IGNORE-BEGIN
/*******************************************************************************
* Copyright (C) 2018 Microchip Technology Inc. and its subsidiaries.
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
//DOM-IGNORE-END

// *****************************************************************************
// *****************************************************************************
// Section: Included Files
// *****************************************************************************
// *****************************************************************************

#include <stddef.h>                     // Defines NULL
#include <stdbool.h>                    // Defines true
#include <stdlib.h>                     // Defines EXIT_FAILURE
#include <string.h>                     // Defines memset, memcmp
#include "definitions.h"                // SYS function prototypes

// Conditional compilation based on device type
// SAM V71 uses S25FL flash, SAM E70 uses SST26 flash
#if defined(__SAMV71Q21B__) || defined(__SAMV71Q21A__) || defined(__SAMV71Q20B__) || defined(__SAMV71Q19B__)
    #define USE_S25FL_FLASH
#else
    #define USE_SST26_FLASH
#endif

#ifdef USE_S25FL_FLASH
// *****************************************************************************
// S25FL Implementation (for SAM V71)
// *****************************************************************************

// *****************************************************************************
// *****************************************************************************
// Section: Application Definitions and Types (from app_s25fl.h)
// *****************************************************************************
// *****************************************************************************

#define PAGE_SIZE                  (256U)
#define SECTOR_SIZE                (4096U)

/* Erase, Write and Read 80KBytes of memory */
#define SECTORS_TO_EWR             (20U)

#define BUFFER_SIZE                (SECTOR_SIZE * SECTORS_TO_EWR)

#define MEM_START_ADDRESS          (0x0U)

#define S25FL116K_JEDEC_ID         (0x00154001UL)

#define S25FL_STATUS_2_QUAD_ENABLE_BIT   (1 << 9)

#define LED_ON                     LED0_Clear
#define LED_OFF                    LED0_Set
#define LED_TOGGLE                 LED0_Toggle

typedef enum
{
    APP_STATE_INIT = 0,
    APP_STATE_RESET_FLASH,
    APP_STATE_ENABLE_QUAD_IO,
    APP_STATE_READ_JEDEC_ID,
    APP_STATE_ERASE_FLASH,
    APP_STATE_ERASE_WAIT,
    APP_STATE_WRITE_MEMORY,
    APP_STATE_WRITE_WAIT,
    APP_STATE_FAST_READ_MEMORY,
    APP_STATE_VERIFY_FAST_READ_DATA,
    APP_STATE_FAST_READ_QUAD_IO_MEMORY,
    APP_STATE_VERIFY_FAST_READ_QUAD_IO_DATA,
    APP_STATE_SUCCESS,
    APP_STATE_ERROR
} APP_STATES;

typedef struct
{
    APP_STATES state;
    volatile bool xfer_done;
    uint32_t jedec_id;
    uint8_t readBuffer[BUFFER_SIZE];
    uint8_t writeBuffer[BUFFER_SIZE];
} APP_DATA;

typedef enum
{
    S25FL_CMD_FLASH_RESET_ENABLE = 0x66,
    S25FL_CMD_FLASH_RESET        = 0x99,
    S25FL_CMD_RESET_QUAD_IO      = 0xFF,
    S25FL_CMD_JEDEC_ID_READ      = 0x9F,
    S25FL_CMD_FAST_READ          = 0x0B,
    S25FL_CMD_FAST_READ_QUAD_IO  = 0xEB,
    S25FL_CMD_WRITE_ENABLE       = 0x06,
    S25FL_CMD_PAGE_PROGRAM       = 0x02,
    S25FL_CMD_READ_STATUS_1_REG  = 0x05,
    S25FL_CMD_READ_STATUS_2_REG  = 0x35,
    S25FL_CMD_READ_STATUS_3_REG  = 0x33,
    S25FL_CMD_WRITE_STATUS_REG   = 0x01,
    S25FL_CMD_SECTOR_ERASE       = 0x20,
    S25FL_CMD_BULK_ERASE_64K     = 0xD8,
    S25FL_CMD_CHIP_ERASE         = 0xC7,
    S25FL_CMD_UNPROTECT_GLOBAL   = 0x98
} S25FL_CMD;

typedef enum
{
    APP_TRANSFER_BUSY,
    APP_TRANSFER_COMPLETED,
    APP_TRANSFER_ERROR_UNKNOWN,
    APP_TRANSFER_IDLE
} APP_TRANSFER_STATUS;

static APP_DATA appData;
static uint32_t write_index = 0;
static uint32_t sector_index = 0;
static qspi_command_xfer_t qspi_command_xfer = { 0 };
static qspi_register_xfer_t qspi_register_xfer = { 0 };
static qspi_memory_xfer_t qspi_memory_xfer = { 0 };

// *****************************************************************************
// S25FL Local Functions
// *****************************************************************************

static APP_TRANSFER_STATUS APP_ResetFlash(void)
{
    memset((void *)&qspi_command_xfer, 0, sizeof(qspi_command_xfer_t));
    qspi_command_xfer.instruction = S25FL_CMD_FLASH_RESET_ENABLE;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;

    qspi_command_xfer.instruction = S25FL_CMD_FLASH_RESET;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;

    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_WriteEnable(void)
{
    memset((void *)&qspi_command_xfer, 0, sizeof(qspi_command_xfer_t));
    qspi_command_xfer.instruction = S25FL_CMD_WRITE_ENABLE;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadJedecId(uint32_t *jedec_id)
{
    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = S25FL_CMD_JEDEC_ID_READ;
    qspi_register_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_RegisterRead(&qspi_register_xfer, jedec_id, 3) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_WriteStatus(uint32_t *status)
{
    if (APP_TRANSFER_COMPLETED != APP_WriteEnable())
        return APP_TRANSFER_ERROR_UNKNOWN;

    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = S25FL_CMD_WRITE_STATUS_REG;
    qspi_register_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_RegisterWrite(&qspi_register_xfer, (uint32_t *)status, 3) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadStatus1(uint32_t *rx_data, uint32_t rx_data_length)
{
    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = S25FL_CMD_READ_STATUS_1_REG;
    qspi_register_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_RegisterRead(&qspi_register_xfer, rx_data, rx_data_length) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadStatus2(uint32_t *rx_data, uint32_t rx_data_length)
{
    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = S25FL_CMD_READ_STATUS_2_REG;
    qspi_register_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_RegisterRead(&qspi_register_xfer, rx_data, rx_data_length) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadStatus3(uint32_t *rx_data, uint32_t rx_data_length)
{
    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = S25FL_CMD_READ_STATUS_3_REG;
    qspi_register_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_RegisterRead(&qspi_register_xfer, rx_data, rx_data_length) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadAllStatus(uint32_t *reg_status_all)
{
    uint8_t reg_status_1 = 0;
    uint8_t reg_status_2 = 0;
    uint8_t reg_status_3 = 0;

    if (APP_ReadStatus1((uint32_t *)&reg_status_1, 1) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;
    if (APP_ReadStatus2((uint32_t *)&reg_status_2, 1) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;
    if (APP_ReadStatus3((uint32_t *)&reg_status_3, 1) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;

    *reg_status_all = (reg_status_1 | (reg_status_2 << 8) | (reg_status_3 << 16));
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_TransferStatusCheck(void)
{
    uint8_t reg_status = 0;
    if (APP_ReadStatus1((uint32_t *)&reg_status, 1) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;
    if(reg_status & (1<<0))
        return APP_TRANSFER_BUSY;
    else
        return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_EnableQuadIO(void)
{
    uint32_t reg_status_all = 0;
    if (APP_ReadAllStatus((uint32_t *)&reg_status_all) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;

    reg_status_all |= S25FL_STATUS_2_QUAD_ENABLE_BIT;
    if (APP_WriteStatus(&reg_status_all) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;

    while(APP_TransferStatusCheck() == APP_TRANSFER_BUSY);
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_MemoryRead(uint32_t *rx_data, uint32_t rx_data_length, uint32_t address)
{
    memset((void *)&qspi_memory_xfer, 0, sizeof(qspi_memory_xfer_t));
    qspi_memory_xfer.instruction = S25FL_CMD_FAST_READ;
    qspi_memory_xfer.width = SINGLE_BIT_SPI;
    qspi_memory_xfer.dummy_cycles = 8;
    if (QSPI_MemoryRead(&qspi_memory_xfer, rx_data, rx_data_length, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_MemoryReadQuadIO(uint32_t *rx_data, uint32_t rx_data_length, uint32_t address)
{
    memset((void *)&qspi_memory_xfer, 0, sizeof(qspi_memory_xfer_t));
    qspi_memory_xfer.instruction = S25FL_CMD_FAST_READ_QUAD_IO;
    qspi_memory_xfer.width = QUAD_IO;
    qspi_memory_xfer.dummy_cycles = 5;
    qspi_memory_xfer.option_en = true;
    qspi_memory_xfer.option_len = OPTL_4_BIT;
    if (QSPI_MemoryRead(&qspi_memory_xfer, rx_data, rx_data_length, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_MemoryWrite(uint32_t *tx_data, uint32_t tx_data_length, uint32_t address)
{
    if (APP_TRANSFER_COMPLETED != APP_WriteEnable())
        return APP_TRANSFER_ERROR_UNKNOWN;

    memset((void *)&qspi_memory_xfer, 0, sizeof(qspi_memory_xfer_t));
    qspi_memory_xfer.instruction = S25FL_CMD_PAGE_PROGRAM;
    qspi_memory_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_MemoryWrite(&qspi_memory_xfer, tx_data, tx_data_length, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_Erase(uint8_t instruction, uint32_t address)
{
    if (APP_WriteEnable() != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;

    qspi_command_xfer.instruction = instruction;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    qspi_command_xfer.addr_en = 1;
    if (QSPI_CommandWrite(&qspi_command_xfer, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_SectorErase(uint32_t address)
{
    return (APP_Erase(S25FL_CMD_SECTOR_ERASE, address));
}

static void APP_Initialize(void)
{
    uint32_t i = 0;
    appData.state = APP_STATE_INIT;
    for (i = 0; i < BUFFER_SIZE; i++)
        appData.writeBuffer[i] = i;
    SYSTICK_TimerStart();
}

static void APP_Tasks(void)
{
    switch (appData.state)
    {
        case APP_STATE_INIT:
            appData.state = APP_STATE_RESET_FLASH;
            break;

        case APP_STATE_RESET_FLASH:
            if (APP_ResetFlash() != APP_TRANSFER_COMPLETED)
                appData.state = APP_STATE_ERROR;
            else
                appData.state = APP_STATE_READ_JEDEC_ID;
            break;

        case APP_STATE_READ_JEDEC_ID:
            if (APP_ReadJedecId(&appData.jedec_id) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            if (appData.jedec_id != S25FL116K_JEDEC_ID)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_ERASE_FLASH;
            break;

        case APP_STATE_ERASE_FLASH:
            if (APP_SectorErase((MEM_START_ADDRESS + sector_index)) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_ERASE_WAIT;
            break;

        case APP_STATE_ERASE_WAIT:
            if (APP_TransferStatusCheck() == APP_TRANSFER_COMPLETED)
            {
                sector_index += SECTOR_SIZE;
                if (sector_index < BUFFER_SIZE)
                    appData.state = APP_STATE_ERASE_FLASH;
                else
                    appData.state = APP_STATE_WRITE_MEMORY;
            }
            break;

        case APP_STATE_WRITE_MEMORY:
            if (APP_MemoryWrite((uint32_t *)&appData.writeBuffer[write_index], PAGE_SIZE, (MEM_START_ADDRESS + write_index)) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_WRITE_WAIT;
            break;

        case APP_STATE_WRITE_WAIT:
            if (APP_TransferStatusCheck() == APP_TRANSFER_COMPLETED)
            {
                write_index += PAGE_SIZE;
                if (write_index < BUFFER_SIZE)
                    appData.state = APP_STATE_WRITE_MEMORY;
                else
                    appData.state = APP_STATE_FAST_READ_MEMORY;
            }
            break;

        case APP_STATE_FAST_READ_MEMORY:
            if (APP_MemoryRead((uint32_t *)&appData.readBuffer[0], BUFFER_SIZE, MEM_START_ADDRESS) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_VERIFY_FAST_READ_DATA;
            break;

        case APP_STATE_VERIFY_FAST_READ_DATA:
            if (!memcmp(appData.writeBuffer, appData.readBuffer, BUFFER_SIZE))
                appData.state = APP_STATE_ENABLE_QUAD_IO;
            else
                appData.state = APP_STATE_ERROR;
            break;

        case APP_STATE_ENABLE_QUAD_IO:
            if (APP_EnableQuadIO() != APP_TRANSFER_COMPLETED)
                appData.state = APP_STATE_ERROR;
            else
                appData.state = APP_STATE_FAST_READ_QUAD_IO_MEMORY;
            break;

        case APP_STATE_FAST_READ_QUAD_IO_MEMORY:
            memset(appData.readBuffer, 0, BUFFER_SIZE);
            if (APP_MemoryReadQuadIO((uint32_t *)&appData.readBuffer[0], BUFFER_SIZE, MEM_START_ADDRESS) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_VERIFY_FAST_READ_QUAD_IO_DATA;
            break;

        case APP_STATE_VERIFY_FAST_READ_QUAD_IO_DATA:
            if (!memcmp(appData.writeBuffer, appData.readBuffer, BUFFER_SIZE))
                appData.state = APP_STATE_SUCCESS;
            else
                appData.state = APP_STATE_ERROR;
            break;

        case APP_STATE_SUCCESS:
            SYSTICK_DelayMs(1000);
            LED_TOGGLE();
            break;

        case APP_STATE_ERROR:
        default:
            LED_ON();
            break;
    }
}

#else // USE_SST26_FLASH

// *****************************************************************************
// SST26 Implementation (for SAM E70)
// *****************************************************************************

// *****************************************************************************
// *****************************************************************************
// Section: Application Definitions and Types (from app.h)
// *****************************************************************************
// *****************************************************************************

#define PAGE_SIZE                  (256U)
#define SECTOR_SIZE                (4096U)

/* Erase, Write and Read 80KBytes of memory */
#define SECTORS_TO_EWR             (20U)

#define BUFFER_SIZE                (SECTOR_SIZE * SECTORS_TO_EWR)

#define MEM_START_ADDRESS          (0x0U)

#define SST26VF032B_JEDEC_ID       (0x004226BFUL)

#define LED_ON                     LED_Clear
#define LED_OFF                    LED_Set
#define LED_TOGGLE                 LED_Toggle

typedef enum
{
    APP_STATE_INIT = 0,
    APP_STATE_RESET_FLASH,
    APP_STATE_ENABLE_QUAD_IO,
    APP_STATE_UNLOCK_FLASH,
    APP_STATE_READ_JEDEC_ID,
    APP_STATE_ERASE_FLASH,
    APP_STATE_ERASE_WAIT,
    APP_STATE_WRITE_MEMORY,
    APP_STATE_WRITE_WAIT,
    APP_STATE_READ_MEMORY,
    APP_STATE_VERIFY_DATA,
    APP_STATE_SUCCESS,
    APP_STATE_ERROR
} APP_STATES;

typedef struct
{
    APP_STATES state;
    volatile bool xfer_done;
    uint32_t jedec_id;
    uint8_t readBuffer[BUFFER_SIZE];
    uint8_t writeBuffer[BUFFER_SIZE];
} APP_DATA;

typedef enum
{
    SST26_CMD_FLASH_RESET_ENABLE = 0x66,
    SST26_CMD_FLASH_RESET        = 0x99,
    SST26_CMD_ENABLE_QUAD_IO     = 0x38,
    SST26_CMD_RESET_QUAD_IO      = 0xFF,
    SST26_CMD_JEDEC_ID_READ      = 0x9F,
    SST26_CMD_QUAD_JEDEC_ID_READ = 0xAF,
    SST26_CMD_HIGH_SPEED_READ    = 0x0B,
    SST26_CMD_WRITE_ENABLE       = 0x06,
    SST26_CMD_PAGE_PROGRAM       = 0x02,
    SST26_CMD_READ_STATUS_REG    = 0x05,
    SST26_CMD_SECTOR_ERASE       = 0x20,
    SST26_CMD_BULK_ERASE_64K     = 0xD8,
    SST26_CMD_CHIP_ERASE         = 0xC7,
    SST26_CMD_UNPROTECT_GLOBAL   = 0x98
} SST26_CMD;

typedef enum
{
    APP_TRANSFER_BUSY,
    APP_TRANSFER_COMPLETED,
    APP_TRANSFER_ERROR_UNKNOWN,
    APP_TRANSFER_IDLE
} APP_TRANSFER_STATUS;

static APP_DATA appData;
static uint32_t write_index = 0;
static uint32_t sector_index = 0;
static qspi_command_xfer_t qspi_command_xfer = { 0 };
static qspi_register_xfer_t qspi_register_xfer = { 0 };
static qspi_memory_xfer_t qspi_memory_xfer = { 0 };

// *****************************************************************************
// SST26 Local Functions
// *****************************************************************************

static APP_TRANSFER_STATUS APP_ResetFlash(void)
{
    memset((void *)&qspi_command_xfer, 0, sizeof(qspi_command_xfer_t));
    qspi_command_xfer.instruction = SST26_CMD_FLASH_RESET_ENABLE;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;

    qspi_command_xfer.instruction = SST26_CMD_FLASH_RESET;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;

    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_EnableQuadIO(void)
{
    memset((void *)&qspi_command_xfer, 0, sizeof(qspi_command_xfer_t));
    qspi_command_xfer.instruction = SST26_CMD_ENABLE_QUAD_IO;
    qspi_command_xfer.width = SINGLE_BIT_SPI;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_WriteEnable(void)
{
    memset((void *)&qspi_command_xfer, 0, sizeof(qspi_command_xfer_t));
    qspi_command_xfer.instruction = SST26_CMD_WRITE_ENABLE;
    qspi_command_xfer.width = QUAD_CMD;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_UnlockFlash(void)
{
    if (APP_TRANSFER_COMPLETED != APP_WriteEnable())
        return APP_TRANSFER_ERROR_UNKNOWN;

    memset((void *)&qspi_command_xfer, 0, sizeof(qspi_command_xfer_t));
    qspi_command_xfer.instruction = SST26_CMD_UNPROTECT_GLOBAL;
    qspi_command_xfer.width = QUAD_CMD;
    if (QSPI_CommandWrite(&qspi_command_xfer, 0) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadJedecId(uint32_t *jedec_id)
{
    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = SST26_CMD_QUAD_JEDEC_ID_READ;
    qspi_register_xfer.width = QUAD_CMD;
    qspi_register_xfer.dummy_cycles = 2;
    if (QSPI_RegisterRead(&qspi_register_xfer, jedec_id, 3) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_ReadStatus(uint32_t *rx_data, uint32_t rx_data_length)
{
    memset((void *)&qspi_register_xfer, 0, sizeof(qspi_register_xfer_t));
    qspi_register_xfer.instruction = SST26_CMD_READ_STATUS_REG;
    qspi_register_xfer.width = QUAD_CMD;
    qspi_register_xfer.dummy_cycles = 2;
    if (QSPI_RegisterRead(&qspi_register_xfer, rx_data, rx_data_length) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_TransferStatusCheck(void)
{
    uint8_t reg_status = 0;
    if (APP_ReadStatus((uint32_t *)&reg_status, 1) != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;
    if(reg_status & (1<<0))
        return APP_TRANSFER_BUSY;
    else
        return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_MemoryRead(uint32_t *rx_data, uint32_t rx_data_length, uint32_t address)
{
    memset((void *)&qspi_memory_xfer, 0, sizeof(qspi_memory_xfer_t));
    qspi_memory_xfer.instruction = SST26_CMD_HIGH_SPEED_READ;
    qspi_memory_xfer.width = QUAD_CMD;
    qspi_memory_xfer.dummy_cycles = 6;
    if (QSPI_MemoryRead(&qspi_memory_xfer, rx_data, rx_data_length, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_MemoryWrite(uint32_t *tx_data, uint32_t tx_data_length, uint32_t address)
{
    if (APP_TRANSFER_COMPLETED != APP_WriteEnable())
        return APP_TRANSFER_ERROR_UNKNOWN;

    memset((void *)&qspi_memory_xfer, 0, sizeof(qspi_memory_xfer_t));
    qspi_memory_xfer.instruction = SST26_CMD_PAGE_PROGRAM;
    qspi_memory_xfer.width = QUAD_CMD;
    if (QSPI_MemoryWrite(&qspi_memory_xfer, tx_data, tx_data_length, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_Erase(uint8_t instruction, uint32_t address)
{
    if (APP_WriteEnable() != APP_TRANSFER_COMPLETED)
        return APP_TRANSFER_ERROR_UNKNOWN;

    qspi_command_xfer.instruction = instruction;
    qspi_command_xfer.width = QUAD_CMD;
    qspi_command_xfer.addr_en = 1;
    if (QSPI_CommandWrite(&qspi_command_xfer, address) == false)
        return APP_TRANSFER_ERROR_UNKNOWN;
    return APP_TRANSFER_COMPLETED;
}

static APP_TRANSFER_STATUS APP_SectorErase(uint32_t address)
{
    return (APP_Erase(SST26_CMD_SECTOR_ERASE, address));
}

static void APP_Initialize(void)
{
    uint32_t i = 0;
    appData.state = APP_STATE_INIT;
    for (i = 0; i < BUFFER_SIZE; i++)
        appData.writeBuffer[i] = i;
    SYSTICK_TimerStart();
}

static void APP_Tasks(void)
{
    switch (appData.state)
    {
        case APP_STATE_INIT:
            appData.state = APP_STATE_RESET_FLASH;
            break;

        case APP_STATE_RESET_FLASH:
            if (APP_ResetFlash() != APP_TRANSFER_COMPLETED)
                appData.state = APP_STATE_ERROR;
            else
                appData.state = APP_STATE_ENABLE_QUAD_IO;
            break;

        case APP_STATE_ENABLE_QUAD_IO:
            if (APP_EnableQuadIO() != APP_TRANSFER_COMPLETED)
                appData.state = APP_STATE_ERROR;
            else
                appData.state = APP_STATE_UNLOCK_FLASH;
            break;

        case APP_STATE_UNLOCK_FLASH:
            if (APP_UnlockFlash() != APP_TRANSFER_COMPLETED)
                appData.state = APP_STATE_ERROR;
            else
                appData.state = APP_STATE_READ_JEDEC_ID;
            break;

        case APP_STATE_READ_JEDEC_ID:
            if (APP_ReadJedecId(&appData.jedec_id) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            if (appData.jedec_id != SST26VF032B_JEDEC_ID)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_ERASE_FLASH;
            break;

        case APP_STATE_ERASE_FLASH:
            if (APP_SectorErase((MEM_START_ADDRESS + sector_index)) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_ERASE_WAIT;
            break;

        case APP_STATE_ERASE_WAIT:
            if (APP_TransferStatusCheck() == APP_TRANSFER_COMPLETED)
            {
                sector_index += SECTOR_SIZE;
                if (sector_index < BUFFER_SIZE)
                    appData.state = APP_STATE_ERASE_FLASH;
                else
                    appData.state = APP_STATE_WRITE_MEMORY;
            }
            break;

        case APP_STATE_WRITE_MEMORY:
            if (APP_MemoryWrite((uint32_t *)&appData.writeBuffer[write_index], PAGE_SIZE, (MEM_START_ADDRESS + write_index)) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_WRITE_WAIT;
            break;

        case APP_STATE_WRITE_WAIT:
            if (APP_TransferStatusCheck() == APP_TRANSFER_COMPLETED)
            {
                write_index += PAGE_SIZE;
                if (write_index < BUFFER_SIZE)
                    appData.state = APP_STATE_WRITE_MEMORY;
                else
                    appData.state = APP_STATE_READ_MEMORY;
            }
            break;

        case APP_STATE_READ_MEMORY:
            if (APP_MemoryRead((uint32_t *)&appData.readBuffer[0], BUFFER_SIZE, MEM_START_ADDRESS) != APP_TRANSFER_COMPLETED)
            {
                appData.state = APP_STATE_ERROR;
                break;
            }
            appData.state = APP_STATE_VERIFY_DATA;
            break;

        case APP_STATE_VERIFY_DATA:
            if (!memcmp(appData.writeBuffer, appData.readBuffer, BUFFER_SIZE))
                appData.state = APP_STATE_SUCCESS;
            else
                appData.state = APP_STATE_ERROR;
            break;

        case APP_STATE_SUCCESS:
            SYSTICK_DelayMs(1000);
            LED_TOGGLE();
            break;

        case APP_STATE_ERROR:
        default:
            LED_ON();
            break;
    }
}

#endif // USE_S25FL_FLASH / USE_SST26_FLASH

// *****************************************************************************
// *****************************************************************************
// Section: Main Entry Point
// *****************************************************************************
// *****************************************************************************

int main ( void )
{
    /* Initialize all modules */
    SYS_Initialize ( NULL );

    APP_Initialize();

    while ( true )
    {
        APP_Tasks();
    }

    /* Execution should not come here during normal operation */

    return ( EXIT_FAILURE );
}


/*******************************************************************************
 End of File
*/
