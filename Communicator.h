#ifndef COMMUNICATOR
#define COMMUNICATOR

#include "Common.h"

#define MASTER_CHECK_PIN 0
uint8_t picoIndex = 255;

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
    ID_SET, // set the pico's ID
    OTHER,
} MessageType;

typedef struct
{
    MessageStatus code;
    MessageType type;
    uint8_t source;
    uint8_t target;
    uint16_t id;

    uint8_t *data;

    uint16_t length;

    uint64_t timeOut;
} Message;

#define MESSAGE_HEAD_LENGTH   \
    sizeof(MessageStatus) +   \
        sizeof(MessageType) + \
        sizeof(uint8_t) +     \
        sizeof(uint8_t) +     \
        sizeof(uint16_t)

SPI_Port spiOut = {spi0, 2, 3, 4, 5, true};
SPI_Port spiIn = {spi1, 10, 11, 12, 13, false};

GeneralList messagesIn;
GeneralList messagesWaitingAck;
GeneralList messagesOut;

#define MAX_MESSAGES 8 * 64
uint8_t availableIDs[MAX_MESSAGES / 8];

#define POLL_BUFFER_LENGTH 3

#define POLL_INTERVAL_FAST 50
#define POLL_FAST_THRESHOLD 6

#define POLL_INTERVAL_MEDIUM 100
#define POLL_MEDIUM_THRESHOLD 2

#define POLL_INTERVAL_SLOW 500
#define POLL_SLOW_THRESHOLD 0

#define TIMEOUT 5000

struct repeating_timer masterSendTimer;

uint8_t *CreateBuffer(Message *message, uint16_t bufferLength)
{
    if (bufferLength < message->length + MESSAGE_HEAD_LENGTH)
    {
        printf("ERR: buffer is smaller than required size");
        return NULL;
    }
    uint8_t *buffer = malloc(bufferLength);
    memset(buffer, 0, bufferLength);
    memcpy(buffer, message, MESSAGE_HEAD_LENGTH);
    memcpy(buffer + MESSAGE_HEAD_LENGTH, message->data, message->length);
    return buffer;
}
uint8_t *CreateBufferEmpty(uint16_t length)
{
    uint8_t *buffer = malloc(MESSAGE_HEAD_LENGTH + length);
    memset(buffer, 0, MESSAGE_HEAD_LENGTH + length);
    return buffer;
}

Message *BufferToMessage(uint8_t *buffer, uint16_t length)
{
    Message *out = (Message *)malloc(sizeof(Message));
    out->length = length - MESSAGE_HEAD_LENGTH;
    out->data = malloc(out->length);
    memcpy(out, buffer, MESSAGE_HEAD_LENGTH);
    memcpy(out->data, buffer + MESSAGE_HEAD_LENGTH, out->length);
    return out;
}

// Creates a copy of the data and instantiates a message
void QueueMessageWithID(uint16_t ID, MessageStatus code, MessageType type, uint8_t target, uint8_t *data, uint16_t length)
{
    Message *message = malloc(sizeof(Message));
    message->code = code;
    message->type = type;
    message->source = picoIndex;
    message->target = target;
    message->id = ID;
    message->data = malloc(length);
    memcpy(message->data, data, length);
    message->length = length;

    PushList(&messagesOut, message);
}
// Creates a copy of the data and instantiates a message
void QueueMessage(MessageStatus code, MessageType type, uint8_t target, uint8_t *data, uint16_t length)
{

    uint16_t claimID = 0;
    while (availableIDs[claimID / 8] & (128 >> (claimID % 8)) != 0)
    {
        claimID++;
        if (claimID > MAX_MESSAGES)
        {
            printf("ERR ran out of message IDs\n");
            return;
        }
    }
    availableIDs[claimID / 8] |= (128 >> (claimID % 8));

    QueueMessageWithID(claimID, code, type, target, data, length);
}
void ReleaseMessageID(uint16_t ID)
{
    availableIDs[ID / 8] &= ~(128 >> (ID % 8));
}

