# AC Unity Freeze Fix (PS5)

> **Work in progress (1.1.1).** This branch replaces the method of 1.0.0, which stops being enough after about 1 h 45 of play. The fix is the one of the 1.1.0 test build, which is going through a session of more than two hours.

A PS5 payload that removes the recurring freezes of **Assassin's Creed Unity** (PS4 version 1.06, running on PS5), where the picture stops for several seconds, about once a minute, while the sound goes on.

The fix lives in memory only. No game or system file is modified, and other games are left alone.

## Status

| | |
|---|---|
| Tested on | PS5 firmware 13.60, `CUSA00663` version 01.06 |
| Before | Freezes of 9.0, 8.8 and 11.6 s in the first three minutes recorded |
| After | No freeze in a first short session. The long test is in progress |
| Other firmwares | Untested. The payload needs a firmware supported by the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) |
| Game patch | 1.06 is required. The payload compares the code of the game in memory with that patch, and applies the fix only if it matches. Otherwise it leaves the game as it is. The CUSA number does not decide |
| Regions | Tested on the US release (`CUSA00663`). The release for Europe, Australia and part of Asia (`CUSA00605`) should work if its 1.06 patch contains the same code, but is untested. The Japanese release is recognised by its title, and is untested too |

## Usage

You need a jailbroken PS5 with an ELF loader listening on port 9021, and your own copy of the game.

1. Run your jailbreak as usual, then wait about ten seconds before sending more payloads.
2. Send `acunity_freeze_fix.elf` to the console:

   ```sh
   nc -w 3 <PS5_IP> 9021 < acunity_freeze_fix.elf
   ```

3. Wait for this notification, then start the game:

   ```
   Welcome to AC Unity Freeze Fix 1.1.1
   Firmware : 13.60
   Please run the game
   ```

4. A few seconds after the game starts, you should see:

   ```
   CUSA00663
   Version : 01.06
   Freeze Fix successfully applied, enjoy!
   ```

The payload stays in the background and applies the fix again each time you start the game. It also works if the game is already running. Send it again after a console reboot. To remove the fix, close the game and restart the console.

## What causes the freezes

About once a minute, a thread of the game goes through a long text, one character at a time. Judging by its field names, this is probably the queue of usage statistics. The loop has this shape:

```c
do {
  /* does a field start at text[i]? */
  i++;
} while(i <= strlen(text));
```

`strlen()` measures the whole text again for every character, so the cost grows with the square of the length. In the captures the thread used a full core for about 50 seconds, holding a lock all along. After 45 seconds, another thread of the game needed that lock, and the picture stopped until the work was finished. The freezes also got longer during the session, because the text grows with play time.

## How the fix works

The task that reads this text starts by checking whether it is empty, and if so goes straight to its normal end. The fix makes that jump unconditional, so the text is never read. Two bytes change, at `eboot.bin + 0x4628725`:

| | Bytes | Meaning |
|---|---|---|
| Before | `0f 84` | jump if the text is empty |
| After | `90 e9` | always jump |

The payload first checks the code of the whole task, and reads the bytes back before it reports success.

Version 1.0.0 made `strlen()` faster instead. Each pass still became longer with play time, and the game stopped completely after 114 minutes.

## Offline mode

Once the fix is in place, the payload also makes 23 network functions (connection state, DNS, PSN, HTTP) answer "no network" at once. This does not fix the freezes, which happened with it too. It is kept because it is part of the tested setup and avoids useless waits on an offline console.

Its side effects: no co-op, errors in the Uplay and additional content menus, and some locked settings. To build the freeze fix alone, which has not been tested on a console:

```sh
make -C src clean all OFFLINE_MODE=0
```

## Troubleshooting

The log is written to `/data/acunity_freeze_fix.log`. If a notification says that the fix was not applied, open an issue with this file, your firmware and your game version.

## Building

Install the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk), then:

```sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
make -C src
```

| File | Role |
|---|---|
| `main.c` | Main loop and notifications |
| `game.c` | Finds the game among the processes |
| `freeze.c` | The freeze fix |
| `offline.c` | The offline mode |
| `patch.c`, `pt.c` | Reading and writing in the memory of the game |

## Credits

- [John Törnblom](https://github.com/ps5-payload-dev) for the PS5 payload SDK, and for `pt.c` and `pt.h`, taken from [elfldr](https://github.com/ps5-payload-dev/elfldr) and modified
- [shadPS4](https://github.com/shadps4-emu/shadPS4), used as a reference for the network error codes
- Developed with the help of Claude (Anthropic)

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).

## Disclaimer

This is an unofficial project, not affiliated with or endorsed by Ubisoft or Sony. It contains no game code or assets and does not bypass any copy protection. Provided without any warranty: use it at your own risk.
