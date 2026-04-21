#include "uart_battery.h"
#include <global.hpp>

#define STATE_READ 		0xA5
#define STATE_WRITE 	0x5A

#define READ_STATUS 	0x03
#define READ_BATTERY 	0x04
#define READ_VERSION 	0x05

#define WRITE_MOS 		0xE1

// struct BATTERY_STRUCT battery_s;
char battery_data_msg_buffer[128];
int battery_data_msg_len = 0;
char battery_recv_done = 0;
char battery_read_class = 0;

static uint8_t recv_state = 0;

void battery_msg_write_mos(uint8_t mos_ctl)
{
	char temp[128];
	int temp_len;
	char write[2] = {0x00,mos_ctl};

	if(mos_ctl >3 )
		return;

	temp_len = battery_cmd_msg_creat(STATE_WRITE, WRITE_MOS, write, 2, temp);

	Serial1.write(temp, temp_len);
}

void battery_msg_read_status(void)
{
	char temp[128];
	int temp_len;

	temp_len = battery_cmd_msg_creat(STATE_READ, READ_STATUS, NULL, 0, temp);
	// printf("send %d: ",temp_len);
	// show_hex((uint8_t *)temp, temp_len);
	// printf("\r\n");
	Serial1.write(temp, temp_len);
}

void battery_msg_receive_protocol(void)
{
	char ack = 1;

	if (battery_recv_done == 1)
	{
		switch (battery_read_class)
		{
		case READ_STATUS:
			
			sys.battery_s.voltage = (uint16_t)((battery_data_msg_buffer[0] << 8) | battery_data_msg_buffer[1]);//10mV
			sys.battery_s.current = (int16_t)((battery_data_msg_buffer[2] << 8) | battery_data_msg_buffer[3]);//10mA
			sys.battery_s.surplus_capacity = (uint16_t)((battery_data_msg_buffer[4] << 8) | battery_data_msg_buffer[5]);//10mAh
			sys.battery_s.cycle_count = (uint16_t)((battery_data_msg_buffer[8] << 8) | battery_data_msg_buffer[9]);
			sys.battery_s.protection_status = (uint16_t)((battery_data_msg_buffer[16] << 8) | battery_data_msg_buffer[17]);
			sys.battery_s.capacity = battery_data_msg_buffer[19];

			sys.bat_msg_last_ms = millis();

			// Serial.printf("%d %d %d %d %d %d\r\n",
			// sys.battery_s.voltage,
			// sys.battery_s.current,
			// sys.battery_s.surplus_capacity,
			// sys.battery_s.cycle_count,
			// sys.battery_s.protection_status,
			// sys.battery_s.capacity
			// );

			break;
		case READ_BATTERY:

			break;
		case READ_VERSION:

			break;
		case WRITE_MOS:
			//Serial.println("recv ctrl mos ack");
			break;

		default:
			break;
		}

		battery_recv_done = 0;
	}
}

int battery_msg_receive(char *buf, int len)
{
	static int receive_msg_flag = 0;

	static uint16_t check_msg = 0;

	char isSuccess = 0;
	int i = 0;

	for (; i < len; i++)
	{
		if (receive_msg_flag == 0 && buf[i] == 0xDD)
		{

			receive_msg_flag = 1;
		}
		else if (receive_msg_flag == 1 && (buf[i] == READ_STATUS || buf[i] == READ_BATTERY || buf[i] == READ_VERSION))
		{
			battery_read_class = buf[i];
			battery_data_msg_len = 0;
			check_msg = 0;
			receive_msg_flag = 2;
		}
		else if (receive_msg_flag == 2)
		{
			recv_state = buf[i];
			check_msg += buf[i];
			receive_msg_flag = 3;
		}
		else if (receive_msg_flag == 3)
		{
			battery_data_msg_len = buf[i];
			receive_msg_flag = 4;
			check_msg += buf[i];
		}
		else if ((receive_msg_flag >= 4) && (receive_msg_flag < (battery_data_msg_len + 4)))
		{
			battery_data_msg_buffer[receive_msg_flag - 4] = buf[i];
			receive_msg_flag++;
			check_msg += buf[i];
		}
		else if ((receive_msg_flag == (battery_data_msg_len + 4)) && ((char)((~check_msg + 1) >> 8) == buf[i]))
		{
			receive_msg_flag = battery_data_msg_len + 5;
		}
		else if ((receive_msg_flag == (battery_data_msg_len + 5)) && ((char)((~check_msg + 1) >> 0) == buf[i]))
		{
			isSuccess = 1;
			battery_recv_done = 1;
			receive_msg_flag = 0;

			// show_hex((uint8_t *)battery_data_msg_buffer,battery_data_msg_len);
			battery_msg_receive_protocol();
		}
		else if (buf[i] == 0xDD)
		{
			receive_msg_flag = 1;
		}
		else
		{
			receive_msg_flag = 0;
		}
	}

	return isSuccess;
}

int battery_cmd_msg_creat(char state, char cmd, char *in_buf, int len, char *out_buf)
{
	uint16_t check_sum = 0;
	int i = 0;

	out_buf[0] = 0xDD;
	out_buf[1] = state;
	out_buf[2] = cmd;
	out_buf[3] = len;

	// memcpy(out_buf+4, in_buf, len);

	for (i = 0; i < len; i++)
	{
		out_buf[4 + i] = in_buf[i];
	}

	for (i = 2; i < (len + 2 + 2); i++)
	{
		check_sum += out_buf[i];
	}
	check_sum = ~check_sum + 1;

	out_buf[4 + len] = (char)(check_sum >> 8);
	out_buf[5 + len] = (char)(check_sum >> 0);
	out_buf[6 + len] = 0x77;

	return len + 7;
}