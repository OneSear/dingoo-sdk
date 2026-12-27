#include "cpu.h"

#include <stdlib.h>
#include <stdint.h>

#include <dingoo/jz4740.h>
#include <jz4740/cpm.h>
#include <jz4740/emc.h>
#include <jz4740/sdram.h>



#ifndef min
#define min(x, y) ((x) < (y) ? (x) : (y))
#endif

#ifndef max
#define max(x, y) ((x) > (y) ? (x) : (y))
#endif



// The memory card can't take more than 25 MHz.
#define MSC_FREQ_MAX 25000000

// Settings of the memory found at the first change of clock, ie. those of the firmware, and the memory clock they are for.
static emc_sdram_timings _cpu_sdram_timings;
static uintptr_t         _cpu_sdram_freq = 0;

// Clocks of the memory card and of the pixels found at the same time. None of the other core clocks may exceed them.
static uintptr_t         _cpu_msc_freq   = 0;
static uintptr_t         _cpu_pixel_freq = 0;

// Registers of the clocks found at the same time: cpu_clock_reset() writes them back.
static uint32_t          _cpu_saved_cpccr, _cpu_saved_cppcr, _cpu_saved_lpcdr, _cpu_saved_msccdr;

// Number of cycles which last as long at inFreq as inCycles do with the settings of the firmware, rounded up but no higher
// than inMax, the most that the memory controller can wait.
static uintptr_t _cpu_sdram_cycles(uintptr_t inCycles, uintptr_t inFreq, uintptr_t inMax) {
	uint64_t tempCycles = (((uint64_t)inCycles * inFreq) + (_cpu_sdram_freq - 1));
	return min((uintptr_t)(tempCycles / _cpu_sdram_freq), inMax);
}

void cpu_clock_reset() {
	if(_cpu_sdram_freq == 0)
		return;
	cpm_clk_ctrl_reg tempClkCtrl;
	cpm_pll_ctrl_reg tempPLL;
	tempClkCtrl.mask = _cpu_saved_cpccr;
	tempPLL.mask     = _cpu_saved_cppcr;

	// The memory must have its slowest settings while its clock is the fastest one.
	cpm_freq tempFreq   = cpm_freq_get();
	bool tempMemClockUp = (_cpu_sdram_freq > tempFreq.mclk);
	if(tempMemClockUp)
		emc_sdram_timings_set(_cpu_sdram_timings);
	cpm_clocks_set(tempClkCtrl, ((_cpu_saved_lpcdr & CPM_LPCDR_PIXDIV_MASK) + 1), ((_cpu_saved_msccdr & 0x1F) + 1), tempPLL.m, tempPLL.n, tempPLL.output_div);
	if(!tempMemClockUp)
		emc_sdram_timings_set(_cpu_sdram_timings);
}

// The firmware gives the memory a third of the clock of the core, 112 MHz, and does the same at higher clocks: the memory never
// gets more than either.
bool cpu_clock_set(uintptr_t inCore) {
	uintptr_t tempUsual = _cpu_sdram_freq;
	if(tempUsual == 0)
		tempUsual = cpm_freq_get().mclk;
	return cpu_clock_set_bus(inCore, max((inCore / 3), tempUsual));
}

