// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone native probe. Does not open a guest root or alter PAC settings.
#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/auxv.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

// All fixtures have the same ABI; PAC fixtures ignore their arguments.
typedef uint64_t (*fixture)(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_addpt(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_subpt(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_maddpt(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_msubpt(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_paca(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_pacb(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_paca_bad_site(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_pacb_bad_site(uint64_t, uint64_t, uint64_t);

extern uint64_t duo_lr_aut_a(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_aut_b(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_reg_aut_a(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_reg_aut_b(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_reg_ret_a(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_reg_ret_b(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_hint_a(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_hint_b(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_regs_a(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_regs_b(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_hint_bad_a(uint64_t, uint64_t, uint64_t);
extern uint64_t duo_lr_hint_bad_b(uint64_t, uint64_t, uint64_t);

enum outcome { MATCH, MISMATCH, ILLEGAL, FAULT, ERROR };
static enum outcome run(const char *name, fixture fn, uint64_t a, uint64_t b,
                        uint64_t c, uint64_t expected) {
    pid_t pid = fork();
    if (pid == 0) {
        struct rlimit no_core = {0, 0};
        if (setrlimit(RLIMIT_CORE, &no_core) != 0) _exit(2);
        alarm(3);
        _exit(fn(a, b, c) == expected ? 0 : 1);
    }
    int status = 0;
    pid_t got;
    if (pid < 0) {
        printf("%s=error fork\n", name);
        return ERROR;
    }
    do { got = waitpid(pid, &status, 0); } while (got < 0 && errno == EINTR);
    if (got != pid) {
        printf("%s=error waitpid\n", name);
        return ERROR;
    }
    if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        printf("%s=signal:%d\n", name, sig);
        if (sig == SIGILL) return ILLEGAL;
        if (sig == SIGSEGV || sig == SIGBUS) return FAULT;
        return ERROR;
    }
    if (!WIFEXITED(status)) return ERROR;
    int code = WEXITSTATUS(status);
    printf("%s=%s\n", name, code == 0 ? "match" : code == 1 ? "mismatch" : "error");
    return code == 0 ? MATCH : code == 1 ? MISMATCH : ERROR;
}

int main(void) {
    const uint64_t base = UINT64_C(0x100000000);
    printf("hwcap=%#lx hwcap2=%#lx\n", getauxval(AT_HWCAP), getauxval(AT_HWCAP2));
    enum outcome add = run("addpt", duo_addpt, base, 7, 0, base + 7);
    enum outcome sub = run("subpt", duo_subpt, base, 7, 0, base - 7);
    enum outcome madd = run("maddpt", duo_maddpt, 3, 5, base, base + 15);
    enum outcome msub = run("msubpt", duo_msubpt, 3, 5, base, base - 15);
    enum outcome a = run("paciasppc_ret", duo_paca, 0, 0, 0, 37);
    enum outcome b = run("pacibsppc_ret", duo_pacb, 0, 0, 0, 37);
    // Only test rejection after the corresponding valid pair actually returned.
    enum outcome bad_a = a == MATCH ? run("paca_wrong_site", duo_paca_bad_site, 0, 0, 0, 37) : ERROR;
    enum outcome bad_b = b == MATCH ? run("pacb_wrong_site", duo_pacb_bad_site, 0, 0, 0, 37) : ERROR;
    int cpa = add == MATCH && sub == MATCH && madd == MATCH && msub == MATCH;
    int pac = a == MATCH && b == MATCH && bad_a == FAULT && bad_b == FAULT;
    const struct { const char *name; fixture fn; } lr_cases[] = {
        {"duo_lr_aut_a", duo_lr_aut_a},
        {"duo_lr_aut_b", duo_lr_aut_b},
        {"duo_lr_reg_aut_a", duo_lr_reg_aut_a},
        {"duo_lr_reg_aut_b", duo_lr_reg_aut_b},
        {"duo_lr_reg_ret_a", duo_lr_reg_ret_a},
        {"duo_lr_reg_ret_b", duo_lr_reg_ret_b},
        {"duo_lr_hint_a", duo_lr_hint_a},
        {"duo_lr_hint_b", duo_lr_hint_b},
        {"duo_lr_regs_a", duo_lr_regs_a},
        {"duo_lr_regs_b", duo_lr_regs_b},
    };
    for (unsigned i = 0; i < sizeof lr_cases / sizeof lr_cases[0]; ++i) {
        if (run(lr_cases[i].name, lr_cases[i].fn, 0, 0, 0, 37) != MATCH) pac = 0;
    }
    if (run("pacm_a_wrong_site", duo_lr_hint_bad_a, 0, 0, 0, 37) != FAULT) pac = 0;
    if (run("pacm_b_wrong_site", duo_lr_hint_bad_b, 0, 0, 0, 37) != FAULT) pac = 0;
    printf("native_scalar_cpa=%s\nnative_pauth_lr=%s\n", cpa ? "pass" : "not_proven", pac ? "pass" : "not_proven");
    // No guest boot implied. Nonzero means at least one required case was not proven.
    return cpa && pac ? 0 : 1;
}
