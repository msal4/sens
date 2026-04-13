// datasheet https://sensirion.com/media/documents/E0F04247/631EF271/CD_DS_SCD40_SCD41_Datasheet_D1.pdf

#include <stdio.h>
#include <unistd.h>
#include <linux/i2c-dev.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <signal.h>
#include <time.h>

#define WAKE_UP ((uint8_t[]){0x36, 0xf6})
#define POWER_DOWN ((uint8_t[]){0x36, 0xe0})

#define GET_SERIAL_NUMBER ((uint8_t[]){0x36, 0x82})

#define MEASURE_SINGLE_SHOT ((uint8_t[]){0x21, 0x9d})

#define START_LOW_POWER_PERIODIC_MEASUREMENT ((uint8_t[]){0x21, 0xac})
#define READ_MEASUREMENT ((uint8_t[]){0xec, 0x05})
#define STOP_PERIODIC_MEASUREMENT ((uint8_t[]){0x3f, 0x86})

#define GET_DATA_READY_STATUS ((uint8_t[]){0xe4, 0xb8})

#define CRC8_POLYNOMIAL 0x31
#define CRC8_INIT 0xFF

#define WORD_SIZE 2

uint8_t generate_crc(const uint8_t* data, uint16_t count)
{
	uint16_t current_byte;
	uint8_t crc = CRC8_INIT;
	uint8_t crc_bit;
	/* calculates 8-Bit checksum with given polynomial */
	for (current_byte = 0; current_byte < count; ++current_byte) {
		crc ^= (data[current_byte]);
		for (crc_bit = 8; crc_bit > 0; --crc_bit) {
			if (crc & 0x80)
				crc = (crc << 1) ^ CRC8_POLYNOMIAL;
			else
				crc = (crc << 1);
		}
	}
	return crc;
}

void fail(const char *msg)
{
	perror(msg);
	exit(1);
}

int check_crc(uint8_t *data, uint8_t word_count)
{
	int section_size = (WORD_SIZE + 1 /* crc */); // always 3

	for (int i = 0; i < word_count; i++)
	{
		int word_index = i * section_size;
		int crc_index = word_index + WORD_SIZE;
		uint8_t crc = generate_crc(&data[word_index], WORD_SIZE);
		if (crc != data[crc_index] /* actual crc */)
		{
			fprintf(stderr, "crc check failed\n");
			return 0;
		}
	}

	return 1;
}

int file; // set in main

int read_data(uint8_t *buf, int word_count)
{
	if (read(file, buf, word_count * 3) != word_count * 3)
	{
		perror("reading sensor data");
		return 0;
	}
	return check_crc(buf, word_count);
}

static volatile sig_atomic_t running = 1;

static void on_signal(int sig) {
	(void)sig;
	running = 0;
}

int main(void)
{
	int adapter_nr = 0; // might be different on other boards (im working with orange pi 3) or dynamically determined.
	char filename[20];
	uint8_t data[9];

	struct sigaction sa = {0};
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);

	snprintf(filename, sizeof(filename), "/dev/i2c-%d", adapter_nr);

	file = open(filename, O_RDWR);

	if (file < 0) fail("open i2c dev file");

	int addr = 0x62; // CO2 sensor i2c address `i2cdetect $adapter_nr`

	if (ioctl(file, I2C_SLAVE, addr) < 0) fail("ioctl i2c slave");

	// doing this only to verify that we're up and running
	// if (write(file, GET_SERIAL_NUMBER, 2) < 0) fail("get serial number");
	// usleep(5000);
	// @datasheet serial number = word[0] << 32 | word[1] << 16 | word[2]
	// read_data(data, 3 /* word count: word = 2 * 8 */);

	if (write(file, START_LOW_POWER_PERIODIC_MEASUREMENT, 2) < 0) fail("start periodic measurement");

	// if we wanna print the serial number idk if im reading it correctly even
	// long unsigned int _serial_number = (((long unsigned int)data[0] << 8 | data[1]) /* word[0] */ << 32 | ((data[3] << 8) | data[4]) /* word[1] */ << 16 | (data[6] << 8 | data[7]) /* word[2] */); // not used currently

	for (;running;)
	{
		if (write(file, GET_DATA_READY_STATUS, 2) < 0)
		{
			perror("start periodic measurement");
			break;
		}
		read_data(data, 1);
		uint16_t word = (data[0] << 8) | data[1];
		if ((word & 0x07FF) == 0 /* @datasheet least significat 11 bits */)
		{
			sleep(1);
			continue; // not ready
		}

		if (write(file, READ_MEASUREMENT, 2) < 0) fail("read measurement");
		sleep(1);

		if (!read_data(data, 3)) break;

		unsigned int co2 = data[0] << 8 | data[1]; // word[0]
		uint16_t tempr = (data[3] << 8) | data[4]; // word[1]
		float tempr_celsius = -45 + 175 * tempr / ((1 << 16) - 1.0f);
		uint16_t humidity = (data[6] << 8) | data[7]; // word[2]
		humidity = 100.0f * humidity  / 65536.0f;

		time_t now = time(NULL);
		printf("%ld,%u,%f,%u\n", now, co2, tempr_celsius, humidity);
		fflush(stdout);
		sleep(45);
	}

	if (write(file, STOP_PERIODIC_MEASUREMENT, 2) < 0) fail("stop periodic measurement");
	usleep(5000);
	close(file);

	return 1; // should never exit in theory
}
