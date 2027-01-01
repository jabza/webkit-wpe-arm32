/* Counts instructions, almost for free, into the file named by to=: of all threads, then of each, the main one first. Needs QEMU's own
 * qemu-plugin.h of the same version: gcc -shared -fPIC -O2 $(pkg-config --cflags glib-2.0) -I. -o insn.so insn.c */
#include <glib.h>
#include <qemu-plugin.h>
#include <stdio.h>
#include <string.h>
QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
static struct qemu_plugin_scoreboard* board; static qemu_plugin_u64 insns; static char path[512];
static void translated(qemu_plugin_id_t id, struct qemu_plugin_tb* tb) {
    qemu_plugin_register_vcpu_tb_exec_inline_per_vcpu(tb, QEMU_PLUGIN_INLINE_ADD_U64, insns, qemu_plugin_tb_n_insns(tb));
}
static void done(qemu_plugin_id_t id, void* d) {
    FILE* f = fopen(path, "w"); if (!f) return;
    int n = qemu_plugin_num_vcpus();
    fprintf(f, "%llu", (unsigned long long)qemu_plugin_u64_sum(insns));
    for (int i = 0; i < n; i++) fprintf(f, " %llu", (unsigned long long)qemu_plugin_u64_get(insns, i));
    fprintf(f, "\n"); fclose(f);
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t* info, int argc, char** argv) {
    snprintf(path, sizeof path, "%s", argc ? strchr(argv[0], '=') + 1 : "insn.txt");
    board = qemu_plugin_scoreboard_new(sizeof(uint64_t)); insns = qemu_plugin_scoreboard_u64(board);
    qemu_plugin_register_vcpu_tb_trans_cb(id, translated); qemu_plugin_register_atexit_cb(id, done, NULL); return 0;
}
