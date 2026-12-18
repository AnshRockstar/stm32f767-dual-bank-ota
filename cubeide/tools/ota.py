"""ota.py - put the board in update mode and send the right .bin."""
import struct
import sys
import time
import serial                                # pip install pyserial
import zlib

IMG_MAGIC = 0x21474D49
HDR_SIZE = 0x200
ACK, NACK = 0x79, 0x1F
CHUNK = 256

def read_version(app):
    """Return the version number from the app binary."""
    i= app.find(b"VERS")
    if i<0:
        print("WARN: no VERS marker in app, using version 1")
        return 1
        
    return struct.unpack_from("<I", app, i+4)[0]





def make_image(app,version):
    """Return the header+app.  Header = magic,version,size,CR32"""
    crc = zlib.crc32(app) & 0xFFFFFFFF
    hdr = struct.pack("<IIII", IMG_MAGIC, version, len(app), crc)
    hdr+=b"\xFF"*(HDR_SIZE-len(hdr))
    print("make_image: magic=%08x version=%d size=%d crc=%08x" % (IMG_MAGIC, version, len(app), crc))
    return hdr + app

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
    """Wait up to `timeout` s for one byte; True if ACK. Never touches ser.timeout."""
    end = time.time() + timeout
    while time.time() < end:
        b = ser.read(1)                       # returns after <= 0.1 s
        if b:
            if b == bytes([ACK]):
                return True
            print(f"  ! got {b!r} {ser.read(64)!r}")
            return False
    print("  ! timeout")
    return False

def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    downgrade = "--downgrade" in sys.argv
    if len(args) != 3:
        fail("usage: python ota.py COM4 <SlotA.bin> <SlotB.bin> [--downgrade]")
    port, bin_a, bin_b = args

    with serial.Serial(port, 115200, timeout=0.1) as ser:
        ser.reset_input_buffer()

        # 1. Ask the app to reboot into the bootloader
        print("> sending 'U'")
        ser.write(b"U")
        line = wait_for(ser, "target = slot", 5)
        if not line or not wait_for(ser, "READY", 2):
            fail("bootloader did not answer (is the app running?)")
        target = line[-1]                                   # 'A' or 'B'

        # 2. Pick the build for that slot, read its version
        path = bin_a if target == "A" else bin_b
        app = open(path, "rb").read()
        version = read_version(app)
        image = make_image(app, version)
        print(f"> slot {target}: {path}  version {version}"
              f"{'  (downgrade allowed)' if downgrade else ''}")

        # 3. START: size + flags byte (bit0 = downgrade allowed)
        ser.write(b"S" + struct.pack("<IB", len(image), 1 if downgrade else 0))
        if not wait_ack(ser, 20):
            fail("start/erase rejected")

        # 4. DATA (unchanged)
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

        # 5. END: BL checks CRC + version, writes seq, reboots
        ser.write(b"E")
        reply = b""
        end = time.time() + 3
        while time.time() < end:                            # loop, never touch ser.timeout
            reply += ser.read(64)
            if b"\n" in reply and (b"rebooting" in reply or b"REJECT" in reply):
                break
        print("  <", reply)
        if b"REJECT" in reply:
            fail("lower version refused, run again with --downgrade")
        if reply[:1] == bytes([ACK]) or b"rebooting" in reply:
            print("OK: update done, board reboots into the new image (TRIAL)")
            wait_for(ser, "boot slot", 3)                   # show the BL boot line
        else:
            fail("end rejected (CRC/size wrong?)")

if __name__ == "__main__":
    main()