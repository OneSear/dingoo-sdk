#include "cpm.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <dingoo/time.h>
#include <dingoo/ucos2.h>

#include <dingoo/jz4740.h>



volatile cpm_clk_ctrl_reg* const cpm_cpccr  = (cpm_clk_ctrl_reg*)CPM_CPCCR;
volatile cpm_clk_gate_reg* const cpm_clkgr  = (cpm_clk_gate_reg*)CPM_CLKGR;
volatile cpm_pll_ctrl_reg* const cpm_cppcr  = (cpm_pll_ctrl_reg*)CPM_CPPCR;
volatile uint32_t*         const cpm_lpcdr  = (uint32_t*)CPM_LPCDR;
volatile uint32_t*         const cpm_msccdr = (uint32_t*)CPM_MSCCDR;
volatile uint32_t*         const cpm_i2scdr = (uint32_t*)CPM_I2SCDR;



// Dividers of the main clocks, by value of their field in CPCCR.
static const uintptr_t _cpm_div[16] = {
	 1,  2,  3,  4,
	 6,  8, 12, 16,
	24, 32,  1,  1,
	 1,  1,  1,  1
	};

// Finds the field which divides inCore by enough to give inFreq, the same way as cpm_freq_get(). Returns 10 if none does.
static uintptr_t _cpm_div_find(uintptr_t inCore, uintptr_t inFreq) {
	uintptr_t i;
	for(i = 0; (i < 10) && ((inCore / _cpm_div[i]) != inFreq); i++);
	return i;
}



cpm_freq cpm_freq_get() {
	cpm_freq tempFreq;
	cpm_clk_ctrl_reg tempClkCtrl;
	tempClkCtrl.mask = cpm_cpccr->mask;

	tempFreq.pll = cpm_pll_freq_get();

	tempFreq.pclk   = tempFreq.pll / _cpm_div[tempClkCtrl.pdiv];
	tempFreq.mclk   = tempFreq.pll / _cpm_div[tempClkCtrl.mdiv];
	tempFreq.hclk   = tempFreq.pll / _cpm_div[tempClkCtrl.hdiv];
	tempFreq.cclk   = tempFreq.pll / _cpm_div[tempClkCtrl.cdiv];

	tempFreq.cko    = (tempClkCtrl.clkoen ? tempFreq.mclk : 0);

	tempFreq.ldclk  = ((tempFreq.pll >> (1 - tempClkCtrl.pcs)) / (tempClkCtrl.ldiv + 1));
	tempFreq.lpclk  = ((tempFreq.pll >> (1 - tempClkCtrl.pcs)) / ((*cpm_lpcdr & 0x000007FF) + 1));

	tempFreq.usbclk = (tempClkCtrl.ucs ? ((tempFreq.pll >> (1 - tempClkCtrl.pcs)) / (tempClkCtrl.udiv + 1)) : EXCLK_FREQ);
	// TODO - Get other USB frequencies.

	tempFreq.mscclk = ((tempFreq.pll >> (1 - tempClkCtrl.pcs)) / ((*cpm_msccdr & 0x0000001F) + 1));

	tempFreq.i2sclk = (tempClkCtrl.i2cs ? ((tempFreq.pll >> (1 - tempClkCtrl.pcs)) / ((*cpm_i2scdr & 0x000001FF) + 1)) : EXCLK_FREQ);

	// TODO - Get other frequencies.

	// TODO - Check clock gates and return 0 if the clocks are gated.

	return tempFreq;
}

// Compares the frequencies rounded down, as cpm_freq_get() gives them.
uintptr_t cpm_div_calc(uintptr_t inSource, uintptr_t inFreq) {
	return (inFreq >= inSource ? 1 : ((inSource / (inFreq + 1)) + 1));
}

