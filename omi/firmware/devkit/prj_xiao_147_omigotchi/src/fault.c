/*
 * Fatal errors must be visible without a debugger: blink the red LED quickly
 * for about 5 seconds, then restart and report the error on the USB console.
 */

#include "fault.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/fatal.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>

#define FAULT_MAGIC 0x0FA17ED0u

static const struct gpio_dt_spec red_led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

/* Not cleared at boot, so it survives the restart */
static __noinit struct {
	uint32_t magic;
	uint32_t reason;
	uint32_t pc;
	uint32_t lr;
} last_fault;

static bool have_fault;
static uint32_t fault_reason, fault_pc, fault_lr;

void k_sys_fatal_error_handler(unsigned int reason, const struct arch_esf *esf)
{
	(void)irq_lock();

	last_fault.reason = reason;
	last_fault.pc = esf ? esf->basic.pc : 0;
	last_fault.lr = esf ? esf->basic.lr : 0;
	last_fault.magic = FAULT_MAGIC;

	(void)gpio_pin_configure_dt(&red_led, GPIO_OUTPUT_INACTIVE);
	for (int i = 0; i < 100; i++) {
		(void)gpio_pin_toggle_dt(&red_led);
		k_busy_wait(50 * USEC_PER_MSEC);
	}

	sys_reboot(SYS_REBOOT_COLD);
	CODE_UNREACHABLE;
}

void fault_init(void)
{
	if (last_fault.magic == FAULT_MAGIC) {
		have_fault = true;
		fault_reason = last_fault.reason;
		fault_pc = last_fault.pc;
		fault_lr = last_fault.lr;
	}
	last_fault.magic = 0;
}

void fault_report(void)
{
	if (have_fault) {
		printk("PREVIOUS CRASH: reason=%u pc=0x%08x lr=0x%08x\n",
		       fault_reason, fault_pc, fault_lr);
	}
}
