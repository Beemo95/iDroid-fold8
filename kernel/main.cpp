// SPDX-License-Identifier: GPL-3.0-or-later

// ikernel: runs one iOS program from the firmware root with this process as its kernel.
//
//   ikernel --root DIR [--log trap,missing,load,vm,path] [-e KEY=VALUE]... /guest/path [args...]
#include <cstdint>
#include <dirent.h>
#include <signal.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "battery.h"
#include "darwin.h"
#include "torch.h"
#include "gpu.h"
#include "hostlink.h"
#include "identity.h"
#include "commpage.h"
#include "loader.h"
#include "duo_loader.h"
#include "duo_runtime.h"
#include "duo_macho.h"
#include "duo_entry.h"
#include "duo_pac.h"
#include "duo_pac_policy.h"
#include "duo_gate.h"
#include "duo_gpu_mode.h"
#include "log.h"
#include "formatter_open.h"
#include "path.h"
#include "signals.h"
#include "threads.h"
#include "ipc.h"
#include "iokit.h"
#include "shm.h"
#include "proc.h"
#include "iokit.h"
#include "iosurface.h"
#include "memobj.h"
#include "vm.h"

using namespace idroid;

namespace idroid {
char g_exe_path[1024];
}

namespace {

void usage() {
  fprintf(stderr,
          "usage: ikernel --root DIR [--log trap,missing,load,vm,path] [-e KEY=VALUE]... "
          "[--phone-display WxH@SCALE] [--panel WxH[@PPI]] [--touch-rotate DEG] [--panel-port N] [--refresh HZ] [--gpu SOCKET | --gpu-record FILE] [--gpu-not PROGRAM]... "
          "[--scratch DIR] [--battery-socket PATH] [--torch-socket PATH] [--duo-experimental] [--duo-gpu-apps | --duo-gpu-compositor] "
          "/guest/program [args...]\n");
  exit(2);
}

uint32_t parse_log(const char* s) {
  uint32_t m = 0;
  struct { const char* n; Log l; } kNames[] = {
      {"trap", Log::kTrap}, {"missing", Log::kMissing}, {"load", Log::kLoad},
      {"vm", Log::kVm}, {"path", Log::kPath}, {"enter", Log::kEnter}, {"caller", Log::kCaller},
      {"frames", Log::kFrames}};
  char buf[256];
  snprintf(buf, sizeof buf, "%s", s);
  for (char* tok = strtok(buf, ","); tok; tok = strtok(nullptr, ","))
    for (auto& n : kNames)
      if (strcmp(tok, n.n) == 0) m |= static_cast<uint32_t>(n.l);
  return m;
}

// Until the guest's handlers are in place: a system call the host's own seccomp filter
// rejects (an Android app's processes run under one) would end the process silently.
void host_rejects_syscall(int, siginfo_t* si, void*) {
  char line[96];
  int n = snprintf(line, sizeof line, "ikernel: the host's seccomp filter rejects system call %d\n", si->si_syscall);
  if (write(2, line, static_cast<size_t>(n)) < 0) {}
  _exit(126);
}

}  // namespace

