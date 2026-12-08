/*
 * uart_link.c —— 上位机串口（Hi3861 板端）
 * UART0 被系统日志和烧录占用，上位机指令走 UART1：GPIO0=TXD，GPIO1=RXD。
 */
#include <string.h>
#include "iot_uart.h"
#include "iot_gpio.h"
#include "hi_io.h"
#include "agri_config.h"
#include "uart_link.h"

static LineAssembler g_la;

void UartLinkInit(void)
{
    IotUartAttribute attr = {
        .baudRate = AGRI_UART_BAUD,
        .dataBits = IOT_UART_DATA_BIT_8,
        .stopBits = IOT_UART_STOP_BIT_1,
        .parity = IOT_UART_PARITY_NONE,
        .rxBlock = IOT_UART_BLOCK_STATE_BLOCK,     /* 没数据时任务挂起，不占 CPU */
        .txBlock = IOT_UART_BLOCK_STATE_BLOCK,
        .pad = 0,
    };
    IoTGpioInit(0);
    hi_io_set_func(HI_IO_NAME_GPIO_0, HI_IO_FUNC_GPIO_0_UART1_TXD);
    IoTGpioInit(1);
    hi_io_set_func(HI_IO_NAME_GPIO_1, HI_IO_FUNC_GPIO_1_UART1_RXD);
    (void)IoTUartInit(AGRI_UART_ID, &attr);
    LineAssemblerReset(&g_la);
}

int UartLinkReadLine(char *line, size_t n)
{
    unsigned char ch;
    for (;;) {
        if (IoTUartRead(AGRI_UART_ID, &ch, 1) == 1) {
            if (LineAssemblerFeed(&g_la, (char)ch, line, n)) {
                return (int)strlen(line);
            }
        }
    }
}

void UartLinkWrite(const char *text)
{
    (void)IoTUartWrite(AGRI_UART_ID, (const unsigned char *)text, (unsigned int)strlen(text));
}
