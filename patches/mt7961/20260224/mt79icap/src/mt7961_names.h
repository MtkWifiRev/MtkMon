/* mt7961_names.h: vendor names for the fixed addresses mt79icap uses.
 *
 * WM build 20260224110949 (WIFI_RAM_CODE_MT7961_1.bin, sha256 b94217a9...).
 * The names come from matching this firmware function by function in Ghidra
 * against images that keep their symbols: the MT7915 WM (WIFI_RAM_CODE.elf,
 * DWARF) and the MT7981 mask ROM (wf_rom.axd). Register names also come from
 * the w1700k-sdr headers (MT7996, same capture and MCU DMA IP). Checked
 * 2026-12-02.
 *
 * Hardware addresses are fixed. WM globals and ROM memory are per build:
 * re-check them before reusing this file for another firmware.
 */
#ifndef MT7961_NAMES_H
#define MT7961_NAMES_H

#define MT7961_REG32(a)		(*(volatile unsigned int *)(a))

/* --------------------------------------------------------------------------
 * WM globals (DLM), build 20260224 only
 * ------------------------------------------------------------------------ */

/* g_eFwOpMode, ENUM_FWOP_STATE_T (MT7915 wh_sys.h). The init FSM
 * wsysFsmSteps (0x00916758; case 2 is wsysFsmInit_RESET) passes it to
 * pf_whSysUmacInit (0x0094bb3e), which picks the SYSRAM layout from it.
 * wsysFsmEventStartWifi (0x009169d6) sets it to NORMAL. */
#define FW_G_EFWOPMODE			0x02032d28u
#define   FWOP_STATE_NORMAL		0
#define   FWOP_STATE_TESTMODE		1
#define   FWOP_STATE_ICAP		2
#define   FWOP_STATE_ICAP_OVERLAP	3
#define   FWOP_STATE_WIFISPECTRUM	4
/* g_eHemPrevState / g_eHemCurrState (probable: cleared next to it by
 * wsysFsmEventStartWifi, as on MT7915). */
#define FW_G_EHEMPREVSTATE		0x02017128u
#define FW_G_EHEMCURRSTATE		0x0201712cu

/* g_ucEnableSER, the SER (system error recovery) enable byte; read by
 * wsysSerInit (0xe027c870). */
#define FW_G_UCENABLESER		0x0202e08cu

/* Logger state of wsysDbgHeader (0x00921898) / wsysDbgOutput (0x009217ba). */
#define FW_G_PRLOGBUF			0x02026374u	/* P_LOG_BUF_INFO_T */
#define FW_G_UCLOGMETHOD		0x02026378u	/* bit 0 UART, bit 1 host event, bit 7 log buffer */
#define FW_G_FGDBGOUTPUT		0x020346fcu	/* line in progress, set by wsysDbgHeader */
#define FW_G_FGDBGAPPEND		0x020346fdu
#define FW_U2DBGSZ			0x020346feu
#define FW_G_DBGBUF			0x0203ca00u	/* 256 bytes */

/* --------------------------------------------------------------------------
 * Patch-owned DLM words
 *
 * 0x020172ac..0x020173db of the 20260224 .bss_low has no access in the WM:
 * no direct reference, no gp-relative one (gp 0x02003000) and no base+offset
 * one. The WM crt zeroes .bss_low at boot, so these words start at 0 on every
 * firmware load. Other builds keep variables here (the older build bundled in
 * the Ghidra program MT7961_ROM.elf uses 0x020172fc..0x02017355), so
 * re-check this range per build.
 * ------------------------------------------------------------------------ */
#define PATCH_DLM_FREE_START		0x020172acu
#define PATCH_DLM_FREE_END		0x020173dcu	/* exclusive */
#define PATCH_DLM_WORD_OK(a) \
	((a) >= PATCH_DLM_FREE_START && (a) + 4u <= PATCH_DLM_FREE_END)

/* --------------------------------------------------------------------------
 * ROM WFDMA memory (MT7961 ROM: halWfdmaInit 0x0082ea70, its RX buffer pools
 * 0x0082e6f0)
 * ------------------------------------------------------------------------ */
#define ROM_WFDMA_RX_POOL2		0x02100000u	/* 32000 bytes */
#define ROM_WFDMA_RX_POOL1		0x02107d00u	/* 0x1900 bytes */
#define ROM_WFDMA_RX_POOL0		0x02109600u	/* 0x200 bytes */
#define ROM_G_ARWFDMARXBUF		0x02109800u	/* RX descriptors, up to 16 */
#define ROM_G_ARWFDMATXBUF		0x02109900u	/* TX descriptors, up to 8; ring 0 first */
#define ROM_WFDMA_END			0x02109980u	/* first byte after the ROM's descriptors */

/* --------------------------------------------------------------------------
 * MCU GPT timers. The ROM's GPT_return_current_count (MT7961 ROM
 * romTimerRegRead, 0x0080ce6c) reads these; cos_get_systime_gpt4 is the
 * timer-4 case. Rate not measured here (MT7996's GPT4 is set up as a
 * microsecond counter).
 * ------------------------------------------------------------------------ */
#define MCU_GPT2_COUNT			0x89020034u
#define MCU_GPT0_COUNT			0x89020040u
#define MCU_GPT1_COUNT			0x89020044u
#define MCU_GPT4_COUNT			0x89020068u

/* --------------------------------------------------------------------------
 * MCU DMA0 (MCU-side WFDMA) TX ring 0: the ROM's WM -> host ring
 * ------------------------------------------------------------------------ */
#define MCU_DMA0_TX0_BASE		0x54000300u
#define MCU_DMA0_TX0_CNT		0x54000304u
#define MCU_DMA0_TX0_CIDX		0x54000308u	/* CPU (producer) index */
#define MCU_DMA0_TX0_DIDX		0x5400030cu	/* DMA (consumer) index, RO */

/* --------------------------------------------------------------------------
 * ICAP (RBIST capture engine), ICAPCRk at 0x80021090 + 4k. Names: MT7981 ROM
 * HAL_ICAP_0_ICAPCRk tables and halICap* setters, w1700k-sdr icap.h.
 * ------------------------------------------------------------------------ */
#define ICAPCR(k)			(0x80021090u + 4u * (k))
#define ICAPCR0_CTRL			ICAPCR(0)	/* EN, CAPTURE, SW_RST_B, RING_BUF, SRC_SEL */
#define ICAPCR2_ADDR0_START		ICAPCR(2)	/* halICapSetStartAddr0 */
#define ICAPCR3_ADDR0_END		ICAPCR(3)	/* halICapSetEndAddr0, inclusive */
#define ICAPCR5_STOP_CYCLE		ICAPCR(5)	/* halICapSetStopCycle */
#define ICAPCR8_BAND			ICAPCR(8)	/* halICapSelWfBank */
#define ICAPCR9_WIFI_DGB_STOP_ADDR	ICAPCR(9)	/* halICapQueryStopAddr: live write pointer, RO */
#define ICAPCR10_PACK			ICAPCR(10)	/* halICapEn*b*b packers */
#define ICAPCR12_PSE_END_ADDR		ICAPCR(12)

/* DFE capture mux (w1700k-sdr dfe.h). The stock type-4 (sniffer) branch of
 * halRbistSetBbpCapNode writes 0x0000d440 |= 0x13, i.e. this register without
 * its 0x830a0000 base (icap_fix.c, fix A). */
#define DFE_CAP_MODE			0x830ad440u
#define DFE_CAP_MUX			0x830ad448u

#endif /* MT7961_NAMES_H */
