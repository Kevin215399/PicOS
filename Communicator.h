#ifndef COMMUNICATOR
#define COMMUNICATOR

#include "Common.h"
#include "hardware/dma.h"
#include "pico/sync.h"
#include "Jobs/SD/SDManager.h"
#include "Jobs/SD/hw_config.c"
#include "HardwarePicoJobs.h"

#define RUN_IN_RAM __no_inline_not_in_flash_func

#define MASTER_CHECK_PIN 0
uint8_t picoIndex = 255;

sd_card_t *sd_get_by_num(size_t num);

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
    uint dma_tx;
    uint dma_rx;

    irq_handler_t dmaCallback;
    alarm_id_t dmaAbortCallback;

    uint8_t *handshakeIn;
    uint8_t *handshakeOut;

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
/*----           Constants               ----*/
/*-------------------------------------------*/

#define MESSAGE_HEAD_LENGTH   \
    sizeof(MessageStatus) +   \
        sizeof(MessageType) + \
        sizeof(uint8_t) +     \
        sizeof(uint8_t) +     \
        sizeof(uint16_t)

#define MAX_MESSAGES 8 * 64

#define POLL_BUFFER_LENGTH 3

#define POLL_INTERVAL_FAST 50
#define POLL_FAST_THRESHOLD 3

#define POLL_INTERVAL_MEDIUM 100
#define POLL_MEDIUM_THRESHOLD 1

#define POLL_INTERVAL_SLOW 500
#define POLL_SLOW_THRESHOLD 0

#define TIMEOUT 5000

#define COMMUNICATION_BAUD 10 * 1000 * 1000

/*-------------------------------------------*/
/*----           Variables               ----*/
/*-------------------------------------------*/

SPI_Port spiOut = {spi0, 2, 3, 4, 5, true};
SPI_Port spiIn = {spi1, 10, 11, 12, 13, false};

Transaction transactionOut = {0};
Transaction transactionIn = {0};

GeneralList messagesIn;
GeneralList messagesWaitingAck;
GeneralList messagesOut;

uint8_t availableIDs[MAX_MESSAGES / 8];

struct repeating_timer masterSendTimer;

GeneralList events;

/*-------------------------------------------*/
/*----      Function Prototypes          ----*/
/*-------------------------------------------*/

void RUN_IN_RAM(RestartPolling)();
void RUN_IN_RAM(SuspendPolling)();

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
    printf("Queue message\n");
    PushList(&messagesOut, message);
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

/*-------------------------------------------*/
/*----          DMA claiming             ----*/
/*                                           */
/* Claims a DMA and starts abort/sucess IRQs */
/*-------------------------------------------*/

// Modified from raspberry pi pico example "spi_dma.c"
void RUN_IN_RAM(SPI_DMA)(Transaction *transaction, uint8_t *outputBuffer, uint8_t *inputBuffer, uint16_t bufferSize, irq_handler_t callback, alarm_callback_t abortCallback)
{

    printf("Setup spi DMA\n");
    transaction->dma_tx = dma_claim_unused_channel(false);
    transaction->dma_rx = dma_claim_unused_channel(false);

    // configure output
    dma_channel_config c = dma_channel_get_default_config(transaction->dma_tx);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_dreq(&c, spi_get_dreq(transaction->port->port, true));
    dma_channel_configure(transaction->dma_tx, &c,
                          &spi_get_hw(transaction->port->port)->dr, // write address
                          outputBuffer,                             // read address
                          bufferSize,                               // element count (each element is of size transfer_data_size)
                          false);                                   // don't start yet
    // configure input
    c = dma_channel_get_default_config(transaction->dma_rx);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_8);
    channel_config_set_dreq(&c, spi_get_dreq(transaction->port->port, false));
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    dma_channel_configure(transaction->dma_rx, &c,
                          inputBuffer,                              // write address
                          &spi_get_hw(transaction->port->port)->dr, // read address
                          bufferSize,                               // element count (each element is of size transfer_data_size)
                          false);                                   // don't start yet

    uint64_t timeOut = time_us_64();
    gpio_put(transaction->port->CS, false);
    dma_start_channel_mask((1u << transaction->dma_tx) | (1u << transaction->dma_rx));
    printf("Wait for completion\n");

    transaction->dmaCallback = callback;
    dma_channel_set_irq0_enabled(transaction->dma_rx, true);
    irq_set_exclusive_handler(DMA_IRQ_0, callback);
    irq_set_enabled(DMA_IRQ_0, true);

    transaction->dmaAbortCallback = add_alarm_in_ms(100, abortCallback, NULL, false);
}

