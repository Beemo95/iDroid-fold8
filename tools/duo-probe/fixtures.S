// SPDX-License-Identifier: GPL-3.0-or-later
// A64 instruction words keep the probe buildable with older NDK assemblers.
.text
.p2align 2
.macro fixture name, word
.global \name
.type \name,%function
\name:
    .inst \word
    ret
.size \name, .-\name
.endm
// x0 = x0 +/- x1, or x2 +/- (x0 * x1)
fixture duo_addpt, 0x9a012000
fixture duo_subpt, 0xda012000
fixture duo_maddpt, 0x9b610800
fixture duo_msubpt, 0x9b618800

// Valid pair: the return's PC-relative modifier names the signing instruction.
// Invalid pair: names the intervening MOV instead. No return address is corrupted.
.macro pac_fixture name, sign, retword
.global \name
.type \name,%function
\name:
    .inst \sign
    mov w0, #37
    .inst \retword
.size \name, .-\name
.endm
pac_fixture duo_paca, 0xdac1a3fe, 0x5500005f
pac_fixture duo_pacb, 0xdac1a7fe, 0x5520005f
pac_fixture duo_paca_bad_site, 0xdac1a3fe, 0x5500003f
pac_fixture duo_pacb_bad_site, 0xdac1a7fe, 0x5520003f
.section .note.GNU-stack,"",%progbits

.text
.p2align 2
// Explicit forms: two modifiers must agree across different instruction encodings.
.macro lr_fixture name, sign, finish, reg=0, plain_ret=0, hint=0
.global \name
.type \name,%function
\name:
    .if \reg
    adr x1, .Lsite\@
    .endif
    .if \hint
    .inst 0xd50324ff // PACM; may be a NOP on unsupported hosts.
    .endif
.Lsite\@:
    .inst \sign
    mov w0, #37
    .inst \finish
    .if \plain_ret
    ret
    .endif
.size \name, .-\name
.endm
lr_fixture duo_lr_aut_a, 0xdac1a3fe, 0xf380005f, 0, 1
lr_fixture duo_lr_aut_b, 0xdac1a7fe, 0xf3a0005f, 0, 1
lr_fixture duo_lr_reg_aut_a, 0xdac183fe, 0xdac1903e, 1, 1
lr_fixture duo_lr_reg_aut_b, 0xdac187fe, 0xdac1943e, 1, 1
lr_fixture duo_lr_reg_ret_a, 0xdac1a3fe, 0xd65f0be1, 1
lr_fixture duo_lr_reg_ret_b, 0xdac1a7fe, 0xd65f0fe1, 1
lr_fixture duo_lr_hint_a, 0xd503233f, 0x5500005f, 0, 0, 1
lr_fixture duo_lr_hint_b, 0xd503237f, 0x5520005f, 0, 0, 1
lr_fixture duo_lr_hint_bad_a, 0xd503233f, 0x5500003f, 0, 0, 1
lr_fixture duo_lr_hint_bad_b, 0xd503237f, 0x5520003f, 0, 0, 1

.macro lr_regs name, sign, auth
.global \name
.type \name,%function
\name:
    mov x17, x30
    mov x16, sp
    adr x15, \name
    .inst \sign
    cmp x17, x30
    b.eq .Lunchanged\@
    .inst \auth
    cmp x17, x30
    mov w0, #0
    mov w1, #37
    csel w0, w1, w0, eq
    ret
.Lunchanged\@:
    mov w0, #0
    ret
.size \name, .-\name
.endm
lr_regs duo_lr_regs_a, 0xdac18bfe, 0xdac1bbfe
lr_regs duo_lr_regs_b, 0xdac18ffe, 0xdac1bffe
.section .note.GNU-stack,"",%progbits
