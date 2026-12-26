# Rollback and anti-rollback

These are two different things:
- **Rollback** (safety): a broken new image goes back to the previous one by itself.
- **Anti-rollback** (security): an attacker cannot install an old image on purpose.

## Rollback: trial boot
1. A new image starts unconfirmed.
2. Before each trial boot the bootloader writes one `trial[]` word and starts the IWDG.
3. A healthy app kicks the IWDG and writes `confirmed = 0` after 5 s.
4. A hanging app is reset by the IWDG. After 3 trials the bootloader writes `bad`.
5. `pick_slot()` then chooses the other slot.

Tested by building the app with `BROKEN_TEST` (hangs on purpose): 3 trials,
then the previous slot booted.

## Version vs sec_version
| | version | sec_version |
|---|---|---|
| Purpose | features | security fixes |
| Lower one allowed? | yes, with `--downgrade` | never |
| Raised when | every release | only after a security fix |

## Anti-rollback counter
Sector 4 (0x0801_0000) is a row of 32-bit words, erased to 0xFFFFFFFF once.
```
min_sec = number of words that are not 0xFFFFFFFF
raise   = write the next 0xFFFFFFFF word to 0
```
- It can only go up: no erase is ever done by the bootloader.
- A half-written word counts as used, so a power cut can only move it up.
- 16,384 words: far more security fixes than a product will ever need.

## When min_sec goes up
Only when the bootloader boots a slot that is already **confirmed**.
If it went up at upload time and the new image then failed, the bootloader
could not roll back to the older image.

Tested: v3 with sec 2 confirmed → `min_sec = 2`; then v4 with sec 1 (newer
version, older sec_version) → `REJECT sec_version too old`.

## Production note
Real chips keep this counter in OTP fuses (STM32 OTP area, i.MX/STM32MP1 fuses).
Sector 4 is used here so the dev board can be reset to zero.
