/* v64 (plan item D3): give ICAP its own SYSRAM partition at boot.
 *
 * The init state machine wsysFsmSteps (0x00916758, case 2 =
 * wsysFsmInit_RESET) calls pf_whSysUmacInit (0x0094bb3e) with g_eFwOpMode
 * (gp+0x2fd28 = 0x02032d28, ENUM_FWOP_STATE_T, mt7961_names.h), which is
 * FWOP_STATE_NORMAL (0) in normal operation. whSysUmacInit picks the SYSRAM
 * layout from the op mode. NORMAL picks bank profile 4: PLE 10 banks at pool
 * position 0 (0xe0200000-0xe0204fff), ICAP 0 banks, PSE 214 banks from
 * 0xe0205000 (read live 2026-10-14). The ICAP ring at 0xe0200000 therefore
 * overwrites PLE/PSE memory, and received frames show up in the I/Q.
 *
 * FWOP_STATE_ICAP (2) is the vendor ICAP layout:
 * halUmacLibSetSysramLayout(PLE 1, PSE 2,
 * ICAP 0), halUmacLibSetWsIcapBankSysramNum(0x80) and bank profile 5, so
 * ICAP owns 0xe0200000-0xe023ffff (128 banks, 256 KiB) and PLE/PSE start
 * above it.
 *
 * Only the argument of that one call changes: the `lwi.gp $r0,[+0x2fd28]`
 * at 0x009167a0 (bytes 3c 0c bf 4a, verified in out_0_0x915000) becomes
 * `movi $r0, #FWOP_STATE_ICAP`. g_eFwOpMode itself stays NORMAL, so every
 * other place that reads it (0x00916898, 0x0091695c, 0x00916988, the
 * 0x00933c84 handler) keeps normal-mode behaviour. 0x0094bb3e has no other
 * direct caller.
 */
#pragma NEXMON targetregion "patch"
#include <firmware_version.h>
#include <patcher.h>
#include "mt7961_names.h"

/* The replacement bytes for the 4-byte lwi.gp: `movi $r0, #FWOP_STATE_ICAP`
 * (imm20 in the low bytes). NDS32 instruction words are stored big-endian. */
__attribute__((at(0x009167a0, "", CHIP_VER_MT7961, FW_VER_MTK_20260224, "out_0_0x915000")))
const unsigned char sysram_icap_mode[4] = { 0x44, 0x00, 0x00, FWOP_STATE_ICAP };