int main(int argc, char** argv) {
  // Diagnostics only, before guest initialization or seccomp.
  if (argc == 3 && (!strcmp(argv[1], "--duo-runtime-check") ||
                    !strcmp(argv[1], "--duo-image-check") ||
                    !strcmp(argv[1], "--duo-entry-check"))) {
    const bool entry = !strcmp(argv[1], "--duo-entry-check");
    const bool images = entry || !strcmp(argv[1], "--duo-image-check");
    log_init();
    path::set_root(argv[2]);
    vm::reserve_all();
    std::string error;
    if (!duo_runtime::prepare(loader::g_cache, error)) {
      fprintf(stderr, "Duo runtime check: %s\n", error.c_str());
      return 1;
    }
    const auto& cache = loader::g_cache;
    printf("Duo runtime prepared: base=%#llx dyld=%#llx entry=%#llx dynamic=%#llx size=%#llx; execution NOT RUN\n",
           (unsigned long long)cache.base, (unsigned long long)cache.dyld_mh,
           (unsigned long long)cache.dyld_entry,
           (unsigned long long)(cache.base+cache.dynamic_offset),
           (unsigned long long)cache.dynamic_size);
    fflush(stdout);
    if (images) {
      loader::Image launchd{}, dyld{};
      if (!duo_macho::map_image("/sbin/launchd", 2, launchd)) {
        fprintf(stderr, "Duo image check: launchd mapping failed\n");
        return 1;
      }
      printf("Duo launchd mapped: mh=%#llx\n", (unsigned long long)launchd.mh);
      fflush(stdout);
      if (!duo_macho::map_image("/usr/lib/dyld", 7, dyld)) {
        fprintf(stderr, "Duo image check: dyld mapping failed\n");
        return 1;
      }
      printf("Duo standalone dyld mapped: mh=%#llx entry=%#llx; execution NOT RUN\n",
             (unsigned long long)dyld.mh, (unsigned long long)dyld.entry);
      if (entry) {
        commpage::install();
        printf("Duo commpage prepared using conservative CPU family; ABI NOT VERIFIED\n");
        uint64_t sp = 0;
        // Diagnostic only: no Mach thread port has been allocated.
        if (!duo_entry::prepare_stack(launchd, cache, "/sbin/launchd", 0, sp)) {
          fprintf(stderr, "Duo entry check: stack preparation failed\n");
          return 1;
        }
        printf("Duo entry prepared: pc=%#llx sp=%#llx; thread port not allocated, execution NOT RUN\n",
               (unsigned long long)dyld.entry, (unsigned long long)sp);
      }
    }
    return 0;
  }
  if (argc == 2 && !strcmp(argv[1], "--duo-pac-lifecycle-check")) {
    const bool ok = duo_pac_policy::lifecycle_check();
    printf("Duo native address PAC fork/thread domain: %s\n", ok ? "pass" : "not proven");
    return ok ? 0 : 1;
  }
  if (argc == 2 && !strcmp(argv[1], "--duo-pac-check")) {
    bool ok = duo_pac::available();
    printf("Native IA/DA PAC round trip: %s\n", ok ? "pass" : "not proven");
    return ok ? 0 : 1;
  }
  if (argc == 3 && (!strcmp(argv[1], "--duo-cache-stage-check") ||
                    !strcmp(argv[1], "--duo-cache-pac-stage-check") ||
                    !strcmp(argv[1], "--duo-cache-placement-check"))) {
    const bool place = !strcmp(argv[1], "--duo-cache-placement-check");
    const bool use_pac = place || !strcmp(argv[1], "--duo-cache-pac-stage-check");
    if (use_pac && !duo_pac::available()) {
      fprintf(stderr, "Duo cache: native IA/DA signing not proven\n");
      return 1;
    }
    // In this standalone diagnostic the process exclusively owns the guest
    // reservation. Reserve before staging so scratch mappings cannot occupy it.
    if (place) {
      printf("Duo placement: reserving guest VM\n");
      fflush(stdout);
      vm::reserve_all();
    }
    duo_mapping::Set staged;
    duo_loader::Info info;
    std::string error;
    if (!duo_loader::prepare(argv[2], staged, info, use_pac ? duo_pac::sign : nullptr, nullptr, error)) {
      fprintf(stderr, "Duo cache stage check: %s\n", error.c_str());
      return 1;
    }
    printf("Duo cache staged: %zu files, %zu mappings; no guest execution\n", info.files, info.mappings);
    fflush(stdout);
    if (place) {
      if (!duo_loader::install_in_reserved_guest(staged) ||
          vm::is_free(info.mh, 4) || vm::is_free(info.entry, 4)) {
        fprintf(stderr, "Duo placement: failed (mapping or allocator)\n");
        return 1;
      }
      printf("Duo cache placed: base=%#llx dyld=%#llx entry=%#llx; dynamic region and execution NOT RUN\n",
             (unsigned long long)info.base, (unsigned long long)info.mh, (unsigned long long)info.entry);
    }
    return 0;
  }
  {
    struct sigaction sa{};
    sa.sa_sigaction = host_rejects_syscall;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSYS, &sa, nullptr);
  }
  const char* root = nullptr;
  const char* display = nullptr;
  const char* torch_socket = nullptr;
  const char* gpu_record = nullptr;
  const char* gpu_host = nullptr;
  const char* scratch = nullptr;
  const char* battery_socket = nullptr;
  const char* panel_spec = nullptr;
  int first_pid = -1;
  bool duo_experimental = false, duo_gpu_apps = false, duo_gpu_compositor = false;
  const char* envs[64];
  int nenv = 0;
  envs[nenv++] = "PATH=/usr/bin:/bin:/usr/sbin:/sbin";
  envs[nenv++] = "HOME=/var/root";
  envs[nenv++] = "TMPDIR=/tmp/";
  int i = 1;
  for (; i < argc && argv[i][0] == '-'; ++i) {
    if (!strcmp(argv[i], "--duo-experimental")) duo_experimental = true;
    else if (!strcmp(argv[i], "--duo-gpu-apps")) duo_gpu_apps = true;
    else if (!strcmp(argv[i], "--duo-gpu-compositor")) duo_gpu_compositor = true;
    else if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
    else if (!strcmp(argv[i], "--log") && i + 1 < argc) g_log_mask |= parse_log(argv[++i]);
    else if (!strcmp(argv[i], "-e") && i + 1 < argc && nenv < 62) envs[nenv++] = argv[++i];
    else if (!strcmp(argv[i], "--guest-env") && i + 1 < argc && proc::g_nguest_env < 16)
      proc::g_guest_env[proc::g_nguest_env++] = argv[++i];
    else if (!strcmp(argv[i], "--probe-after") && i + 1 < argc) g_probe_after = static_cast<uint32_t>(atoi(argv[++i]));
    else if (!strcmp(argv[i], "--poke") && i + 1 < argc) {
      char* end;
      uint64_t addr = strtoull(argv[++i], &end, 16);
      if (*end == '=') poke_add(addr, static_cast<uint32_t>(strtoul(end + 1, nullptr, 16)));
    }
    else if (!strcmp(argv[i], "--probe") && i + 1 < argc) {
      char* end;
      uint64_t addr = strtoull(argv[++i], &end, 16);
      int hits = 1, reg = -1;
      long long off = 0, off2 = INT64_MIN;
      if (*end == ':') hits = static_cast<int>(strtol(end + 1, &end, 10));
      if (*end == ':') reg = static_cast<int>(strtol(end + 1, &end, 10));
      if (*end == ':') off = strtoll(end + 1, &end, 16);
      if (*end == ':') off2 = strtoll(end + 1, &end, 16);
      probe_add(addr, hits, reg, off, off2);
    }
    else if (!strcmp(argv[i], "--pid") && i + 1 < argc) first_pid = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--phone-display") && i + 1 < argc) display = argv[++i];
    else if (!strcmp(argv[i], "--panel") && i + 1 < argc) panel_spec = argv[++i];
    else if (!strcmp(argv[i], "--torch-socket") && i + 1 < argc) torch_socket = argv[++i];
    else if (!strcmp(argv[i], "--touch-rotate") && i + 1 < argc) {
      const int deg = atoi(argv[++i]);
      if (deg == 0 || deg == 90 || deg == 180 || deg == 270) iokit::g_touch_rotate = deg;
    }
    else if (!strcmp(argv[i], "--panel-port") && i + 1 < argc) hostlink::g_port = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--battery-socket") && i + 1 < argc) battery_socket = argv[++i];
    else if (!strcmp(argv[i], "--refresh") && i + 1 < argc) {
      // The panel's refresh rate. The framebuffer here reports no timing, so Core Animation
      // takes its display's beat from its default (60 a second) or from this variable of its
      // render server's environment; its clients learn the rate from the server.
      const int hz = atoi(argv[++i]);
      static char beat[40];
      if (hz >= 10 && hz <= 240) {
        hostlink::g_refresh_hz = hz;
        snprintf(beat, sizeof beat, "CA_HEARTBEAT_RATE=%d", hz);
        proc::g_panel_env = beat;
      }
    }
    else if (!strcmp(argv[i], "--gpu-record") && i + 1 < argc) gpu_record = argv[++i];
    else if (!strcmp(argv[i], "--gpu") && i + 1 < argc) gpu_host = argv[++i];
    else if (!strcmp(argv[i], "--gpu-not") && i + 1 < argc) gpu::keep_from(argv[++i]);
    else if (!strcmp(argv[i], "--scratch") && i + 1 < argc) scratch = argv[++i];
    else if (!strcmp(argv[i], "--only") && i + 1 < argc) snprintf(g_log_only, sizeof g_log_only, "%s", argv[++i]);
    else usage();
  }
  if (!root || i >= argc) usage();
  envs[nenv] = nullptr;
  const char* program = argv[i];
  snprintf(g_exe_path, sizeof g_exe_path, "%s", program);

  log_init();
  formatter_open::watch.init(getenv("IDROID_DUO_FORMAT_OPEN_TRACE"), duo_experimental, program);
  if (scratch) path::set_shm_parent(scratch);
  path::set_root(root);
  const auto& guest = identity::get();
  const auto guest_mode = duo_pac_policy::mode(guest.machine, guest.board);
  if (guest_mode == duo_pac_policy::Mode::invalid)
    fatal("Duo identity mismatch");
  if (guest_mode == duo_pac_policy::Mode::native) {
    if (!duo_experimental) fatal("V68AP requires explicit --duo-experimental");
    if (!duo_gpu_mode::allowed(duo_gpu_apps, duo_gpu_compositor, gpu_host != nullptr, gpu_record != nullptr,
                               gpu::kept_from("backboardd"), gpu::kept_from("SpringBoard"),
                               gpu::kept_from("cameracaptured")))
      fatal("Duo experimental boot: inconsistent GPU mode, host or process exclusions");
    logf("Duo GPU mode: %s", duo_gpu_compositor ? "compositor/readback" : duo_gpu_apps ? "apps" : "CPU");
    if (strcmp(guest.os_version, "27.2.1") || strcmp(guest.os_build, "24B91034"))
      fatal("Duo experimental boot: unsupported firmware");
    // Before shared memory initialization or guest signal handlers, verify the
    // native instructions and key lifecycle in isolated host child processes.
    const bool lifecycle = duo_pac_policy::prepare_lifecycle();
    fprintf(stderr, "Duo PAC lifecycle: %s\n", lifecycle ? "pass" : "not proven");
    const bool instructions = duo_gate::native_check();
    fprintf(stderr, "Duo instruction compatibility: %s\n", instructions ? "pass" : "not proven");
    if (!lifecycle || !instructions)
      fatal("Duo experimental boot: PAC lifecycle=%s; instruction compatibility=%s",
            lifecycle ? "pass" : "not proven", instructions ? "pass" : "not proven");
    logf("Duo experimental compatibility gate passed; guest execution remains unverified");
  } else if (duo_experimental || duo_gpu_apps || duo_gpu_compositor) {
    fatal("--duo-experimental requires the pinned V68AP root");
  }
  if (display) {
    if (!identity::configure_display(display)) usage();
    const auto& phone = identity::get();
    iokit::g_panel_width = phone.panel_width;
    iokit::g_panel_height = phone.panel_height;
    iokit::g_panel_ppi = phone.panel_ppi;
  }
  if (panel_spec) {
    uint32_t w = 0, h = 0, ppi = 0;
    int end = 0;
    const int n = sscanf(panel_spec, "%4ux%4u@%4u%n", &w, &h, &ppi, &end);
    if (n != 3) {
      end = 0;
      if (sscanf(panel_spec, "%4ux%4u%n", &w, &h, &end) != 2 ||
          panel_spec[end] != '\0') usage();
      ppi = identity::get().panel_ppi;
    } else if (panel_spec[end] != '\0') usage();
    if (guest_mode == duo_pac_policy::Mode::native) usage();
    if (identity::phone()) {
      if (!identity::override_phone_panel(w, h, ppi)) usage();
    } else if (w < 320 || w > 4096 || h < 320 || h > 4096 || ppi < 120 || ppi > 1000) usage();
    iokit::g_panel_width = w;
    iokit::g_panel_height = h;
    iokit::g_panel_ppi = ppi;
    logf("ikernel: panel %ux%u@%u", w, h, ppi);
  }
  // Determine System-volume seal policy from the host-selected guest root.
  darwin::g_macos_ssv = identity::mac();
  {
    // The volume link's socket, beside the root (the app's files directory): a filesystem
    // socket there is this app's alone, its directory being 0700.
    std::string d(root);
    size_t slash = d.find_last_of('/');
    if (slash != std::string::npos) d.resize(slash);
    hostlink::g_volume_socket = strdup((d + "/volume.sock").c_str());
  }
  {
    // A boot starts with no POSIX shared memory objects.
    const char* cmd = path::shm_dir();
    if (DIR* d = opendir(cmd)) {
      while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        char f[path::kMax + 300];
        snprintf(f, sizeof f, "%s/%s", cmd, e->d_name);
        unlink(f);
      }
      closedir(d);
    }
  }
  shm::init();
  iokit::init_panel_power();
  battery::init();  // before the first fork: every guest process reads the same report
  iokit::init();
  if (battery_socket && hostlink::serve_battery(battery_socket) && !battery::wait_for_report())
    logf("ikernel: battery link: no initial reading");
  torch::init();
  if (torch_socket) hostlink::serve_torch(torch_socket);
  // launchd is pid 1; other first programs (tests) get an ordinary pid, since pid 1
  // makes dyld point stdin/stdout/stderr at /dev/null.
  if (first_pid < 0) first_pid = strcmp(program, "/sbin/launchd") == 0 ? 1 : 100;
  ipc::init(first_pid);
  proc::init_first(first_pid);
  memobj::init();
  iosurface::init();
  iokit::init_input();
  // A GPU device recorded on a host: the accelerator Metal finds answers for it.
  if (gpu_host ? !gpu::use_host(gpu_host) : gpu_record && !gpu::use_record(gpu_record)) exit(2);
  vm::reserve_all();
  install_signal_handlers();
  install_seccomp();
  char* gargv[64];
  int gargc = 0;
  for (int k = i; k < argc && gargc < 63; ++k) gargv[gargc++] = argv[k];
  gargv[gargc] = nullptr;
  proc::exec_image(program, gargv, envs);
}
