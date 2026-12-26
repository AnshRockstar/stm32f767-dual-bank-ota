# Boot flow

```
reset
  │
  ├─ boot_shared.magic == UPDATE (and magic_inv matches)?
  │     yes → clear note → UPDATE MODE (target = the other slot)
  │
  └─ no → boot_decide()
           │
           ├─ pick_slot(): usable = CRC ok + signature ok + not bad
           │                         + sec_version >= min_sec
           │   both usable → highest seq; tie → confirmed one; tie → A
           │   none usable → UPDATE MODE (wait for an image)
           │
           ├─ slot confirmed?  → raise min_sec to its sec_version
           │                     → jump to app
           │
           ├─ a trial word still 0xFFFFFFFF?
           │     → write it → start IWDG (~8 s) → jump to app (TRIAL n/3)
           │
           └─ all 3 trials used → write bad → pick again (other slot)
```

## Jumping to the app
1. Read the app's initial stack pointer and reset vector from slot + 0x200.
2. Disable interrupts, stop SysTick, clear pending IRQs.
3. Set `SCB->VTOR`, set MSP, branch to the reset handler.

## Asking for an update from the app
The app writes `magic_inv` and then `magic` (last) into the `.noinit` RAM
struct and resets. Two words, written in that order, so a half-written note
is never mistaken for a request.

## What the app must do
- Kick the IWDG regularly (`IWDG->KR = 0xAAAA`).
- After it has run fine for 5 s, write `confirmed = 0` in its own header.
An app that hangs or crashes is reset by the IWDG; after 3 tries the
bootloader marks it bad and boots the other slot.
