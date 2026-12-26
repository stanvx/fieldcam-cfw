"""Replay the captured XYX updater on in-memory media only. Requires the private build."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path

from emu_core import CPU, Mem, RAM0

ROOT = Path(__file__).resolve().parents[2]


def replay(stock, candidate):
    assert len(stock) == len(candidate) == 0x400000
    assert stock[:0x200] == candidate[:0x200]
    assert stock[0x17434:0x17854] == candidate[0x17434:0x17854]
    assert stock[0x1e1000:] == candidate[0x1e1000:]
    mem = Mem()
    mem.ram[:0x6e9e0] = stock[0x2200:0x70be0]
    mem.w(RAM0 + 0x75e38 + 5, 1, 4)
    sd = BytesIO(candidate)
    flash = bytearray(stock)
    writes, reads = [], []
    status = []

    def open_file(c):
        at = c.r[3] - RAM0
        assert mem.ram[at:at+12] == b"DestBin.bin\0" and c.r[4] == 1
        return 3

    def erase(c):
        assert not writes and flash == stock
        flash[:] = b"\xff" * len(stock)

    def transfer(c):
        address, ptr, n = c.r[3:6]
        buf = memoryview(mem.ram)[ptr-RAM0:ptr-RAM0+n]
        assert len(buf) == n
        if c.pc == RAM0 + 0x5441c:
            assert address == 3
            return sd.readinto(buf)
        assert address + n <= len(flash)
        if c.pc == RAM0 + 0x32d1c:
            assert flash[address:address+n] == b"\xff" * n
            writes.append((address, n))
            flash[address:address+n] = buf
        else:
            reads.append((address, n))
            buf[:] = flash[address:address+n]

    # The factory updater compares all 4 MiB itself. Only peripheral calls are simulated.
    stubs = {RAM0+offset: lambda c: 0 for offset in (
        0x54204, 0x1feb8, 0x216c8, 0x1fc80, 0x21694, 0x201c0, 0x2181c, 0x217bc,
        0x431f0, 0x239e8, 0x1c064, 0x15234, 0x543a4, 0x344ac, 0x1bfc8)}
    services = {
        0x542dc: open_file, 0x54808: lambda c: len(candidate), 0x343dc: lambda c: RAM0+0xb0000,
        0x32e88: erase, 0x5450c: lambda c: sd.seek(c.r[4], c.r[5]), 0x5441c: transfer,
        0x32d1c: transfer, 0x32bd4: transfer, 0x0ad80: lambda c: status.append(c.r[18]),
    }
    stubs.update({RAM0+k: v for k, v in services.items()})
    cpu = CPU(mem, stubs)
    cpu.r[1] = RAM0+0x1f0000
    result = cpu.call(RAM0+0x15274, [], limit=60000000)
    assert status == [0] and result == 0
    assert writes[0][0] == 512 and writes[-1] == (0, 512)
    assert sum(n for _, n in writes) == len(candidate) and flash == candidate
    assert reads == [(offset, 2048) for offset in range(0, len(candidate), 2048)]
    print(f"PASS  Emulated factory update and shutdown request, {cpu.steps:,} instructions")
    print(f"PASS  {len(writes)} writes, header last, {len(reads)} verification reads")
    print(f"PASS  {len(flash):,} bytes matched, SHA-256 {sha256(flash).hexdigest()}")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Smoke test requires assertions")
    replay((ROOT / "firmware/dumps/xyx4m_stock_original.bin").read_bytes(),
           (ROOT / "build/sd_card/DestBin.bin").read_bytes())