bool cpu_clock_set_bus(uintptr_t inCore, uintptr_t inBusMax) {
	uintptr_t tempM, tempN, tempD;
	if(!cpm_pll_freq_calc(inCore, &tempM, &tempN, &tempD))
		return false;

	// The memory and the buses get the largest clock which divides the one of the core without exceeding the limit.
	inBusMax = min(inBusMax, SDRAM_FREQ);
	if((inCore / 32) > inBusMax)
		return false;
	uintptr_t i, j, k, l;
	for(i = 1, k = 0; (i <= 32) && ((inCore / i) > inBusMax); i <<= 1, k = (k == 0 ? 1 : k + 2));
	for(j = 3, l = 2; (j <= 24) && ((inCore / j) > inBusMax); j <<= 1, l += 2);

	uintptr_t tempMemDiv  = (i < j ? k : l);
	uintptr_t tempMemFreq = (inCore / min(i, j));
	uintptr_t tempMemCycle = (65536000000000ULL / tempMemFreq);

	cpm_freq tempFreq   = cpm_freq_get();
	bool tempMemClockUp = (tempMemFreq > tempFreq.mclk);

	uintptr_t tempPDiv = (tempMemFreq > 150000000 ? (tempMemDiv == 0 ? 1 : (tempMemDiv + 2)) : tempMemDiv);


	if(_cpu_sdram_freq == 0) {
		_cpu_sdram_timings = emc_sdram_timings_get();
		_cpu_sdram_freq    = tempFreq.mclk;
		_cpu_msc_freq      = min(tempFreq.mscclk, MSC_FREQ_MAX);
		_cpu_pixel_freq    = tempFreq.lpclk;
		_cpu_saved_cpccr   = cpm_cpccr->mask;
		_cpu_saved_cppcr   = cpm_cppcr->mask;
		_cpu_saved_lpcdr   = *cpm_lpcdr;
		_cpu_saved_msccdr  = *cpm_msccdr;
		// The firmware expects its own clocks when the application ends.
		atexit(cpu_clock_reset);
	}

	emc_sdram_timings tempTimings;
	tempTimings.tras = (((uint64_t)SDRAM_TRAS << 32ULL) / tempMemCycle);
	tempTimings.rcd  = (((uint64_t)SDRAM_RCD  << 32ULL) / tempMemCycle);
	tempTimings.tpc  = (((uint64_t)SDRAM_TPC  << 32ULL) / tempMemCycle);
	tempTimings.trwl = (((uint64_t)SDRAM_TRWL << 32ULL) / tempMemCycle);
	tempTimings.trc  = (((uint64_t)SDRAM_TRC  << 32ULL) / tempMemCycle);
	tempTimings.tref = (((uint64_t)SDRAM_TREF << 32ULL) / tempMemCycle);

	tempTimings.tras = (tempTimings.tras + 0xFFFF) >> 16;
	tempTimings.rcd  = (tempTimings.rcd  + 0xFFFF) >> 16;
	tempTimings.tpc  = (tempTimings.tpc  + 0xFFFF) >> 16;
	tempTimings.trwl = (tempTimings.trwl + 0xFFFF) >> 16;
	tempTimings.trc  = (tempTimings.trc  + 0xFFFF) >> 16;
	tempTimings.tref = (tempTimings.tref >> 16); // The other way round, the refresh mustn't be any later.

	tempTimings.tras = max(tempTimings.tras, 4);
	tempTimings.rcd  = max(tempTimings.rcd , 1);
	tempTimings.tpc  = max(tempTimings.tpc , 1);
	tempTimings.trwl = max(tempTimings.trwl, 1);

	// The memory may be slower than the one in sdram.h, so never give it less time than the firmware does.
	tempTimings.tras = max(tempTimings.tras, _cpu_sdram_cycles(_cpu_sdram_timings.tras, tempMemFreq, 11));
	tempTimings.rcd  = max(tempTimings.rcd , _cpu_sdram_cycles(_cpu_sdram_timings.rcd , tempMemFreq,  4));
	tempTimings.tpc  = max(tempTimings.tpc , _cpu_sdram_cycles(_cpu_sdram_timings.tpc , tempMemFreq,  8));
	tempTimings.trwl = max(tempTimings.trwl, _cpu_sdram_cycles(_cpu_sdram_timings.trwl, tempMemFreq,  4));
	tempTimings.trc  = max(tempTimings.trc , _cpu_sdram_cycles(_cpu_sdram_timings.trc , tempMemFreq, 15));
	tempTimings.trc += (~tempTimings.trc & 1);
	if(_cpu_sdram_timings.tref != 0)
		tempTimings.tref = min(tempTimings.tref, (uintptr_t)(((uint64_t)_cpu_sdram_timings.tref * tempMemFreq) / _cpu_sdram_freq));

	// The CAS latency is also set in the memory chip, which can't be done from here.
	tempTimings.tcl  = _cpu_sdram_timings.tcl;


	cpm_clk_ctrl_reg tempClkCtrl;
	tempClkCtrl.mask = cpm_cpccr->mask;

	tempClkCtrl.cdiv = 0;
	tempClkCtrl.mdiv = tempMemDiv;
	tempClkCtrl.hdiv = tempMemDiv;
	tempClkCtrl.pdiv = tempPDiv;

	// Set LCD device clock to bus clock, or to less if it is above the limit of 150 MHz.
	uintptr_t tempSource = (inCore >> (1 - tempClkCtrl.pcs));
	uintptr_t tempLCDDiv = min(cpm_div_calc(tempSource, min(tempMemFreq, 150000000)), 32);
	tempClkCtrl.ldiv = (tempLCDDiv - 1);

	// The pixels and the memory card keep their speed, or run a bit slower. The LCD device clock has to be 3 times as fast as the
	// one of the pixels.
	uintptr_t tempPixelDiv = min(cpm_div_calc(tempSource, _cpu_pixel_freq), 2048);
	tempPixelDiv = max(tempPixelDiv, (tempLCDDiv * 3));
	uintptr_t tempMSCDiv   = min(cpm_div_calc(tempSource, _cpu_msc_freq), 32);

	if(tempMemClockUp)
		emc_sdram_timings_set(tempTimings);

	cpm_clocks_set(tempClkCtrl, tempPixelDiv, tempMSCDiv, tempM, tempN, tempD);

	if(!tempMemClockUp)
		emc_sdram_timings_set(tempTimings);

	return true;
}

