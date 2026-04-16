#include <errno.h>
#include <stdio.h>

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/lora.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

#define LORA_NODE DT_ALIAS(lora0)
#define TX_LED_NODE DT_ALIAS(tx_led)
#define RX_LED_NODE DT_ALIAS(rx_led)

BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(LORA_NODE),
	     "Device tree alias lora0 is required");
BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(TX_LED_NODE),
	     "Device tree alias tx-led is required");
BUILD_ASSERT(DT_NODE_HAS_STATUS_OKAY(RX_LED_NODE),
	     "Device tree alias rx-led is required");

#define APP_LORA_FREQUENCY_HZ 470000000U
#define APP_LORA_BANDWIDTH BW_125_KHZ
#define APP_LORA_SPREADING_FACTOR SF_9
#define APP_LORA_CODING_RATE CR_4_5
#define APP_LORA_PREAMBLE_LEN 8U
#define APP_LORA_TX_POWER_DBM 14
#define APP_SEND_INTERVAL K_SECONDS(5)
#define APP_LED_PULSE_TIME K_MSEC(1000)
#define APP_MAX_PAYLOAD_LEN 255
#define APP_CW_DURATION_SECONDS 10U

#define APP_MODE_TX 1
#define APP_MODE_RX 2
#define APP_MODE_CW 3
#define APP_MODE APP_MODE_RX

#if (APP_MODE != APP_MODE_TX) && (APP_MODE != APP_MODE_RX) && (APP_MODE != APP_MODE_CW)
#error "APP_MODE must be APP_MODE_TX, APP_MODE_RX or APP_MODE_CW"
#endif

static const struct device *const lora_dev = DEVICE_DT_GET(LORA_NODE);
static const struct gpio_dt_spec tx_led = GPIO_DT_SPEC_GET(TX_LED_NODE, gpios);
static const struct gpio_dt_spec rx_led = GPIO_DT_SPEC_GET(RX_LED_NODE, gpios);

static struct k_work_delayable tx_led_off_work;
static struct k_work_delayable rx_led_off_work;

static void led_off_work_handler(struct k_work *work)
{
	struct k_work_delayable *delayable = k_work_delayable_from_work(work);

	if (delayable == &tx_led_off_work) {
		gpio_pin_set_dt(&tx_led, 0);
	} else if (delayable == &rx_led_off_work) {
		gpio_pin_set_dt(&rx_led, 0);
	}
}

#if (APP_MODE == APP_MODE_TX) || (APP_MODE == APP_MODE_RX)
static void pulse_led(const struct gpio_dt_spec *led, struct k_work_delayable *off_work)
{
	gpio_pin_set_dt(led, 1);
	k_work_reschedule(off_work, APP_LED_PULSE_TIME);
}
#endif

#if (APP_MODE == APP_MODE_CW)
static void set_led(const struct gpio_dt_spec *led, int value)
{
	gpio_pin_set_dt(led, value);
}
#endif

static int configure_led(const struct gpio_dt_spec *led)
{
	if (!gpio_is_ready_dt(led)) {
		LOG_ERR("GPIO controller for pin %d is not ready", led->pin);
		return -ENODEV;
	}

	return gpio_pin_configure_dt(led, GPIO_OUTPUT_INACTIVE);
}

#if (APP_MODE == APP_MODE_TX) || (APP_MODE == APP_MODE_RX)
static int configure_lora(bool tx_mode)
{
	struct lora_modem_config config = {
		.frequency = APP_LORA_FREQUENCY_HZ,
		.bandwidth = APP_LORA_BANDWIDTH,
		.datarate = APP_LORA_SPREADING_FACTOR,
		.preamble_len = APP_LORA_PREAMBLE_LEN,
		.coding_rate = APP_LORA_CODING_RATE,
		.iq_inverted = false,
		.public_network = false,
		.tx_power = APP_LORA_TX_POWER_DBM,
		.tx = tx_mode,
	};

	return lora_config(lora_dev, &config);
}
#endif

#if (APP_MODE == APP_MODE_RX)
static void lora_receive_cb(const struct device *dev, uint8_t *data, uint16_t size,
			    int16_t rssi, int8_t snr, void *user_data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);

	pulse_led(&rx_led, &rx_led_off_work);
	LOG_INF("RX %u bytes, RSSI %d dBm, SNR %d dB", size, rssi, snr);
	LOG_HEXDUMP_INF(data, size, "RX payload");
}
#endif

