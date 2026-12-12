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