bool cpm_freq_set(cpm_freq inFreq) {
	uintptr_t tempM, tempN, tempD;
	if(!cpm_pll_freq_calc(inFreq.cclk, &tempM, &tempN, &tempD))
		return false;

	uintptr_t tempMDiv = _cpm_div_find(inFreq.cclk, inFreq.mclk);
	uintptr_t tempHDiv = _cpm_div_find(inFreq.cclk, inFreq.hclk);
	uintptr_t tempPDiv = _cpm_div_find(inFreq.cclk, inFreq.pclk);
	if((tempMDiv > 9) || (tempHDiv > 9) || (tempPDiv > 9))
		return false;

	// HCLK is the same as MCLK or twice as fast, and PCLK divides both of them.
	if((_cpm_div[tempMDiv] != _cpm_div[tempHDiv]) && (_cpm_div[tempMDiv] != (_cpm_div[tempHDiv] << 1)))
		return false;
	if((_cpm_div[tempPDiv] % _cpm_div[tempMDiv]) || (_cpm_div[tempPDiv] % _cpm_div[tempHDiv]))
		return false;
	// CCLK can't be 24 or 32 times as fast as HCLK.
	if(tempHDiv > 7)
		return false;

	cpm_clk_ctrl_reg tempClkCtrl;
	tempClkCtrl.mask = cpm_cpccr->mask;

	cpm_freq tempFreq = cpm_freq_get();
	if(inFreq.lpclk == 0)
		inFreq.lpclk = tempFreq.lpclk;
	if(inFreq.mscclk == 0)
		inFreq.mscclk = tempFreq.mscclk;

	uintptr_t tempSource   = (inFreq.cclk >> (1 - tempClkCtrl.pcs));
	uintptr_t tempLDiv     = cpm_div_calc(tempSource, inFreq.ldclk);
	uintptr_t tempPixelDiv = cpm_div_calc(tempSource, inFreq.lpclk);
	uintptr_t tempMSCDiv   = cpm_div_calc(tempSource, inFreq.mscclk);
	if((tempLDiv > 32) || ((tempSource / tempLDiv) > 150000000) || (tempPixelDiv > 2048) || (tempMSCDiv > 32))
		return false;

	tempClkCtrl.cdiv = 0;
	tempClkCtrl.mdiv = tempMDiv;
	tempClkCtrl.hdiv = tempHDiv;
	tempClkCtrl.pdiv = tempPDiv;
	tempClkCtrl.ldiv = (tempLDiv - 1);

	// TODO - Set other clocks correctly.

	cpm_clocks_set(tempClkCtrl, tempPixelDiv, tempMSCDiv, tempM, tempN, tempD);
	return true;
}

bool cpm_freq_dump(const char* inPath) {
	cpm_freq tempCpmFreq = cpm_freq_get();

	char tempString[256];

	FILE* tempFile = fopen(inPath, "wb");
	if(tempFile == NULL)
		return false;

	sprintf(tempString, "PLL Freq.:        %lu Hz\n", tempCpmFreq.pll);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Core Clock:       %lu Hz\n", tempCpmFreq.cclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "System Clock:     %lu Hz\n", tempCpmFreq.hclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Memory Clock:     %lu Hz\n", tempCpmFreq.mclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Peripheral Clock: %lu Hz\n", tempCpmFreq.pclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "SDRAM Clock:      %lu Hz\n", tempCpmFreq.cko);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "LCD Device Clock: %lu Hz\n", tempCpmFreq.ldclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "LCD Pixel Clock:  %lu Hz\n", tempCpmFreq.lpclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "USB Source Clock: %lu Hz\n", tempCpmFreq.usbclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "MSC Clock:        %lu Hz\n", tempCpmFreq.mscclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "I2S Clock:        %lu Hz\n", tempCpmFreq.i2sclk);
	fwrite(tempString, 1, strlen(tempString), tempFile);

	fclose(tempFile);
	return true;
}



// Power of two by which the PLL divides its output.
static uintptr_t _cpm_pll_shift(uintptr_t inD) {
	return (inD == 0 ? 0 : (inD == 3 ? 2 : 1));
}

// EXCLK_FREQ * M doesn't always fit in 32 bits, so the quotient and the remainder of EXCLK_FREQ / N are scaled apart.
static uintptr_t _cpm_pll_freq(uintptr_t inM, uintptr_t inN, uintptr_t inD) {
	uintptr_t tempM = (inM + 2);
	uintptr_t tempN = (inN + 2);
	uintptr_t tempFreq = ((EXCLK_FREQ / tempN) * tempM);
	tempFreq += (((EXCLK_FREQ % tempN) * tempM) / tempN);
	return (tempFreq >> _cpm_pll_shift(inD));
}



uintptr_t cpm_pll_freq_get() {
	cpm_pll_ctrl_reg tempCtrl;
	tempCtrl.mask = cpm_cppcr->mask;

	if(!tempCtrl.enable || tempCtrl.bypass)
		return EXCLK_FREQ;
	return _cpm_pll_freq(tempCtrl.m, tempCtrl.n, tempCtrl.output_div);
}

