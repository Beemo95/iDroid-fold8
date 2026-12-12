// SPDX-License-Identifier: GPL-3.0-or-later
.text
.p2align 2
.arch_extension pauth
.macro pacfn name, op
.global \name
.type \name,%function
\name:
    \op x0, x1
    ret
.size \name, .-\name
.endm
pacfn duo_sign_ia, pacia
pacfn duo_sign_da, pacda
pacfn duo_sign_ib, pacib
pacfn duo_sign_db, pacdb
pacfn duo_auth_ia, autia
pacfn duo_auth_da, autda
pacfn duo_auth_ib, autib
pacfn duo_auth_db, autdb
.section .note.GNU-stack,"",%progbits
