/*
 * uart_link.h —— 与上位机的串口链路（UART1，115200 8N1）
 */
#ifndef UART_LINK_H
#define UART_LINK_H

#include <stddef.h>

#define UART_LINE_MAX 64

void UartLinkInit(void);
/* 阻塞读取一行（去掉 \r\n），返回长度；超长的行会被截断并丢弃剩余部分 */
int  UartLinkReadLine(char *line, size_t n);
void UartLinkWrite(const char *text);

/* 按字节拼行的状态机，与硬件无关，便于单元测试 */
typedef struct {
    char   buf[UART_LINE_MAX];
    size_t len;
    int    overflow;
} LineAssembler;

void LineAssemblerReset(LineAssembler *la);
/* 送入一个字节；凑满一行时返回 1，并把整行拷到 out */
int  LineAssemblerFeed(LineAssembler *la, char ch, char *out, size_t n);

#endif /* UART_LINK_H */
