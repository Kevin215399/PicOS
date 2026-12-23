#ifndef COMMUNICATOR
#define COMMUNICATOR

#include "Common.h"
#include "hardware/dma.h"
#include "pico/sync.h"
#include "Jobs/SD/SDManager.h"
#include "Jobs/SD/hw_config.c"
#include "HardwarePicoJobs.h"

#define RUN_IN_RAM
//__no_inline_not_in_flash_func
#define MASTER_CHECK_PIN 0
uint8_t picoIndex = 255;

sd_card_t *sd_get_by_num(size_t num);

/*-------------------------------------------*/
/*----           Constants               ----*/
/*-------------------------------------------*/

#define MESSAGE_HEAD_LENGTH   \
    sizeof(MessageStatus) +   \
        sizeof(MessageType) + \
        sizeof(uint8_t) +     \
        sizeof(uint8_t) +     \
        sizeof(uint16_t)

#define MAX_MESSAGES 8 * 64

#define POLL_BUFFER_LENGTH 5

#define POLL_INTERVAL_FAST 50
#define POLL_FAST_THRESHOLD 3

#define POLL_INTERVAL_MEDIUM 100
#define POLL_MEDIUM_THRESHOLD 1

#define POLL_INTERVAL_SLOW 500
#define POLL_SLOW_THRESHOLD 0

#define TIMEOUT 5000

#define COMMUNICATION_BAUD 100

/*-------------------------------------------*/
/*----            Structs                ----*/
/*-------------------------------------------*/

typedef struct
{
    spi_inst_t *port;
    uint8_t SCK;
    uint8_t MOSI;
    uint8_t MISO;
    uint8_t CS;
    bool master;
} SPI_Port;

typedef enum
{
    NEW_MESSAGE,
    NO_MESSAGE,
    RESEND,
    ACK,
    NO_ACK,
} MessageStatus;

typedef enum
{
    ID_SET,          // set the pico's ID
    ROLL_CALL,       // Check how many picos there are
    HAS_WIFI,        // Tell the master that server has wifi
    ASSIGN_ROLL,     // Assign job to pico
    SEND_VERSION,    // Send version number of each pico to master
    UPDATE_NEIGHBOR, // Tell pico to copy flash to right neighbor
    UPDATE_MODE,     // Force pico into updating mode
    UPDATE_PACKET,   // Flash data for an update
    UPDATE_COMPLETE, // Tell master the update was completed
    OTHER,
} MessageType;

typedef enum
{
    DMA_INITIALIZING,
    DMA_SENDING
} DMA_State;

// Prototype for the messageResponse definition
typedef struct Message Message;

typedef bool (*MessageResponse)(Message *response);

typedef struct Message
{
    MessageStatus code;
    MessageType type;
    uint8_t source;
    uint8_t target;
    uint16_t id;

    uint8_t *data;

    uint16_t length;

    uint64_t timeOut;

    bool needResponse;

    // Return true will delete the message
    MessageResponse callback;
} Message;

typedef struct
{
    bool isMaster;
    uint dma_tx;
    uint dma_rx;

    dma_channel_config configTx;
    dma_channel_config configRx;

    DMA_State dmaState;

    irq_handler_t dmaCallback;
    alarm_id_t dmaAbortCallback;

    uint8_t handshakeIn[POLL_BUFFER_LENGTH];
    uint8_t handshakeOut[POLL_BUFFER_LENGTH];

    uint8_t *dataIn;
    uint8_t *dataOut;

    SPI_Port *port;
    Message *message;
    uint8_t messageIndex;

    uint16_t agreedLength;

} Transaction;

typedef bool (*OnMessage)(Message *message);

typedef struct
{
    OnMessage callback;
    MessageType type;
} OnReceiveEvent;

/*-------------------------------------------*/
/*----           Variables               ----*/
/*-------------------------------------------*/

SPI_Port spiOut = {spi0, 2, 3, 4, 5, true};
SPI_Port spiIn = {spi1, 10, 12, 11, 13, false};

Transaction transactionOut = {0};
Transaction transactionIn = {0};

GeneralList messagesIn;
GeneralList messagesWaitingAck;
GeneralList messagesOut;

uint8_t availableIDs[MAX_MESSAGES / 8];

struct repeating_timer masterSendTimer;

GeneralList events;

