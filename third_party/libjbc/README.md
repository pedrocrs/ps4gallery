# libjbc (vendored)

Firmware-agnostic PS4 sandbox escape. PS4 Gallery uses it to gain the
privileges a mini app needs to read the capture folders and open a listening
socket. It requires a jailbroken kernel (HEN); without it the calls fail and
the app keeps its normal permissions.

## Credit

- Original author: **sleirsgoevy** — https://github.com/sleirsgoevy/ps4-libjbc
- Vendored from the fork by **bucanero** — https://github.com/bucanero/ps4-libjbc

## Local changes

- The raw syscall wrappers `open`/`close` in `jailbreak.c` were renamed to
  `jbc_sys_open`/`jbc_sys_close` so they do not shadow libc's `open`/`close`
  elsewhere in this project.
- `utils.c`/`utils.h` (mount helpers) are not vendored; they are unused here.
