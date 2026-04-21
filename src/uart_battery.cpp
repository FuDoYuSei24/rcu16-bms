#include "uart_battery.h"

#define STATE_READ 		0xA5
#define STATE_WRITE 	0x5A

#define READ_STATUS 	0x03
#define READ_BATTERY 	0x04
#define READ_VERSION 	0x05

#define WRITE_MOS 		0xE1

char battery_data_msg_buffer[128];
int battery_data_msg_len = 0;
char battery_recv_done = 0;
char battery_read_class = 0;

static uint8_t battery_status_code = 0;

//读取大端格式的16位无符号整数
static uint16_t read_u16_be(const char *buf, int idx)
{
	return (uint16_t)(((uint8_t)buf[idx] << 8) | (uint8_t)buf[idx + 1]);
}

//读取大端格式的16位有符号整数
static int16_t read_i16_be(const char *buf, int idx)
{
	return (int16_t)read_u16_be(buf, idx);
}

//创建发送给电池的命令消息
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

//发送读取电池状态的命令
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

//处理接收到的电池消息，根据消息类型解析数据并打印
void battery_msg_receive_protocol(void)
{
	if (battery_recv_done == 1)
	{
		switch (battery_read_class)
		{
		case READ_STATUS:
		    //如果状态帧长度足够且状态码为0x00，解析电池状态数据，包括电压、电流、剩余容量、循环次数、保护状态和SOC等信息
			if (battery_data_msg_len >= 20 && battery_status_code == 0x00)
			{
				uint16_t voltage_10mv = read_u16_be(battery_data_msg_buffer, 0);
				int16_t current_10ma = read_i16_be(battery_data_msg_buffer, 2);
				uint16_t remain_10mah = read_u16_be(battery_data_msg_buffer, 4);
				uint16_t cycle_count = read_u16_be(battery_data_msg_buffer, 8);
				uint16_t protect_status = read_u16_be(battery_data_msg_buffer, 16);
				uint8_t soc = (uint8_t)battery_data_msg_buffer[19];
				uint8_t temp_count = 0;
				int16_t mos_temp_dc = 0;
				int16_t t1_temp_dc = 0;
				int16_t t2_temp_dc = 0;

				//如果状态帧中包含温度数据，根据温度计数解析MOS管温度、T1温度和T2温度，并打印完整的电池状态信息
				if (battery_data_msg_len >= 23)
				{
					temp_count = (uint8_t)battery_data_msg_buffer[22];
					if (battery_data_msg_len >= (int)(23 + temp_count * 2))
					{
						if (temp_count >= 1)//如果包含至少一个温度数据，解析MOS管温度
						{
							mos_temp_dc = (int16_t)read_u16_be(battery_data_msg_buffer, 23) - 2731;
						}
						if (temp_count >= 2)//如果包含至少两个温度数据，解析T1温度
						{
							t1_temp_dc = (int16_t)read_u16_be(battery_data_msg_buffer, 25) - 2731;
						}
						if (temp_count >= 3)//如果包含至少三个温度数据，解析T2温度
						{
							t2_temp_dc = (int16_t)read_u16_be(battery_data_msg_buffer, 27) - 2731;
						}
					}
				}

				Serial.printf(
					"BMS: V=%u(10mV) I=%d(10mA) Rem=%u(10mAh) Cycle=%u Protect=0x%04X SOC=%u%% TempN=%u MOS=%d.%dC T1=%d.%dC T2=%d.%dC\r\n",
					voltage_10mv,
					current_10ma,
					remain_10mah,
					cycle_count,
					protect_status,
					soc,
					temp_count,
					mos_temp_dc / 10, abs(mos_temp_dc % 10),
					t1_temp_dc / 10, abs(t1_temp_dc % 10),
					t2_temp_dc / 10, abs(t2_temp_dc % 10));
			}
			else
			{
				Serial.printf("BMS status frame invalid: code=0x%02X len=%d\r\n", battery_status_code, battery_data_msg_len);
			}
			break;
		case READ_BATTERY:
			Serial.printf("BMS battery frame len=%d\r\n", battery_data_msg_len);
			break;
		case READ_VERSION:
			Serial.printf("BMS version frame len=%d\r\n", battery_data_msg_len);
			break;
		case WRITE_MOS:
			Serial.printf("BMS write mos ack, code=0x%02X\r\n", battery_status_code);
			break;

		default:
			break;
		}

		battery_recv_done = 0;
	}
}

//接收并解析电池消息，使用状态机方式处理消息的不同阶段，包括等待帧头、读取命令类型、读取状态码、读取数据长度、读取数据内容、读取校验和等步骤，并在接收完整有效的消息后调用协议处理函数
int battery_msg_receive(char *buf, int len)
{
	static uint8_t state = 0;
	static uint8_t data_idx = 0;
	static uint16_t checksum_sum = 0;
	static uint8_t checksum_hi = 0;
	char is_success = 0;

	for (int i = 0; i < len; i++)
	{
		uint8_t b = (uint8_t)buf[i];

		switch (state)
		{
		case 0:
			if (b == 0xDD)//帧头
			{
				state = 1;
			}
			break;

		case 1:
			if (b == READ_STATUS || b == READ_BATTERY || b == READ_VERSION || b == WRITE_MOS)
			{
				battery_read_class = b;
				checksum_sum = 0;
				state = 2;
			}
			else
			{
				state = (b == 0xDD) ? 1 : 0;
			}
			break;

		case 2:
			battery_status_code = b;
			checksum_sum += b;
			state = 3;
			break;

		case 3:
			battery_data_msg_len = b;
			checksum_sum += b;
			data_idx = 0;
			if (battery_data_msg_len > (int)sizeof(battery_data_msg_buffer))
			{
				state = 0;
			}
			else if (battery_data_msg_len == 0)
			{
				state = 5;
			}
			else
			{
				state = 4;
			}
			break;

		case 4:
			battery_data_msg_buffer[data_idx++] = (char)b;
			checksum_sum += b;
			if (data_idx >= battery_data_msg_len)
			{
				state = 5;
			}
			break;

		case 5:
			checksum_hi = b;
			state = 6;
			break;

		case 6:
		{
			uint16_t checksum = (uint16_t)(((uint16_t)checksum_hi << 8) | b);
			uint16_t expected = (uint16_t)(~checksum_sum + 1);
			state = (checksum == expected) ? 7 : 0;
			break;
		}

		case 7:
			if (b == 0x77)//帧尾
			{
				battery_recv_done = 1;
				is_success = 1;
				battery_msg_receive_protocol();
			}
			state = 0;
			break;
		}
	}

	return is_success;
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