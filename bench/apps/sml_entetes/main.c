/* En-têtes de include/dingoo : ceux qui ne se compilaient pas seuls (un fichier chacun, en C et en C++), et les macros de jz4740.h
 * qui ne se compilaient pas ou se trompaient de bit. Les registres sont de simples cases de mémoire, leurs bits viennent du manuel.
 * Avec le SDK d'avant, cet essai ne se compile pas. */
#include "bench.h"
#include <stdio.h>
#include <dingoo/jz4740.h>
static char line[160];
extern int audio_c(void), audio_cpp(void), entry_c(void), fsys_c(void), fsys_cpp(void), fastmem_cpp(void), fastblit_cpp(void);

static void check(const char* name, u32 got, u32 want) {
	if(got == want)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %08x, attendu %08x)\n", name, (unsigned)got, (unsigned)want);
	out(2, line);
}

static void headers(void) {
	check("audio.h seul, C", audio_c(), 48030);
	check("audio.h seul, C++", audio_cpp(), 48030);
	check("entry.h seul, C", entry_c(), 2);
	check("fsys.h seul, C", fsys_c(), 1);
	check("fsys.h seul, C++", fsys_cpp(), 1);
	check("fastmem.h seul, C++ : valeurs fausses", fastmem_cpp(), 0);
	check("fastblit.h seul, C++ : pixels faux", fastblit_cpp(), 0);
}

static void lcd_and_clocks(void) {
	int lv;
	REG_CPM_SCR = 0xFFFFFFFF;
	__cpm_suspend_usbphy();
	check("__cpm_suspend_usbphy() met SPENDN a 0", REG_CPM_SCR, 0xFFFFFFBF);
	REG_LCD_HSYNC = 0x00120345;
	check("__lcd_hsync_get_hpe()", __lcd_hsync_get_hpe(), 0x345);
	check("LCD_CFG_PDW_MASK", LCD_CFG_PDW_MASK, 0x30);
	check("LCD_VSYNC_VPE_MASK", LCD_VSYNC_VPE_MASK, 0xFFFF);
	__msc_calc_slow_clk_divisor(1, lv);
	check("__msc_calc_slow_clk_divisor()", lv > 0, 1);
}

static void uart(void) {
	REG8(UART0_FCR) = 0;
	__uart_enable();
	check("__uart_enable()", REG8(UART0_FCR), 0x11);
	__uart_set_8n1();
	check("__uart_set_8n1()", REG8(UART0_LCR), 0x03);
	__uart_set_baud(12000000, 9600 * 2);
	check("__uart_set_baud(12000000, 9600 * 2)", REG8(UART0_DLHR) << 8 | REG8(UART0_DLLR), 39);
	check("   LCR", REG8(UART0_LCR), 0x03);
	__uart_set_baud(12000000, 1200);
	check("__uart_set_baud(12000000, 1200)", REG8(UART0_DLHR) << 8 | REG8(UART0_DLLR), 625);
	REG8(UART0_IER) = 0;
	__uart_enable_receive_irq();
	check("__uart_enable_receive_irq()", REG8(UART0_IER), 0x15);
	__uart_disable_receive_irq();
	check("__uart_disable_receive_irq()", REG8(UART0_IER), 0);
	REG8(UART0_LSR) = 0x60;
	check("__uart_transmit_end()", __uart_transmit_end() && !__uart_receive_ready(), 1);
}

static void rtc(void) {
	REG_RTC_RCR = 1 << 7 | 1 << 6;
	check("__rtc_get_1Hz_flag()", __rtc_get_1Hz_flag(), 1);
	check("__rtc_get_alarm_flag()", __rtc_get_alarm_flag(), 0);
	REG_RTC_RCR = 1 << 7 | 1 << 4;
	check("__rtc_get_1Hz_flag(), bit a 0", __rtc_get_1Hz_flag(), 0);
	check("__rtc_get_alarm_flag(), bit a 1", __rtc_get_alarm_flag(), 1);
	__rtc_set_second(123456);
	check("__rtc_get_second()", __rtc_get_second(), 123456);
	REG_RTC_RGR = 0x7FFF;
	__rtc_set_adjc_val(0x123);
	check("__rtc_set_adjc_val(0x123)", REG_RTC_RGR, 0x01237FFF);
	check("__rtc_get_adjc_val()", __rtc_get_adjc_val(), 0x123);
	check("__rtc_get_nc1Hz_val()", __rtc_get_nc1Hz_val(), 0x7FFF);
	__rtc_lock_RGR();
	check("__rtc_RGR_is_locked()", __rtc_RGR_is_locked(), 1);
	REG_RTC_HWRSR = 1 << 5 | 1 << 1;
	check("__rtc_status_*()", __rtc_status_hib_reset_occur() << 3 | __rtc_status_ppr_reset_occur() << 2 |
	                              __rtc_status_wakeup_pin_waken_up() << 1 | __rtc_status_alarm_waken_up(), 10);
}

static void others(void) {
	REG_SSI_CR1 = 0;
	__ssi_set_spi_clock_phase(1);
	check("__ssi_set_spi_clock_phase(1), bit 1", REG_SSI_CR1, 2);
	__ssi_set_spi_clock_polarity(1);
	check("__ssi_set_spi_clock_polarity(1), bit 0", REG_SSI_CR1, 3);
	__ssi_set_spi_clock_phase(0);
	check("__ssi_set_spi_clock_phase(0)", REG_SSI_CR1, 1);
	REG_MSC_CMDAT = 0;
	__msc_set_cmdat_write();
	__msc_set_cmdat_res_format(MSC_CMDAT_RESPONSE_R2);
	check("__msc_set_cmdat_write() et _res_format(R2)", REG_MSC_CMDAT, 0x12);
	__msc_set_cmdat_read();
	check("__msc_set_cmdat_read()", REG_MSC_CMDAT, 0x02);
	REG_DMAC_DCMD(3) = 0x000F0001;
	__dmac_channel_set_rdil(3, 5);
	check("__dmac_channel_set_rdil(3, 5)", REG_DMAC_DCMD(3), 0x00050001);
}

int main(void) {
	headers();
	lcd_and_clocks();
	uart();
	rtc();
	others();
	return 0;
}