volatile int testDebugPoint = 0;

/*-------------------------------------------*/
/*----      Function Prototypes          ----*/
/*-------------------------------------------*/

/*-------------------------------------------*/
/*----         Buffer Helpers            ----*/
/*                                           */
/*     Converts bytes to Messages struct     */
/*     Converts Message struct to bytes      */
/*-------------------------------------------*/

uint8_t *RUN_IN_RAM(CreateBuffer)(Message *message, uint16_t bufferLength)
{
    uint8_t *buffer = malloc(MESSAGE_HEAD_LENGTH + bufferLength);
    memset(buffer, 0, MESSAGE_HEAD_LENGTH + bufferLength);
    memcpy(buffer, message, MESSAGE_HEAD_LENGTH);
    memcpy(buffer + MESSAGE_HEAD_LENGTH, message->data, message->length);
    return buffer;
}

uint8_t *RUN_IN_RAM(CreateBufferEmpty)(uint16_t length)
{
    uint8_t *buffer = malloc(MESSAGE_HEAD_LENGTH + length);
    memset(buffer, 0, MESSAGE_HEAD_LENGTH + length);
    return buffer;
}

Message *RUN_IN_RAM(BufferToMessage)(uint8_t *buffer, uint16_t length)
{
    Message *out = (Message *)malloc(sizeof(Message));
    out->length = length - MESSAGE_HEAD_LENGTH;
    out->data = malloc(out->length);
    memcpy(out, buffer, MESSAGE_HEAD_LENGTH);
    memcpy(out->data, buffer + MESSAGE_HEAD_LENGTH, out->length);
    out->callback = NULL;
    return out;
}

/*-------------------------------------------*/
/*----         Message Helpers           ----*/
/*                                           */
/*     Finds/Deletes received messages       */
/*-------------------------------------------*/
#pragma region
Message *RUN_IN_RAM(FindReceivedMessageByType)(MessageType type)
{
    for (int i = 0; i < messagesIn.count; i++)
    {
        Message *message = ListGetIndex(&messagesIn, i);
        if (message->type == type)
        {
            return message;
        }
    }
    return NULL;
}
void RUN_IN_RAM(DeleteReceivedMessage)(Message *target)
{
    for (int i = 0; i < messagesIn.count; i++)
    {
        Message *message = ListGetIndex(&messagesIn, i);
        if (message == target)
        {
            free(DeleteListElement(&messagesIn, i));
            return;
        }
    }
}

void RUN_IN_RAM(AddReceiveEvent)(OnMessage callback, uint8_t type)
{
    OnReceiveEvent *event = malloc(sizeof(OnReceiveEvent));
    event->callback = callback;
    event->type = type;
    PushList(&events, event);
}
#pragma endregion

/*-------------------------------------------*/
/*----         Message Queue             ----*/
/*                                           */
/*        Queues/removes messages            */
/*-------------------------------------------*/

// Creates a copy of the data and instantiates a message
Message *RUN_IN_RAM(QueueMessageWithID)(uint16_t ID, MessageStatus code, MessageType type, uint8_t target, uint8_t *data, uint16_t length, bool needResponse)
{
    Message *message = malloc(sizeof(Message));
    message->callback = NULL;
    message->code = code;
    message->type = type;
    message->source = picoIndex;
    message->target = target;
    message->id = ID;
    message->data = malloc(length);
    memcpy(message->data, data, length);
    message->length = length;
    // debugPrintf("Queue message\n");
    PushList(&messagesOut, message);
    message->needResponse = needResponse;
    return message;
}

// Creates a copy of the data and instantiates a message and claims ID
Message *RUN_IN_RAM(QueueMessage)(MessageStatus code, MessageType type, uint8_t target, uint8_t *data, uint16_t length, bool needResponse)
{

    uint16_t claimID = 0;
    while (availableIDs[claimID / 8] & (128 >> (claimID % 8)) != 0)
    {
        claimID++;
        if (claimID > MAX_MESSAGES)
        {
            panic("ERR ran out of message IDs\n");
            return NULL;
        }
    }
    availableIDs[claimID / 8] |= (128 >> (claimID % 8));

    return QueueMessageWithID(claimID, code, type, target, data, length, needResponse);
}

