# wine-stack-fix

An `LD_PRELOAD` shim that fixes EasyAntiCheat (EAC) thread stack overflow crashes
in Wine / GE-Proton when playing **Watch Dogs 2** (Ubisoft Connect) on Linux.

Tested with **GE-Proton10-34** + **umu-launcher 1.4.0** on a session running
multiple consecutive online missions without a single crash.

---

## The problem

When connecting to an online session in Watch Dogs 2 under Wine/Proton, the game
crashes after roughly 10 minutes — always on the second (or later) lobby join,
never during solo play.

The root cause is a chain of three things:

1. EAC calls `CreateThread(NULL, 0x100000, ...)` — an explicit **1 MB** stack.
2. Under Wine's wow64 thunking layer, EAC's P2P session-init code runs deep enough
   to overflow that 1 MB stack (`virtual_setup_exception stack overflow 2688 bytes
   addr 0x6ffffd4b849c`).
3. The overflowing thread dies and leaves EAC's heap in a partially-initialised
   state. When EAC runs its full integrity scan on the next session join
   (hundreds of `RtlInitializeCriticalSectionEx` calls), it detects the
   inconsistency and crashes the game (`MiniDumpWriteDump`).

`ulimit -s unlimited` and patching the PE header's `SizeOfStackReserve` both
have **no effect** because the `0x100000` value is passed as an explicit argument
to `CreateThread`, bypassing both.

---

## How the fix works

Wine's thread creation flow is:

```
CreateThread(NULL, 0x100000, ...)
  → NtCreateThreadEx
    → virtual_alloc_thread_stack   (allocates 1 MB via mmap)
      → pthread_attr_setstack(attr, stack_ptr, 1 MB)   ← we intercept here
        → pthread_create(...)
```

`pthread_attr_setstack` is an exported libc symbol. The shim hooks it via
`LD_PRELOAD`, detects stacks smaller than 8 MB, silently replaces them with a
fresh 8 MB `mmap` region, and passes the corrected values through.
EAC never knows anything changed.

---

## Requirements

- Linux (x86\_64)
- GCC (any modern version)
- `libdl`, `libpthread` (present on every standard Linux install)
- GE-Proton or any Wine/Proton build that uses `pthread_attr_setstack` internally
  (all current versions do)

---

## Build

```bash
git clone https://github.com/YOUR_USERNAME/wine-stack-fix.git
cd wine-stack-fix
gcc -O2 -shared -fPIC -o wine_stack_fix.so wine_stack_fix.c -ldl -lpthread
```

Or grab the pre-built `.so` from the [Releases](../../releases) page.

---

## Install

```bash
mkdir -p ~/.local/lib
cp wine_stack_fix.so ~/.local/lib/wine_stack_fix.so
```

---

## Configure (Lutris + umu-launcher)

Open Lutris, right-click Watch Dogs 2 → **Configure** →
**System options** → **Environment variables**, and add:

| Key | Value |
|-----|-------|
| `LD_PRELOAD` | `/home/YOUR_USERNAME/.local/lib/wine_stack_fix.so` |
| `WINEDLLOVERRIDES` | `ntlm=b;kerberos=b` |

Also make sure these are set (added during the debugging process):

| Key | Value |
|-----|-------|
| `GAMEID` | `2328190` |
| `PROTON_EAC_RUNTIME` | `1` |

`WINEDLLOVERRIDES=ntlm=b;kerberos=b` tells Wine to use its built-in auth stubs
immediately instead of searching for `ntlm_auth` inside the Steam Runtime
container (where it can't be found), reducing unnecessary call-stack depth.

`PROTON_EAC_RUNTIME=1` tells GE-Proton to use the native Linux EAC runtime for
session management, so the startup stack overflow in the Windows EAC code is
non-fatal.

---

## Verifying it works

Launch the game and check the Lutris log. The fix is working if:

- `virtual_setup_exception stack overflow` appears **at most once** (during
  startup, before `WatchDogs2.exe` loads) and **never during gameplay**.
- `MiniDumpWriteDump` does **not** appear anywhere in the log.
- You can join multiple online sessions back-to-back without crashing.

---

## What this does NOT fix

These errors remain in the log but are **harmless false positives**:

| Error | Reason safe to ignore |
|-------|----------------------|
| `mmdevapi: Unable to load UNIX functions` | Audio backend unreachable in steamrt3 container; voice chat disabled |
| `ZwLoadDriver winebth` | Wine has no Bluetooth driver; WD2 doesn't use Bluetooth |
| `ntlm / kerberos: no support` | Container isolation; game works fully without auth |
| `D3D11DeviceContext::SetPredication: Stub` | DXVK occlusion hint, not required |
| `rawinput: add_device Failed` | Gamepad overlay disconnects at shutdown, not during play |
| `service: device_notify_proc error 1726` | Standard Wine wineserver teardown artifact |

---

## Tested environment

| Component | Version |
|-----------|---------|
| OS | Arch Linux (x86\_64) |
| Proton | GE-Proton10-34 |
| Launcher | Lutris + umu-launcher 1.4.0 |
| GPU | NVIDIA GeForce GTX 1660 SUPER |
| Driver | NVIDIA 610.43.2 |
| DXVK | 2.6.2 |
| Game | Watch Dogs 2 (Ubisoft Connect) |

---

## Contributing

If this works for you with a different game, Proton version, or distro — PRs and
issues are welcome. The shim is generic and should help any Wine game where EAC
or another module spawns threads with undersized stacks.

---

## License

[MIT](LICENSE)