/*bool cpu_clock_set(uintptr_t inCore, uintptr_t inMem) {
	uintptr_t tempM, tempN, tempD;
	if(!cpm_pll_freq_calc(inCore, &tempM, &tempN, &tempD))
		return false;

	if(inMem > SDRAM_FREQ)
		return false;
	if(inMem < (inCore >> 5))
		return false;

	cpm_clk_gate_reg tempClockGate    = *cpm_clkgr;
	cpm_clk_gate_reg tempClockGateOld = tempClockGate;

	tempClockGate.msc = 1;
	tempClockGate.lcd = 1;

	*cpm_clkgr = tempClockGate;


	cpm_freq tempFreq = cpm_freq_get();
	bool tempClockUp = (inCore > tempFreq.cclk);


	uintptr_t i, j, k, l;
	for(i = 1, k = 0; (i <= 32) && ((inCore / i) > inMem); i <<= 1, k = (k == 0 ? 1 : k + 2));
	for(j = 3, l = 2; (j <= 24) && ((inCore / j) > inMem); j <<= 1, l += 2);

	uintptr_t tempMemDiv  = (i < j ? k : l);
	uintptr_t tempMemFreq = (inCore / min(i, j));
	uintptr_t tempMemCycle = (65536000000000ULL / tempMemFreq);

	uintptr_t tempPDiv = (tempMemFreq > 150000000 ? (tempMemDiv == 0 ? 1 : (tempMemDiv + 2)) : tempMemDiv);


	emc_sdram_timings tempTimings;
	tempTimings.tras = (((uint64_t)SDRAM_TRAS << 32ULL) / tempMemCycle);
	tempTimings.rcd  = (((uint64_t)SDRAM_RCD  << 32ULL) / tempMemCycle);
	tempTimings.tpc  = (((uint64_t)SDRAM_TPC  << 32ULL) / tempMemCycle);
	tempTimings.trwl = (((uint64_t)SDRAM_TRWL << 32ULL) / tempMemCycle);
	tempTimings.trc  = (((uint64_t)SDRAM_TRC  << 32ULL) / tempMemCycle);
	tempTimings.tcl  = SDRAM_TCL(tempMemFreq);
	tempTimings.tref = (((uint64_t)SDRAM_TREF << 32ULL) / tempMemCycle);

	tempTimings.tras = (tempTimings.tras + 0xFFFF) >> 16;
	tempTimings.rcd  = (tempTimings.rcd  + 0xFFFF) >> 16;
	tempTimings.tpc  = (tempTimings.tpc  + 0xFFFF) >> 16;
	tempTimings.trwl = (tempTimings.trwl + 0xFFFF) >> 16;
	tempTimings.trc  = (tempTimings.trc  + 0xFFFF) >> 16;
	tempTimings.tref = (tempTimings.tref + 0xFFFF) >> 16;

	tempTimings.tras = max(tempTimings.tras, 4);
	tempTimings.rcd  = max(tempTimings.rcd , 1);
	tempTimings.tpc  = max(tempTimings.tpc , 1);
	tempTimings.trwl = max(tempTimings.trwl, 1);
	tempTimings.trc += (~tempTimings.trc & 1);
	tempTimings.tcl  = max(tempTimings.tcl , 3);


	cpm_clk_ctrl_reg tempClkCtrl = *cpm_cpccr;
	cpm_clk_ctrl_reg tempClkCtrlOld = tempClkCtrl;

	tempClkCtrl.cdiv = 0;
	tempClkCtrl.mdiv = tempMemDiv;
	tempClkCtrl.hdiv = tempMemDiv;
	tempClkCtrl.pdiv = tempPDiv;
	tempClkCtrl.ldiv = (min(i, j) - 1); // Set LCD device clock to bus clock.

	// TODO - Set remaining clock dividers correctly.

	cpm_cpccr->ce = 0;
	*cpm_cpccr = tempClkCtrl;

	//*cpm_lpcdr = (((inCore + 8400000) / 16800000) - 1); // Set LCD pixel clock as close to 16800000 as possible.
	*cpm_msccdr = (((inCore + 14000000) / 28000000) - 1); // Set MSC device clock as close to 2800000 as possible.

	// TODO - Clock other units correctly.

	if(tempClockUp && !emc_sdram_timings_set(tempTimings) && !emc_sdram_timings_safe(tempTimings)) {
		cpm_cpccr->ce = 0;
		*cpm_cpccr    = tempClkCtrlOld;
		*cpm_clkgr    = tempClockGateOld;
		return false;
	}

	if(!cpm_pll_freq_set(tempM, tempN, tempD)) {
		cpm_cpccr->ce = 0;
		*cpm_cpccr    = tempClkCtrlOld;
		*cpm_clkgr    = tempClockGateOld;
		return false;
	}

	*cpm_clkgr = tempClockGateOld;

	if(!tempClockUp && !emc_sdram_timings_set(tempTimings) && !emc_sdram_timings_safe(tempTimings)) {
		cpm_cpccr->ce = 0;
		*cpm_cpccr    = tempClkCtrlOld;
		cpm_pll_freq_calc(tempFreq.pll, &tempM, &tempN, &tempD);
		cpm_pll_freq_set(tempM, tempN, tempD);
		return false;
	}

	return true;
}*/

void cpu_clock_get(uintptr_t* outCore, uintptr_t* outMem) {
	cpm_freq tempFreq = cpm_freq_get();
	if(outCore != NULL)
		*outCore = tempFreq.cclk;
	if(outMem != NULL)
		*outMem = tempFreq.mclk;
}