// Queue message with a callback when a response is returned
Message *RUN_IN_RAM(QueueMessageWithCallback)(MessageStatus code, MessageType type, uint8_t target, uint8_t *data, uint16_t length, MessageResponse callback)
{
    Message *message = QueueMessage(code, type, target, data, length, true);
    message->callback = callback;
    return message;
}

void RUN_IN_RAM(ReleaseMessageID)(uint16_t ID)
{
    availableIDs[ID / 8] &= ~(128 >> (ID % 8));
}

void RUN_IN_RAM(MessageReceived)(Message *message)
{
    bool success = true;
    bool handlerCalled = false;
    for (int i = 0; i < events.count; i++)
    {
        OnReceiveEvent *event = ListGetIndex(&events, i);
        if (event->type == message->type)
        {
            success &= event->callback(message);
            handlerCalled = true;
        }
    }
    if (!handlerCalled)
        PushList(&messagesIn, message);
    if (success)
        QueueMessageWithID(message->id, ACK, message->type, message->source, (uint8_t[0]){}, 0, false);
    else
        QueueMessageWithID(message->id, NO_ACK, message->type, message->source, (uint8_t[0]){}, 0, false);
}

/*-------------------------------------------*/
/*----          DMA claiming             ----*/
/*                                           */
/* Claims a DMA and starts abort/sucess IRQs */
/*-------------------------------------------*/

void SPI_DMA(Transaction *transaction, uint8_t *bufferIn, uint8_t *bufferOut, uint16_t length, irq_handler_t handler)
{
    if (transaction->dmaState == DMA_INITIALIZING)
    {
        if (transaction->isMaster)
        {
            gpio_put(transaction->port->CS, false);
            gpio_put(transaction->port->CS, true);
        }

        printf("Configure TX DMA\n");
        dma_channel_configure(transaction->dma_tx, &transaction->configTx,
                              &spi_get_hw(transaction->port->port)->dr, // write address
                              bufferOut,                                // read address
                              length,                                   // element count (each element is of size transfer_data_size)
                              false);                                   // don't start yet

        printf("Configure RX DMA\n");
        dma_channel_configure(transaction->dma_rx, &transaction->configRx,
                              bufferIn,                                 // write address
                              &spi_get_hw(transaction->port->port)->dr, // read address
                              length,                                   // element count (each element is of size transfer_data_size)
                              false);                                   // don't start yet

        /*dma_channel_set_irq0_enabled(transaction->dma_rx, true);
        irq_set_exclusive_handler(DMA_IRQ_0, handler);
        irq_set_enabled(DMA_IRQ_0, true);
        printf("set irqs...\n");*/
        transaction->dmaState = DMA_SENDING;

        if (transaction->isMaster)
        {
            busy_wait_ms(10);
            SPI_DMA(transaction, bufferIn, bufferOut, length, handler);
        }
        else
        {
            dma_start_channel_mask((1u << transaction->dma_tx) | (1u << transaction->dma_rx));
        }
    }
    else
    {

        spi_hw_t *hw = spi_get_hw(transaction->port->port);

        printf("Master SR before: %08lx\n",
               (unsigned long)hw->sr);

        // Drain any old received data
        while (spi_is_readable(transaction->port->port))
        {
            uint8_t old = (uint8_t)hw->dr;
            printf("Discarded: %u\n", old);
        }

        dma_start_channel_mask((1u << transaction->dma_rx));
        if (transaction->isMaster)
        {
            gpio_put(transaction->port->CS, false);
            busy_wait_ms(50);
        }

        // start them exactly simultaneously to avoid races (in extreme cases the FIFO could overflow)
        dma_start_channel_mask((1u << transaction->dma_tx));
        printf("Wait for RX complete...\n");
        gpio_put(25, !gpio_get(25));

        transaction->dmaState = DMA_INITIALIZING;
    }

    return;
}

