#include <Arduino.h>

void battery_msg_write_mos(uint8_t mos_ctl);
void battery_msg_read_status(void);
void battery_msg_receive_protocol(void);
int battery_msg_receive(char *buf, int len);
int battery_cmd_msg_creat(char state, char cmd, char *in_buf, int len, char *out_buf);
