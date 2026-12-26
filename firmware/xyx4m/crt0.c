/*
 * FieldCam CFW — Self-Relocating C Runtime Startup for XYX-4M
 *
 * Runs before any absolute address is valid: zero globals, zero string literals,
 * zero jump tables. Applies OR1K-LE relocations, zeroes .bss, flushes caches via
 * svc->dcache_wb + svc->icache_reset, then invokes fc_app_main(svc).
 */
#include "xyx_svc.h"

extern void fc_app_main(const fc_xyx_svc_t *svc);

void __fc_crt0(const fc_xyx_svc_t *svc, uint32_t base)
{
    volatile uint32_t *h = (volatile uint32_t *)(base + 4u);
    if (!svc || svc->magic != FC_XYX_SVC_MAGIC) {
        return;
    }
    if (h[0] != 0x4F4C4552u) { /* 'RELO' */
        return;
    }
    if (!h[3]) {
        const uint32_t *t = (const uint32_t *)(base + h[1]);
        uint32_t count = h[2];
        uint32_t i;

        for (i = 0u; i < count; i++, t += 2) {
            uint32_t meta = t[0];
            uint32_t off  = meta & 0x01FFFFFFu;
            uint32_t type = (meta >> 25) & 0x3Fu;
            uint32_t A    = t[1] + ((meta >> 31) ? 0u : base);
            uint32_t *p   = (uint32_t *)(base + off);

            if (type == 1u) {
                *p = A; /* R_OR1K_32 */
            } else if (type == 4u) {
                *p = (*p & 0xFFFF0000u) | (A & 0xFFFFu); /* LO_16_IN_INSN */
            } else if (type == 5u) {
                *p = (*p & 0xFFFF0000u) | (A >> 16); /* HI_16_IN_INSN */
            } else if (type == 35u) {
                *p = (*p & 0xFFFF0000u) | ((A + 0x8000u) >> 16); /* AHI16 */
            } else if (type == 39u) {
                *p = (*p & ~((0x1Fu << 21) | 0x7FFu))
                   | (((A >> 11) & 0x1Fu) << 21)
                   | (A & 0x7FFu); /* SLO16 */
            } else if (type == 6u) {
                *p = (*p & 0xFC000000u) | (((A - (uint32_t)p) >> 2) & 0x03FFFFFFu); /* INSN_REL_26 */
            }
        }

        {
            uint8_t *bss = (uint8_t *)(base + h[5]);
            uint32_t bss_sz = h[6];
            for (i = 0u; i < bss_sz; i++) {
                bss[i] = 0u;
            }
        }

        h[3] = 1u;
        svc->dcache_wb((void *)base, h[4]);
        svc->icache_reset();
    }

    fc_app_main(svc);
}
