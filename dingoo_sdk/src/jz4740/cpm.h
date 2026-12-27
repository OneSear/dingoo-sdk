#ifndef __jz4740_cpm_h__
#define __jz4740_cpm_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

// These registers only support 32-bit accesses: read them whole into a variable with mask, change the fields of the
// variable, then write mask back.

typedef union {
	struct {
		unsigned int cdiv   : 4;
		unsigned int hdiv   : 4;
		unsigned int pdiv   : 4;
		unsigned int mdiv   : 4;
		unsigned int ldiv   : 5;
		unsigned int pcs    : 1;
		unsigned int ce     : 1;
		unsigned int udiv   : 6;
		unsigned int ucs    : 1;
		unsigned int clkoen : 1;
		unsigned int i2cs   : 1;
	};
	uint32_t mask;
} cpm_clk_ctrl_reg;

typedef union {
	struct {
		unsigned int uart0    : 1;
		unsigned int tcu      : 1;
		unsigned int rtc      : 1;
		unsigned int i2c      : 1;
		unsigned int ssi      : 1;
		unsigned int aic_pclk : 1;
		unsigned int aic_bclk : 1;
		unsigned int msc      : 1;
		unsigned int sadc     : 1;
		unsigned int cim      : 1;
		unsigned int lcd      : 1;
		unsigned int udc      : 1;
		unsigned int dmac     : 1;
		unsigned int ipu      : 1;
		unsigned int uhc      : 1;
		unsigned int uart1    : 1;
		unsigned int reserved : 16;
	};
	uint32_t mask;
} cpm_clk_gate_reg;

typedef union {
	struct {
		unsigned int stable_time : 8;
		unsigned int enable      : 1;
		unsigned int bypass      : 1;
		unsigned int stable      : 1;
		unsigned int reserved    : 5;
		unsigned int output_div  : 2;
		unsigned int n           : 5;
		unsigned int m           : 9;
	};
	uint32_t mask;
} cpm_pll_ctrl_reg;

typedef struct {
	uintptr_t pll;
	uintptr_t pclk, mclk, hclk, cclk;
	uintptr_t cko;
	uintptr_t ldclk, lpclk;
	uintptr_t usbclk, i2sclk, mscclk;
} cpm_freq;



extern volatile cpm_clk_ctrl_reg* const cpm_cpccr;
extern volatile cpm_clk_gate_reg* const cpm_clkgr;
extern volatile cpm_pll_ctrl_reg* const cpm_cppcr;
extern volatile uint32_t*         const cpm_lpcdr;
extern volatile uint32_t*         const cpm_msccdr;
extern volatile uint32_t*         const cpm_i2scdr;



#define EXCLK_FREQ 12000000

// Limits of the PLL, before its output divider.
#define CPM_PLL_FREQ_MIN 100000000
#define CPM_PLL_FREQ_MAX 500000000



extern cpm_freq  cpm_freq_get();
// Sets the core, system, memory and peripheral clocks to the ones asked for, and the clocks of the LCD device, of its pixels and
// of the memory card to these ones or a bit less. The pixels and the memory card keep their speed if theirs is 0. The core runs
// at the frequency of the PLL. The settings of the memory (emc.h) don't follow, unlike with cpu_clock_set().
extern bool      cpm_freq_set(cpm_freq inFreq);
extern bool      cpm_freq_dump(const char* inPath);

// Smallest divider which brings inSource down to inFreq or less.
extern uintptr_t cpm_div_calc(uintptr_t inSource, uintptr_t inFreq);

// The settings of the PLL are the values of its register, ie. a frequency of EXCLK_FREQ * (M + 2) / (N + 2), divided by
// 1, 2, 2 or 4 when D is 0, 1, 2 or 3. cpm_pll_freq_set() only changes the PLL: the clocks which come from it follow, the one of
// the memory card included.
extern uintptr_t cpm_pll_freq_get();
extern bool      cpm_pll_freq_calc(uintptr_t inFreq, uintptr_t* outM, uintptr_t* outN, uintptr_t* outDiv);
extern bool      cpm_pll_freq_set(uintptr_t inM, uintptr_t inN, uintptr_t inD);

// Changes the PLL at the same time as the dividers of the main clocks, of the pixels (1 to 2048) and of the memory card (1 to 32).
extern void      cpm_clocks_set(cpm_clk_ctrl_reg inClkCtrl, uintptr_t inPixelDiv, uintptr_t inMSCDiv, uintptr_t inM, uintptr_t inN, uintptr_t inD);

extern bool      cpm_pll_ctrl_dump(const char* inPath);

#ifdef __cplusplus
}
#endif

#endif