void SPI_Send(bool isMaster)
{
    SPI_Port *port = &spiIn;
    if (isMaster)
    {
        port = &spiOut;
    }
    printf("Starting transact\n");

    uint8_t startTransactBufferOut[POLL_BUFFER_LENGTH];
    memset(startTransactBufferOut, 0, POLL_BUFFER_LENGTH);

    Message *message = NULL;
    uint8_t messageIndex = 0;

    // Make sure that pico has been ID'd and that there are outgoing messages
    if (picoIndex != 255 && messagesOut.count > 0)
    {
        while (messageIndex < messagesOut.count)
        {
            Message *checkMessage = (Message *)ListGetIndex(&messagesOut, messageIndex);
            if (checkMessage == NULL)
            {
                free(DeleteListElement(&messagesOut, messageIndex));
                continue;
            }
            // data from right, only send messages that need to go right
            if (isMaster && checkMessage->target > picoIndex)
            {
                message = checkMessage;
                break;
            }
            // Data from left, only send messages that need to go left
            if (!isMaster && checkMessage->target < picoIndex)
            {
                message = checkMessage;
                break;
            }
            messageIndex++;
        }
        if (message != NULL)
        {
            printf("Found message to send: index %d\n", messageIndex);
            startTransactBufferOut[0] = 1; // Needs to message
            startTransactBufferOut[1] = message->length & 0xFF;
            startTransactBufferOut[2] = (message->length >> 8) & 0xFF;
        }
    }

    uint8_t startTransactBufferIn[POLL_BUFFER_LENGTH];
    spi_write_read_blocking(port->port, startTransactBufferOut, startTransactBufferIn, POLL_BUFFER_LENGTH);

    if (startTransactBufferIn[0] == 0 && startTransactBufferOut[0] == 0)
    {
        printf("No messages on either side\n");
        return;
    }

    uint16_t slaveLength = 0;
    uint16_t masterLength = 0;
    if (startTransactBufferIn[0] == 1)
    {
        slaveLength = startTransactBufferIn[1] | ((startTransactBufferIn[2] & 0xFF) << 8);
    }
    if (startTransactBufferOut[0] == 1)
    {
        masterLength = message->length;
    }

    uint16_t agreedLength = max(slaveLength, masterLength);
    printf("Agreed buffer: %d\n", agreedLength);

    uint8_t *bufferOut = NULL;
    if (startTransactBufferOut[0] == 1)
    {
        bufferOut = CreateBuffer(message, agreedLength);
    }
    else
    {
        bufferOut = CreateBufferEmpty(agreedLength);
    }

    uint8_t *bufferIn = CreateBufferEmpty(agreedLength);
    spi_write_read_blocking(port->port, bufferOut, bufferIn, agreedLength);

    if (message->source == picoIndex)
    {
        message->timeOut = time_us_64();
        PushList(&messagesWaitingAck, DeleteListElement(&messagesOut, messageIndex));
    }
    else
    {
        free(DeleteListElement(&messagesOut, messageIndex));
    }
    free(bufferOut);

    if (startTransactBufferIn[0] == 1)
    {
        Message *message = BufferToMessage(bufferIn, agreedLength);
        if (message->target == picoIndex)
        {
            if (message->code == NEW_MESSAGE)
                PushList(&messagesIn, message);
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
                    QueueMessage(NEW_MESSAGE, ID_SET, picoIndex + 1, (uint8_t[0]){}, 0);
                    QueueMessageWithID(message->id, ACK, OTHER, picoIndex - 1, (uint8_t[0]){}, 0);
                }
            }
            else
            {
                PushList(&messagesOut, message);
            }
        }
    }
    free(bufferIn);

    return;
}
/*
Message *SPI_Send(SPI_Port *port, Message *message)
{
    uint8_t *bufferOut = CreateBuffer(message);

    uint8_t *bufferIn = CreateBufferEmpty(message->length);
    spi_write_read_blocking(port->port, bufferOut, bufferIn, message->length);

    bufferOut[SPI_BUFFER_LENGTH - 1] = '\0';
    bufferIn[SPI_BUFFER_LENGTH - 1] = '\0';

    Message *messageOut = (Message *)malloc(sizeof(Message));
    messageOut->data = malloc(strlen(bufferIn) + 1);
    strcpy(messageOut->data, bufferIn);
    return messageOut;
}*/

/*Message *SPI_Read(SPI_Port *port)
{
    if (!spi_is_readable(port->port))
        return NULL;
    uint8_t bufferIn[SPI_BUFFER_LENGTH];
    spi_read_blocking(port->port, 0, bufferIn, SPI_BUFFER_LENGTH);

    bufferIn[SPI_BUFFER_LENGTH - 1] = '\0';

    Message *messageOut = (Message *)malloc(sizeof(Message));
    messageOut->data = malloc(strlen(bufferIn) + 1);
    strcpy(messageOut->data, bufferIn);
    return messageOut;
}*/

void SPI_LeftIRQ(uint gpio, uint32_t event_mask)
{
    printf("Received invitation from master\n");
    SPI_Send(false);
}
bool SPI_RightIRQ(__unused struct repeating_timer *t)
{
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
    return true;
}

void CheckFirstPico()
{
    gpio_set_dir(MASTER_CHECK_PIN, false);
    if (gpio_get(MASTER_CHECK_PIN))
    {
        picoIndex = 0;
    }
}
void InitSPIPort(SPI_Port *port)
{
    spi_init(port->port, 1000 * 1000);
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

void SetupSPI()
{
    if (picoIndex != 0)
    {
        InitSPIPort(&spiIn);
    }
    InitSPIPort(&spiOut);
}

void AddMasterSendTimer(){
    add_repeating_timer_ms(POLL_INTERVAL_SLOW, SPI_RightIRQ, NULL, &masterSendTimer);
}
void SetupComms()
{
    CheckFirstPico();
    SetupSPI();

    if (picoIndex == 0)
    {
        printf("Got ID: %d\n", picoIndex);
        gpio_put(25, true);
        QueueMessage(NEW_MESSAGE, ID_SET, 1, (uint8_t[0]){}, 0);
    }

}

#endif