static int app_init(void)
{
	int ret;

	if (!device_is_ready(lora_dev)) {
		LOG_ERR("LoRa device %s is not ready", lora_dev->name);
		return -ENODEV;
	}

	ret = configure_led(&tx_led);
	if (ret < 0) {
		LOG_ERR("TX LED init failed: %d", ret);
		return ret;
	}

	ret = configure_led(&rx_led);
	if (ret < 0) {
		LOG_ERR("RX LED init failed: %d", ret);
		return ret;
	}

	k_work_init_delayable(&tx_led_off_work, led_off_work_handler);
	k_work_init_delayable(&rx_led_off_work, led_off_work_handler);

	return 0;
}

#if (APP_MODE == APP_MODE_TX)
static int run_tx_mode(void)
{
	uint32_t counter = 0;
	int ret;

	ret = configure_lora(true);
	if (ret < 0) {
		LOG_ERR("LoRa TX config failed: %d", ret);
		return ret;
	}

	LOG_INF("Mode: TX");
	LOG_INF("Frequency: %u Hz", APP_LORA_FREQUENCY_HZ);

	while (1) {
		char payload[APP_MAX_PAYLOAD_LEN];
		int payload_len;

		payload_len = snprintk(payload, sizeof(payload),
				       "9151->LLCC68 packet %lu",
				       (unsigned long)counter++);
		if (payload_len < 0 || payload_len >= sizeof(payload)) {
			LOG_ERR("Payload formatting failed");
			return -EINVAL;
		}

		ret = lora_send(lora_dev, (uint8_t *)payload, payload_len);
		if (ret < 0) {
			LOG_ERR("LoRa send failed: %d", ret);
		} else {
			pulse_led(&tx_led, &tx_led_off_work);
			LOG_INF("TX %d bytes: %s", payload_len, payload);
		}

		k_sleep(APP_SEND_INTERVAL);
	}
}
#endif

#if (APP_MODE == APP_MODE_RX)
static int run_rx_mode(void)
{
	int ret;

	ret = configure_lora(false);
	if (ret < 0) {
		LOG_ERR("LoRa RX config failed: %d", ret);
		return ret;
	}

	ret = lora_recv_async(lora_dev, lora_receive_cb, NULL);
	if (ret < 0) {
		LOG_ERR("Failed to start RX: %d", ret);
		return ret;
	}

	LOG_INF("Mode: RX");
	LOG_INF("Frequency: %u Hz", APP_LORA_FREQUENCY_HZ);

	while (1) {
		k_sleep(K_FOREVER);
	}
}
#endif

#if (APP_MODE == APP_MODE_CW)
static int run_cw_mode(void)
{
	int ret;

	LOG_INF("Mode: CW");
	LOG_INF("Frequency: %u Hz, Power: %d dBm, Duration: %u s",
		APP_LORA_FREQUENCY_HZ, APP_LORA_TX_POWER_DBM, APP_CW_DURATION_SECONDS);

	set_led(&tx_led, 1);
	ret = lora_test_cw(lora_dev, APP_LORA_FREQUENCY_HZ, APP_LORA_TX_POWER_DBM,
			   APP_CW_DURATION_SECONDS);
	if (ret < 0) {
		set_led(&tx_led, 0);
		LOG_ERR("LoRa test CW failed: %d", ret);
		return ret;
	}

	LOG_INF("CW started");

	while (1) {
		k_sleep(K_FOREVER);
	}
}
#endif

int main(void)
{
	int ret;

	ret = app_init();
	if (ret < 0)
	{
		return 0;
	}

	LOG_INF("LLCC68 example started");
	LOG_INF("TX switch on P0.08 is driven by the SX126x driver");

#if (APP_MODE == APP_MODE_TX)
	ret = run_tx_mode();
#elif (APP_MODE == APP_MODE_RX)
	ret = run_rx_mode();
#else
	ret = run_cw_mode();
#endif

	if (ret < 0) {
		LOG_ERR("Application stopped: %d", ret);
	}

	return 0;
}
