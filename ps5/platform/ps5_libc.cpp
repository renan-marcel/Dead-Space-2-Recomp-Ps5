// PS5: libc functions no module a title loads exports, defined inside the title.
//
// ps5/tools/link.sh keeps these names local (the native tool refuses a title that exports libc
// names), as PS5 Longshot Plus does in host/ps5/longshot_ps5.c and its link.sh's local map.
// Without them the link stops: "imports that no module a title loads exports (null at run time)".
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sys/types.h>
#include <unistd.h>

extern "C" {

// No terminal on the console: standard error goes to klog. Callers: spdlog's color sinks.
int isatty(int fd) {
  (void)fd;
  return 0;
}

// No processes on the console. Fails as a POSIX system without fork would.
pid_t fork(void) {
  errno = ENOSYS;
  return -1;
}

// Path limits (libc++'s std::filesystem): FreeBSD's PATH_MAX and NAME_MAX; anything else is unknown.
long pathconf(const char* path, int name) {
  (void)path;
  switch (name) {
    case _PC_PATH_MAX: return 1024;
    case _PC_NAME_MAX: return 255;
  }
  errno = EINVAL;
  return -1;
}

// A title may not chdir, and the console's getcwd import lands on an address that is not code
// (mgs-snakes' first boot crashed in it). std::filesystem::current_path() answers the title
// folder, the same /app0 that GetExecutableFolder() reports.
char* getcwd(char* buffer, size_t size) {
  static constexpr char kDir[] = "/app0";
  constexpr size_t length = sizeof(kDir) - 1;
  if (!buffer) {
    size = size ? size : length + 1;
    buffer = static_cast<char*>(std::malloc(size));
    if (!buffer) {
      errno = ENOMEM;
      return nullptr;
    }
  }
  if (length + 1 > size) {
    errno = ERANGE;
    return nullptr;
  }
  std::memcpy(buffer, kDir, length + 1);
  return buffer;
}

}  // extern "C"