void PreDMA(Transaction *transaction)
{
    transaction->dmaState = DMA_INITIALIZING;

    transaction->dma_tx = dma_claim_unused_channel(true);
    transaction->dma_rx = dma_claim_unused_channel(true);

    transaction->configTx = dma_channel_get_default_config(transaction->dma_tx);
    channel_config_set_transfer_data_size(&transaction->configTx, DMA_SIZE_8);
    channel_config_set_dreq(&transaction->configTx, spi_get_dreq(transaction->port->port, true));
    channel_config_set_read_increment(&transaction->configTx, true);
    channel_config_set_write_increment(&transaction->configTx, false);

    transaction->configRx = dma_channel_get_default_config(transaction->dma_rx);
    channel_config_set_transfer_data_size(&transaction->configRx, DMA_SIZE_8);
    channel_config_set_dreq(&transaction->configRx, spi_get_dreq(transaction->port->port, false));
    channel_config_set_read_increment(&transaction->configRx, false);
    channel_config_set_write_increment(&transaction->configRx, true);
}
/*-------------------------------------------*/
/*----   Transaction helper functions    ----*/
/*                                           */
/*  Frees the pointers within a transaction  */
/*-------------------------------------------*/

/*-------------------------------------------*/
/*----Left and right DMA helper functions----*/
/*                                           */
/*     Runs DMA abort/agree/data get         */
/*-------------------------------------------*/

/*void RUN_IN_RAM(SPI_Agreed)(bool isMaster);

void RUN_IN_RAM(SPI_AgreedLeft)()
{
    dma_hw->ints0 = 1u << transactionIn.dma_rx;
    testDebugPoint = 5;
    SPI_Agreed(false);
}

void RUN_IN_RAM(SPI_AgreedRight)()
{
    SPI_Agreed(true);
}

void RUN_IN_RAM(SPI_DataGot)(bool isMaster);

void RUN_IN_RAM(SPI_DataGotLeft)()
{
    SPI_DataGot(false);
}

void RUN_IN_RAM(SPI_DataGotRight)()
{
    SPI_DataGot(true);
}*/

/*-------------------------------------------*/
/*------Left and right message Handlers------*/
/*                                           */
/*      Sends messages from the queue        */
/*-------------------------------------------*/

void GotAgreeLeft();
void GotAgreeRight();

void RUN_IN_RAM(SPI_Send)(Transaction *transaction)
{
    testDebugPoint = 1;
    gpio_put(25, !gpio_get(25));
    debugPrintf("SPI send\n");
    // debugPrintf("Starting transact\n");

    transaction->message = NULL;
    transaction->messageIndex = 0;

    transaction->handshakeOut[0] = 129; // data corruption bit
    transaction->handshakeOut[4] = 129; // data corruption bit

    // Make sure that pico has been ID'd and that there are outgoing messages
    if (picoIndex != 255 && messagesOut.count > 0)
    {
        while (transaction->messageIndex < messagesOut.count)
        {
            Message *checkMessage = (Message *)ListGetIndex(&messagesOut, transaction->messageIndex);
            if (checkMessage == NULL)
            {
                free(DeleteListElement(&messagesOut, transaction->messageIndex));
                continue;
            }
            // data from right, only send messages that need to go right
            if (transaction->isMaster && checkMessage->target > picoIndex)
            {
                // debugPrintf("target is right\n");
                transaction->message = checkMessage;
                break;
            }
            // Data from left, only send messages that need to go left
            if (!transaction->isMaster && checkMessage->target < picoIndex)
            {
                // debugPrintf("target is left\n");
                transaction->message = checkMessage;
                break;
            }
            if (checkMessage->target == picoIndex)
            {
                // debugPrintf("target is itself\n");
                MessageReceived(checkMessage);
                ReleaseMessageID(checkMessage->id);
                free(DeleteListElement(&messagesOut, transaction->messageIndex));
            }
            else
            {
                transaction->messageIndex++;
            }
        }
        if (transaction->message != NULL)
        {
            // debugPrintf("Found message to send: index %d\n", transaction->messageIndex);
            transaction->handshakeOut[1] = 67; // 1; // Needs to message
            transaction->handshakeOut[2] = 67; // transaction->message->length & 0xFF;
            transaction->handshakeOut[3] = 67; //(transaction->message->length >> 8) & 0xFF;
        }
    }
    else
    {
        transaction->handshakeOut[1] = 42; // 1; // Needs to message
        transaction->handshakeOut[2] = 42; // transaction->message->length & 0xFF;
        transaction->handshakeOut[3] = 42; //(transaction->message->length >> 8) & 0xFF;
    }
    // memset(transaction->handshakeIn, 0, POLL_BUFFER_LENGTH);
    // debugPrintf("Calling dma\n");

    if (transaction->isMaster)
    {
        SPI_DMA(transaction, transaction->handshakeIn, transaction->handshakeOut, POLL_BUFFER_LENGTH, GotAgreeRight);
    }
    else
    {
        SPI_DMA(transaction, transaction->handshakeIn, transaction->handshakeOut, POLL_BUFFER_LENGTH, GotAgreeLeft);
    }

    return;
}

