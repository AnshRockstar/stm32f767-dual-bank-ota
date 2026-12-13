"""ota.py - put the board in update mode and send the right .bin."""
import struct
import sys
import time
import serial                                # pip install pyserial

ACK, NACK = 0x79, 0x1F
CHUNK = 256


def fail(msg):
    print("FAIL:", msg)
    sys.exit(1)


def wait_for(ser, marker, timeout):
    """Print board lines; return the line containing `marker`, or None."""
    end = time.time() + timeout
    while time.time() < end:
        line = ser.readline().decode(errors="replace").strip()
        if line:
            print("  <", line)
        if marker in line:
            return line
    return None


def wait_ack(ser, timeout):
    """Read exactly one byte; True if it is ACK. Prints anything else."""
    ser.timeout = timeout
    b = ser.read(1)
    ser.timeout = 0.5
    if b != bytes([ACK]):
        extra = ser.read(64)                  # grab anything else that arrived
        print(f"  ! got {b!r} {extra!r}  (0x1f = NACK, b'' = timeout)")
    return b == bytes([ACK])


def main():
    if len(sys.argv) != 4:
        fail("usage: python ota.py COM5 <SlotA.bin> <SlotB.bin>")
    port, bin_a, bin_b = sys.argv[1:4]

    with serial.Serial(port, 115200, timeout=0.5) as ser:
        ser.reset_input_buffer()

        # 1. Ask the app to reboot into the bootloader
        print("> sending 'U'")
        ser.write(b"U")
        line = wait_for(ser, "target = slot", 5)
        if not line or not wait_for(ser, "READY", 2):
            fail("bootloader did not answer (is the app running?)")
        target = line[-1]                        # 'A' or 'B'

        # 2. Pick the build that matches the empty slot
        image = open(bin_a if target == "A" else bin_b, "rb").read()
        print(f"> target slot {target}, sending {len(image)} bytes")

        # 3. START: size, little-endian. The erase takes a few seconds
        ser.write(b"S" + struct.pack("<I", len(image)))
        if not wait_ack(ser, 20):
            fail("start/erase rejected")

        # 4. DATA: 256-byte packets, XOR checksum, 5 tries each
        for off in range(0, len(image), CHUNK):
            chunk = image[off:off + CHUNK]
            x = 0
            for b in chunk:
                x ^= b
            pkt = b"D" + struct.pack("<IH", off, len(chunk)) + chunk + bytes([x])
            for _ in range(5):
                ser.write(pkt)
                if wait_ack(ser, 2):
                    break
                time.sleep(0.1)
                ser.reset_input_buffer()
            else:
                fail(f"packet at offset {off} rejected 5 times")
            print(f"\r  {off + len(chunk)}/{len(image)} bytes", end="")
        print()

        # 5. END: the bootloader checks size + reset vector, then jumps
        ser.write(b"E")
        ser.timeout = 3
        reply = ser.read(1) + ser.read_until(b"\n")
        ser.timeout = 0.5
        print("  <", reply)
        if reply[:1] == bytes([ACK]) or b"written" in reply:
            print("OK: update done")
        else:
            fail("end rejected (wrong build for this slot?)")


if __name__ == "__main__":
    main()