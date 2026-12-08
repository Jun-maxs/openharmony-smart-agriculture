/*
 * line_assembler.c —— 串口字节流按行切分（与硬件无关）
 * 上位机可能用 \r\n、\n 或 \r 结尾，三种都认；空行忽略；超过缓冲区的行整行丢弃。
 */
#include <string.h>
#include "uart_link.h"

void LineAssemblerReset(LineAssembler *la)
{
    la->len = 0;
    la->overflow = 0;
}

int LineAssemblerFeed(LineAssembler *la, char ch, char *out, size_t n)
{
    if (ch == '\r' || ch == '\n') {
        int ready = (la->len > 0 && !la->overflow);
        if (ready) {
            size_t len = la->len < n - 1 ? la->len : n - 1;
            memcpy(out, la->buf, len);
            out[len] = '\0';
        }
        LineAssemblerReset(la);
        return ready;
    }
    if (la->len < sizeof(la->buf) - 1) {
        la->buf[la->len++] = ch;
    } else {
        la->overflow = 1;    /* 行太长：继续吞字节直到行尾，然后整行丢弃 */
    }
    return 0;
}