/*-------------------------------------------*/
/*----   Transaction helper functions    ----*/
/*                                           */
/*  Frees the pointers within a transaction  */
/*-------------------------------------------*/

void RUN_IN_RAM(ClearTransaction)(Transaction *transaction)
{
    if (transaction->handshakeIn == NULL)
        free(transaction->handshakeIn);

    if (transaction->handshakeOut == NULL)
        free(transaction->handshakeOut);

    if (transaction->dataIn == NULL)
        free(transaction->dataIn);

    if (transaction->dataOut)
        free(transaction->dataOut);

    memset(transaction, 0, sizeof(Transaction));
}

/*-------------------------------------------*/
/*----Left and right DMA helper functions----*/
/*                                           */
/*     Runs DMA abort/agree/data get         */
/*-------------------------------------------*/

void RUN_IN_RAM(Abort_DMA)(Transaction *transaction)
{
    irq_set_enabled(DMA_IRQ_0, false);
    irq_remove_handler(DMA_IRQ_0, transaction->dmaCallback);
    hardware_alarm_cancel(transaction->dmaAbortCallback);
    hardware_alarm_unclaim(transaction->dmaAbortCallback);

    dma_channel_abort(transaction->dma_tx);
    dma_channel_abort(transaction->dma_rx);
    dma_unclaim_mask((1u << transaction->dma_tx) | (1u << transaction->dma_rx));
    dma_channel_unclaim(transaction->dma_tx);
    dma_channel_unclaim(transaction->dma_rx);
    gpio_put(transaction->port->CS, true);
    ClearTransaction(transaction);
    printf("DMA aborted\n");
    RestartPolling();
}

void RUN_IN_RAM(ReleaseDMA)(Transaction *transaction)
{
    irq_set_enabled(DMA_IRQ_0, false);
    irq_remove_handler(DMA_IRQ_0, transaction->dmaCallback);
    hardware_alarm_cancel(transaction->dmaAbortCallback);
    hardware_alarm_unclaim(transaction->dmaAbortCallback);

    gpio_put(transaction->port->CS, true);
    printf("DMA completed\n");
    dma_channel_unclaim(transaction->dma_tx);
    dma_channel_unclaim(transaction->dma_rx);
}

int64_t RUN_IN_RAM(DMA_AbortLeft)(alarm_id_t id, void *user_data)
{
    Abort_DMA(&transactionIn);
    return 0;
}

int64_t RUN_IN_RAM(DMA_AbortRight)(alarm_id_t id, void *user_data)
{
    Abort_DMA(&transactionOut);
    return 0;
}

void RUN_IN_RAM(SPI_Agreed)(bool isMaster);

void RUN_IN_RAM(SPI_AgreedLeft)()
{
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
}

/*-------------------------------------------*/
/*------Left and right message Handlers------*/
/*                                           */
/*      Sends messages from the queue        */
/*-------------------------------------------*/

void RUN_IN_RAM(SPI_Send)(bool isMaster)
{
    Transaction *transaction = &transactionIn;
    if (isMaster)
    {
        transaction = &transactionOut;
    }
    printf("Starting transact\n");

    transaction->handshakeOut = malloc(POLL_BUFFER_LENGTH);
    memset(transaction->handshakeOut, 0, POLL_BUFFER_LENGTH);

    transaction->message = NULL;
    transaction->messageIndex = 0;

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
            if (isMaster && checkMessage->target > picoIndex)
            {
                transaction->message = checkMessage;
                break;
            }
            // Data from left, only send messages that need to go left
            if (!isMaster && checkMessage->target < picoIndex)
            {
                transaction->message = checkMessage;
                break;
            }
            transaction->messageIndex++;
        }
        if (transaction->message != NULL)
        {
            printf("Found message to send: index %d\n", transaction->messageIndex);
            transaction->handshakeOut[0] = 1; // Needs to message
            transaction->handshakeOut[1] = transaction->message->length & 0xFF;
            transaction->handshakeOut[2] = (transaction->message->length >> 8) & 0xFF;
        }
    }
    transaction->handshakeIn = malloc(POLL_BUFFER_LENGTH);
    if (isMaster)
    {
        SPI_DMA(transaction, transaction->handshakeOut, transaction->handshakeIn, POLL_BUFFER_LENGTH, &SPI_AgreedRight, &DMA_AbortRight);
    }
    else
    {
        SPI_DMA(transaction, transaction->handshakeOut, transaction->handshakeIn, POLL_BUFFER_LENGTH, &SPI_AgreedLeft, &DMA_AbortLeft);
    }

    return;
}

