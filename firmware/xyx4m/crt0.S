/*
 * FieldCam CFW — Self-Relocating OR1K-LE Entry Stub (no delay slots)
 *
 * Adapted from hx3302b-x9s-camera/sdk/hxsdk/crt0.S (MIT).
 * Host calls offset 0 as void entry(const fc_xyx_svc_t *svc).
 * Passes load base in r4 to __fc_crt0(svc, base).
 */
    .section .text.entry,"ax"
    .global _start
_start:
    l.j     2f
    .global __fc_header
__fc_header:
    .word   0x4F4C4552          /* 'RELO' */
    .word   0, 0, 0, 0, 0, 0    /* rel_off, rel_cnt, done, img_sz, bss_off, bss_sz */
2:  l.or    r12, r9, r0         /* preserve caller return address */
    l.jal   1f                  /* r9 = runtime address of 1: */
1:  l.addi  r4, r9, -(1b - _start)
    l.or    r9, r12, r0
    l.j     __fc_crt0