void GotAgree(Transaction *transaction)
{
    dma_hw->ints0 = 1u << transaction->dma_rx;
    printf("got\n");
    for (int i = 0; i < POLL_BUFFER_LENGTH; i++)
    {
        printf("%d\n", transaction->handshakeIn[i]);
    }
}

void GotAgreeLeft()
{
    GotAgree(&transactionIn);
}
void GotAgreeRight()
{
    GotAgree(&transactionOut);
}

/*-------------------------------------------*/
/*----  Left and right IRQ receivers     ----*/
/*                                           */
/*     Triggers message transactions         */
/*-------------------------------------------*/

void RUN_IN_RAM(SPI_LeftIRQ)(uint gpio, uint32_t event_mask)
{
    // gpio_acknowledge_irq(gpio, event_mask);
    if (transactionIn.dmaState == DMA_INITIALIZING)
        SPI_Send(&transactionIn);
    else
        transactionIn.dmaState = DMA_INITIALIZING;
}

/*-------------------------------------------*/
/*----    Polling Helper Functions       ----*/
/*                                           */
/*    Enables/disables outgoing messages     */
/*-------------------------------------------*/

/*-------------------------------------------*/
/*----    Initialization Functions       ----*/
/*                                           */
/*    Sets up SPI and timers/interrupts      */
/*-------------------------------------------*/

// These only run once, so they can be stored in flash

void(CheckFirstPico)()
{
    gpio_init(MASTER_CHECK_PIN);
    gpio_set_dir(MASTER_CHECK_PIN, false);
    if (gpio_get(MASTER_CHECK_PIN))
    {
        // debugPrintf("Is master\n");
        picoIndex = 0;
    }
}

void(InitSPIPort)(SPI_Port *port)
{
    spi_init(port->port, COMMUNICATION_BAUD);
    spi_set_format(port->port, 8, SPI_CPOL_0, SPI_CPHA_1, SPI_MSB_FIRST);
    if (!port->master)
    {
        spi_set_slave(port->port, true);
    }
    gpio_set_function(port->SCK, GPIO_FUNC_SPI);
    gpio_set_function(port->MISO, GPIO_FUNC_SPI);
    gpio_set_function(port->MOSI, GPIO_FUNC_SPI);

    if (port->master)
    {
        gpio_init(port->CS);
        gpio_set_dir(port->CS, GPIO_OUT);
        gpio_put(port->CS, 1);
    }
    else
    {
        gpio_set_function(port->CS, GPIO_FUNC_SPI);
    }
}

void(SetupSPI)()
{
    if (picoIndex != 0)
    {
        InitSPIPort(&spiIn);
    }
    InitSPIPort(&spiOut);
}

void(SetupComms)()
{
    InitializeList(&events);
    InitializeList(&messagesIn);
    InitializeList(&messagesWaitingAck);
    InitializeList(&messagesOut);

    transactionOut.port = &spiOut;
    transactionOut.isMaster = true;
    transactionIn.port = &spiIn;
    transactionIn.isMaster = false;

    PreDMA(&transactionIn);
    PreDMA(&transactionOut);

    memset(transactionIn.handshakeIn, 0, sizeof(transactionIn.handshakeIn));

    CheckFirstPico();
    SetupSPI();

    // delay so that CS can go high before slave starts interrupt
    sleep_ms(100);

    if (picoIndex == 0)
    {
        // debugPrintf("Got ID: %d\n", picoIndex);
        gpio_put(25, true);
        sleep_ms(100);
        gpio_put(25, false);
        QueueMessage(NEW_MESSAGE, ID_SET, 1, (uint8_t[0]){}, 0, true);

        // add_repeating_timer_ms(POLL_INTERVAL_SLOW, &SPI_RightIRQ, NULL, &masterSendTimer);

        sleep_ms(200);
        SPI_Send(&transactionOut);
    }
    else
    {
        gpio_set_irq_enabled_with_callback(spiIn.CS, GPIO_IRQ_EDGE_FALL, true, &SPI_LeftIRQ);
    }
}

#endif