void RUN_IN_RAM(SPI_Agreed)(bool isMaster)
{

    printf("Agreed callback\n");

    Transaction *transaction = &transactionIn;
    if (isMaster)
    {
        transaction = &transactionOut;
    }
    ReleaseDMA(transaction);

    if (transaction->handshakeIn[0] == 0 && transaction->handshakeOut[0] == 0)
    {
        printf("No messages on either side\n");
        return;
    }

    uint16_t slaveLength = 0;
    uint16_t masterLength = 0;
    if (transaction->handshakeIn[0] == 1)
    {
        printf("slave has message\n");
        slaveLength = transaction->handshakeIn[1] | ((transaction->handshakeIn[2] & 0xFF) << 8);
    }
    if (transaction->handshakeOut[0] == 1)
    {
        printf("master has message\n");
        masterLength = transaction->message->length;
    }

    transaction->agreedLength = max(slaveLength, masterLength);
    printf("Agreed buffer: %d\n", transaction->agreedLength);

    transaction->dataOut = NULL;
    if (transaction->handshakeOut[0] == 1)
    {
        transaction->dataOut = CreateBuffer(transaction->message, transaction->agreedLength);
    }
    else
    {
        transaction->dataOut = CreateBufferEmpty(transaction->agreedLength);
    }

    transaction->dataIn = CreateBufferEmpty(transaction->agreedLength);
    if (isMaster)
    {
        SPI_DMA(transaction, transaction->dataOut, transaction->dataIn, transaction->agreedLength, &SPI_DataGotRight, &DMA_AbortRight);
    }
    else
    {
        SPI_DMA(transaction, transaction->dataOut, transaction->dataIn, transaction->agreedLength, &SPI_DataGotLeft, &DMA_AbortLeft);
    }

    return;
}

void RUN_IN_RAM(SPI_DataGot)(bool isMaster)
{
    printf("data got\n");

    Transaction *transaction = &transactionIn;
    if (isMaster)
    {
        transaction = &transactionOut;
    }
    ReleaseDMA(transaction);

    if (transaction->message->source == picoIndex && transaction->message->needResponse)
    {
        transaction->message->timeOut = time_us_64();
        printf("Moving outgoing to waiting\n");
        PushList(&messagesWaitingAck, DeleteListElement(&messagesOut, transaction->messageIndex));
    }
    else
    {
        free(DeleteListElement(&messagesOut, transaction->messageIndex));
    }

    if (transaction->handshakeIn[0] == 1)
    {
        Message *message = BufferToMessage(transaction->dataIn, transaction->agreedLength);
        if (message->target == picoIndex)
        {
            if (message->code == NEW_MESSAGE)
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
            else
            {
                if (message->code == ACK)
                {
                    for (int i = 0; i < messagesWaitingAck.count; i++)
                    {
                        Message *check = (Message *)ListGetIndex(&messagesWaitingAck, i);
                        if (check->id = message->id)
                        {
                            printf("Message %d got ack\n", check->id);
                            if (check->callback != NULL)
                            {
                                printf("Calling response callback\n");
                                if (!check->callback(message))
                                {
                                    printf("Acknowledgement was not discarded\n");
                                    // callback did not want to discard
                                    break;
                                }
                            }
                            ReleaseMessageID(check->id);
                            free(DeleteListElement(&messagesWaitingAck, i));
                            break;
                        }
                    }
                }
                else if (message->code == NO_ACK)
                {
                    for (int i = 0; i < messagesWaitingAck.count; i++)
                    {
                        Message *check = (Message *)ListGetIndex(&messagesWaitingAck, i);
                        if (check->id = message->id)
                        {
                            printf("Message %d got noack, re-queueing\n", check->id);
                            PushList(&messagesOut, DeleteListElement(&messagesWaitingAck, i));
                            break;
                        }
                    }
                }
                else
                {
                    printf("Code not recognized\n");
                }
                free(message->data);
                free(message);
            }
        }
        else
        {
            if (picoIndex == 255)
            {
                // If pico missing ID, then check if message is ID assigner
                if (message->type == ID_SET)
                {
                    picoIndex = message->target;
                    printf("Got ID: %d\n", picoIndex);
                    gpio_put(25, true);
                    QueueMessage(NEW_MESSAGE, ID_SET, picoIndex + 1, (uint8_t[0]){}, 0, true);
                    QueueMessageWithID(message->id, ACK, ID_SET, picoIndex - 1, (uint8_t[0]){}, 0, false);
                }
            }
            else
            {
                printf("Moving message from slave to output\n");
                PushList(&messagesOut, message);
            }
        }
    }
    printf("Messages left after send: %d\n", messagesOut.count);

    ClearTransaction(transaction);

    RestartPolling();

    return;
}

