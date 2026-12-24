/* tx_paint: play a table of rows from the SYSRAM buffer, each repeated many
 * times: spectrum painting (tools/paint.py makes the rows, tools/play.py
 * uploads and starts them). Called by mem_agent for mailbox op 4.
 * Target 0: a word is an I/Q sample for CTL_2, a row a short cyclic waveform.
 * Target 1: a word is a CTL_0 value (step and level of the tone generator), a
 * row a list of single tones. Bits 31 and 30 must stay set in every word.
 * The words are moved by the general DMA (0x80010000, channels 0 and 1 in
 * turn). Its limiter sets the average word rate but releases words in pairs:
 * the first one is held for one bus write (0.23 us) only, the second one for
 * the rest. For equal times store every word twice.
 * The CPU starts every repeat at an exact cycle count, so a row stays strictly
 * periodic. Runs only while the stock DC tone is on. Interrupts are off for
 * the whole picture: the host must not access the chip meanwhile. */
#pragma NEXMON targetregion "patch"
#include <firmware_version.h>
#include <patcher.h>
#include <nds32_intrinsic.h>

#define R32(a)   (*(volatile unsigned *)(a))
#define CB       ((volatile unsigned *)0x02017344u)
#define CTL0     0x8308fc00u
#define CTL1     0x8308fc04u
#define CTL2     0x8308fc08u
#define TX_MAGIC 0x54585036u
#define BUF      0xe0210000u
#define BUF_WORDS 32768u
#define MAX_CYC  (128000u * 8u)         /* longest row in units of 125 cycles: 1 s */
#define CH(i)    ((volatile unsigned *)(0x80010000u + ((i) << 8)))
#define CYC()    ((unsigned)__nds32__mfsr(NDS32_SR_PFMC0))

/* CB in:  0 magic 1 rows 2 samples per row 3 repeats per row 4 cycles per repeat
 *         5 limiter count 6 pictures 7 (state) 9 target: 0 = CTL_2, 1 = CTL_0
 * CB out: 7 state (1 playing 2 done) 11 error 12 repeats played 13 repeats
 *         started late 14 max lateness (cycles) 16/17 old CTL_2/1 */
void __attribute__((noinline)) tx_paint(void)
{
    volatile unsigned *cb = CB, *d;
    unsigned rows = cb[1], ns = cb[2], rep = cb[3], per = cb[4], lim = cb[5], pics = cb[6], tones = cb[9];
    unsigned c0, err = 0, gie, pfm, next, row, r, n = 0, late = 0, maxl = 0, k, src;
    int lag;

    for (k = 11; k < 18; k++)
        cb[k] = 0;
    if (cb[0] != TX_MAGIC || tones > 1u || !rows || rows > 512u || ns < 32u || ns > 4096u || rows * ns > BUF_WORDS ||
        !rep || rep > 20000u || lim > 1023u || per < ns * 30u || per > 1000000u ||
        rep * (per / 125u + 1u) > MAX_CYC || !pics || pics > 10u ||
        pics * rows * (rep * (per / 125u + 1u) / 1024u + 1u) > 12000u) {       /* 12 s */
        err = 1;
        goto out;
    }
    if ((R32(CTL0) >> 30) != 3) {
        err = 2;
        goto out;
    }
    if ((CH(0)[2] | CH(1)[2]) & 1u) {
        err = 3;
        goto out;
    }
    pfm = __nds32__mfsr(NDS32_SR_PFM_CTL);
    __nds32__mtsr(1u, NDS32_SR_PFM_CTL);
    __nds32__isb();
    c0 = R32(CTL0);
    cb[16] = R32(CTL2);
    cb[17] = R32(CTL1);
    if (!tones)
        R32(CTL1) = cb[17] | (1u << 22);        /* FORCE_DC: send CTL_2 */
    for (k = 0; k < 2; k++) {
        d = CH(k);
        d[0] = 0;
        d[1] = 0;
        d[8] = tones ? CTL0 : CTL2;
        d[6] = 0x22000008u | (lim << 5) | (lim ? 4u : 0u);
    }
    cb[7] = 1;
    gie = __nds32__mfsr(NDS32_SR_PSW) & 1u;
    __nds32__setgie_dis();
    __nds32__dsb();
    next = CYC() + 2000u;
    do {
        src = BUF;
        for (row = 0; row < rows; row++, src += ns * 4u) {
            for (r = 1; r <= rep; r++) {
                d = CH(n & 1u);
                for (k = 0; (d[2] & 1u) && k < 100000u; k++)
                    ;                       /* normally finished long ago */
                if (k == 100000u) {
                    err = 4;
                    goto stop;
                }
                d[7] = src;                 /* load this channel while the other one plays */
                d[9] = ns * 4u;
                (void)d[9];
                /* The other channel may still show busy here: its last sample is
                 * already queued, the first one of this channel follows it. */
                while ((lag = (int)(CYC() - next)) < 0)
                    ;
                d[2] = 1;
                if (lag > 16) {
                    late++;
                    if ((unsigned)lag > maxl)
                        maxl = lag;
                }
                next += per;
                n++;
            }
        }
    } while (--pics);
stop:
    while ((int)(CYC() - next) < 0)
        ;
    /* No reset here: resetting a busy channel left it stuck until a chip reset. */
    for (k = 0; ((CH(0)[2] | CH(1)[2]) & 1u) && k < 100000u; k++)
        ;
    if (k == 100000u)
        err |= 8u;
    if (tones)
        R32(CTL0) = c0;
    R32(CTL2) = cb[16];
    R32(CTL1) = cb[17];
    if (gie)
        __nds32__setgie_en();
    __nds32__mtsr(pfm, NDS32_SR_PFM_CTL);
    cb[12] = n;
    cb[13] = late;
    cb[14] = maxl;
out:
    cb[11] = err;
    cb[0] = 0;
    cb[7] = 2;
}