bool cpm_pll_freq_calc(uintptr_t inFreq, uintptr_t* outM, uintptr_t* outN, uintptr_t* outDiv) {
	if(inFreq > CPM_PLL_FREQ_MAX)
		return false;

	// For EXCLK_FREQ, all zero: cpm_pll_freq_set() turns the PLL off.
	uintptr_t tempM = 0;
	uintptr_t tempN = 0;
	uintptr_t tempD = 0;
	bool tempFound = (inFreq == EXCLK_FREQ);

	uintptr_t i, j;
	for(i = 0; (i < 3) && !tempFound; i++) {
		// The PLL runs at 100 to 500 MHz before the output divider, and the slower it runs the less power it takes.
		uintptr_t tempFreq = (inFreq << i);
		if((tempFreq < CPM_PLL_FREQ_MIN) || (tempFreq > CPM_PLL_FREQ_MAX))
			continue;
		uintptr_t tempQuot = (tempFreq / EXCLK_FREQ);
		uintptr_t tempRem  = (tempFreq % EXCLK_FREQ);

		// Its input, EXCLK_FREQ / j, has to be of 1 MHz at least, and the smaller j is the steadier the clock gets.
		for(j = 2; (j <= (EXCLK_FREQ / 1000000)) && !tempFound; j++) {
			tempM = ((tempQuot * j) + (((tempRem * j) + (EXCLK_FREQ - 1)) / EXCLK_FREQ) - 2);
			tempN = (j - 2);
			tempD = (i + (i >> 1));
			tempFound = ((tempM < 512) && (_cpm_pll_freq(tempM, tempN, tempD) == inFreq));
		}
	}

	if(!tempFound)
		return false;

	if(outM != NULL)
		*outM   = tempM;
	if(outN != NULL)
		*outN   = tempN;
	if(outDiv != NULL)
		*outDiv = tempD;

	return true;
}

static void _cpm_pll_set(uintptr_t inM, uintptr_t inN, uintptr_t inD) {
	bool tempNoDiv = ((inM + 2) == ((inN + 2) << _cpm_pll_shift(inD)));

	cpm_pll_ctrl_reg tempCtrl;
	tempCtrl.mask = cpm_cppcr->mask;

	if(tempNoDiv) {
		tempCtrl.enable = 0;
	} else {
		tempCtrl.n          = inN;
		tempCtrl.m          = inM;
		tempCtrl.output_div = inD;
		tempCtrl.bypass     = 0;
		tempCtrl.enable     = 1;
	}

	cpm_cppcr->mask = tempCtrl.mask;
}

bool cpm_pll_freq_set(uintptr_t inM, uintptr_t inN, uintptr_t inD) {
	if((inM >= 512) || (inN >= 32) || (inD > 3))
		return false;

	_cpm_pll_set(inM, inN, inD);

	// Update OS state.
	detect_clock();

	return true;
}

void cpm_clocks_set(cpm_clk_ctrl_reg inClkCtrl, uintptr_t inPixelDiv, uintptr_t inMSCDiv, uintptr_t inM, uintptr_t inN, uintptr_t inD) {
	// The LCD and the memory card must be stopped while their dividers change, and no other task may use them meanwhile.
	uint32_t tempStatus  = OSCPUSaveSR();
	uint32_t tempClkGate = cpm_clkgr->mask;
	cpm_clkgr->mask = (tempClkGate | CPM_CLKGR_MSC | CPM_CLKGR_LCD);

	// All the dividers change along with the PLL, or at once if it keeps its frequency.
	uint32_t tempCE = inClkCtrl.ce;
	inClkCtrl.ce = (cpm_pll_freq_get() == _cpm_pll_freq(inM, inN, inD));
	cpm_cpccr->mask = inClkCtrl.mask;
	*cpm_lpcdr  = ((*cpm_lpcdr & ~CPM_LPCDR_PIXDIV_MASK) | (inPixelDiv - 1));
	*cpm_msccdr = (inMSCDiv - 1);

	_cpm_pll_set(inM, inN, inD);

	inClkCtrl.ce = tempCE;
	cpm_cpccr->mask = inClkCtrl.mask;

	cpm_clkgr->mask = tempClkGate;
	OSCPURestoreSR(tempStatus);

	// Update OS state.
	detect_clock();
}



bool cpm_pll_ctrl_dump(const char* inPath) {
	cpm_pll_ctrl_reg tempPllCtrl;
	tempPllCtrl.mask = cpm_cppcr->mask;

	char tempString[256];

	FILE* tempFile = fopen(inPath, "wb");
	if(tempFile == NULL)
		return false;

	sprintf(tempString, "Feedback Divider: %lu\n", (tempPllCtrl.m + 2));
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Input Divider:    %lu\n", (tempPllCtrl.n + 2));
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Output Divider    %lu\n", (tempPllCtrl.output_div == 2 ? 2 : (tempPllCtrl.output_div + 1)));
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Stable:           %s\n", (tempPllCtrl.stable ? "Stable" : "Unstable"));
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Bypass:           %s\n", (tempPllCtrl.bypass ? "Bypass" : "Use"));
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Enable:           %s\n", (tempPllCtrl.enable ? "Enable" : "Disable"));
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Stable Time:      %lu\n", tempPllCtrl.stable_time);
	fwrite(tempString, 1, strlen(tempString), tempFile);
	sprintf(tempString, "Output Freq.:     %lu\n", cpm_pll_freq_get());
	fwrite(tempString, 1, strlen(tempString), tempFile);

	fclose(tempFile);
	return true;
}