/*-------------------------------------------*/
/*----  Left and right IRQ receivers     ----*/
/*                                           */
/*     Triggers message transactions         */
/*-------------------------------------------*/

void RUN_IN_RAM(SPI_LeftIRQ)(uint gpio, uint32_t event_mask)
{
    printf("Received invitation from master\n");
    SPI_Send(false);
}

bool RUN_IN_RAM(SPI_RightIRQ)(__unused struct repeating_timer *t)
{

    if (picoIndex == STORAGE_PICO)
    {
        printf("Pico is storage, changing mode\n");

        spi_inst_t *spi = sd_get_by_num(0)->spi_if_p->spi->hw_inst;

        spi_set_baudrate(spi, COMMUNICATION_BAUD);
        spi_set_format(spi, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    }

    printf("Master sending invitation\n");
    SPI_Send(true);

    for (int i = 0; i < messagesWaitingAck.count; i++)
    {
        Message *message = (Message *)ListGetIndex(&messagesWaitingAck, i);
        if (time_us_64() - message->timeOut > TIMEOUT * 1000)
        {
            printf("Message %d did not get ack before timeout, re-queueing\n", message->id);
            PushList(&messagesOut, DeleteListElement(&messagesWaitingAck, i));
        }
    }
    if (messagesOut.count >= POLL_FAST_THRESHOLD)
    {
        masterSendTimer.delay_us = POLL_INTERVAL_FAST * 1000;
        printf("High message load\n");
    }
    else if (messagesOut.count >= POLL_INTERVAL_MEDIUM)
    {
        masterSendTimer.delay_us = POLL_INTERVAL_MEDIUM * 1000;
        printf("Medium message load\n");
    }
    else
    {
        masterSendTimer.delay_us = POLL_INTERVAL_SLOW * 1000;
        printf("Low message load\n");
    }
    return false;
}

/*-------------------------------------------*/
/*----    Polling Helper Functions       ----*/
/*                                           */
/*    Enables/disables outgoing messages     */
/*-------------------------------------------*/

void RUN_IN_RAM(SuspendPolling)()
{
    printf("Suspending master polling\n");
    cancel_repeating_timer(&masterSendTimer);
}

void RUN_IN_RAM(RestartPolling)()
{
    printf("Restarting master polling\n");
    add_repeating_timer_ms(POLL_INTERVAL_SLOW, SPI_RightIRQ, NULL, &masterSendTimer);
}

/*-------------------------------------------*/
/*----    Initialization Functions       ----*/
/*                                           */
/*    Sets up SPI and timers/interrupts      */
/*-------------------------------------------*/

// These only run once, so they can be stored in flash

void(CheckFirstPico)()
{
    gpio_set_dir(MASTER_CHECK_PIN, false);
    if (gpio_get(MASTER_CHECK_PIN))
    {
        picoIndex = 0;
    }
}

void(InitSPIPort)(SPI_Port *port)
{
    spi_init(port->port, COMMUNICATION_BAUD);
    if (!port->master)
    {
        spi_set_slave(port->port, true);
    }
    gpio_set_function(port->SCK, GPIO_FUNC_SPI);
    gpio_set_function(port->MISO, GPIO_FUNC_SPI);
    gpio_set_function(port->MOSI, GPIO_FUNC_SPI);
    gpio_set_function(port->CS, GPIO_FUNC_SIO);

    if (port->master)
    {
        gpio_set_dir(port->CS, GPIO_OUT);
        gpio_put(port->CS, 1);
    }
    else
    {
        gpio_set_irq_enabled_with_callback(port->CS, GPIO_IRQ_EDGE_FALL, true, SPI_LeftIRQ);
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
    CheckFirstPico();
    SetupSPI();

    if (picoIndex == 0)
    {
        printf("Got ID: %d\n", picoIndex);
        gpio_put(25, true);
        QueueMessage(NEW_MESSAGE, ID_SET, 1, (uint8_t[0]){}, 0, true);
    }
    add_repeating_timer_ms(POLL_INTERVAL_SLOW, SPI_RightIRQ, NULL, &masterSendTimer);
}

#endif