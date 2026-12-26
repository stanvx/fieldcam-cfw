"""Run the private image and Arcade binary on hxsdk's OR1K-LE CPU with simulated peripherals."""
from io import BytesIO
from pathlib import Path
import sys

from emu_core import CPU, Mem, RAM0

BUILD = Path(__file__).resolve().parents[2] / "build"
SD = BUILD / "sd_only"
SYS, FB, FRAME = RAM0+0x75e38, RAM0+0x90000, RAM0+0x88000
PHOTO = "PHOTO/PHO00024.JPG"
STATE = "EXPLORER/DEX.BIN"


def run(jpeg, previous=None):
    mem = Mem()
    image = (previous or (BUILD / "DestBin.bin")).read_bytes()
    mem.ram[:0x6e9e0] = image[0x2200:0x70be0]
    mem.w(SYS+1, 1, 4)
    mem.w(SYS+5, 1, 4)
    mem.w(RAM0+0x72ba4, 4, 851126400)  # Same Monday as the C journey.
    mem.w(FRAME+4, 4, FB)
    mem.w(FRAME+8, 4, FB+76800)
    for offset, value in ((32, 320), (34, 240), (44, 320)):
        mem.w(FRAME+offset, 2, value)
    files = {p.relative_to(SD).as_posix(): p.read_bytes() for p in SD.rglob("*") if p.is_file()}
    del files["EXPLORER/QUESTS.BIN"]
    executable = "EXPLORER.BIN" if previous else "ARCADE.BIN"
    if previous:
        assert files[executable] == files["ARCADE.BIN"]
        del files["ARCADE.BIN"]
        files["STATE.BIN"] = (previous.parent / "STATE.BIN").read_bytes()
    fds, modes, frames, opened = {}, [], [], []
    heap, now = RAM0+0xb0000, 1000
    tick, ok, back = 11, 27, 36
    events = iter([tick, ok, ok, ok, tick, tick, back, back, back])

    def allocate(c):
        nonlocal heap
        addr = heap
        heap += (c.r[3]+63) & ~63
        assert heap < RAM0+0x1e0000
        return addr

    def receive(c):
        nonlocal now
        now += 200
        mem.w(c.r[4], 1, 0)
        return next(events)

    def fopen(c):
        start = c.r[3]-RAM0
        name = mem.ram[start:mem.ram.index(0, start)].decode("ascii")
        opened.append(name)
        if c.r[4] != 1:
            assert c.r[4] == 11 and name == STATE
            files[name] = b""
        if name not in files:
            return 0xffffffff
        fds[3] = (name, BytesIO(files[name]))
        return 3

    def transfer(c):
        name, handle = fds[c.r[3]]
        pos, n = c.r[4]-RAM0, c.r[5]
        assert 0 <= pos <= len(mem.ram)-n
        if c.pc == RAM0+0x54494:
            assert name == STATE
            return handle.write(mem.ram[pos:pos+n])
        data = handle.read(n)
        mem.ram[pos:pos+len(data)] = data
        return len(data)

    def close(c):
        name, handle = fds.pop(c.r[3])
        files[name] = handle.getvalue()

    def snapshot(c):
        frames.append(bytes(mem.ram[FB-RAM0:FB-RAM0+115200]))

    def acquire(c):
        mem.ram[FB-RAM0:FB-RAM0+115200] = b"\x80"*115200
        return FRAME

    def new_photo(c):
        mem.w(c.r[4], 4, FRAME+64)
        mem.ram[FRAME-RAM0+64:FRAME-RAM0+83] = PHOTO.encode()+b"\0"
        fds[3] = (PHOTO, BytesIO())
        return 3

    def encode(c):
        assert c.r[4:6] == [640, 480]
        fds[c.r[3]][1].write(jpeg)
        return 0

    # The factory dispatcher, Games trampoline, loader, relocation and app execute as compiled.
    stubs = {RAM0+offset: lambda c: 0 for offset in (
        0x431f0, 0x239e8, 0x17d34, 0x18ea4, 0x344ac, 0x22f20, 0x22ea4, 0x22e60,
        0x18fb4, 0x03adc, 0x1bfc8, 0x2540, 0x03704, 0x35ec4, 0x2b9bc, 0x39130,
        0x402f8, 0x394dc, 0x42224, 0x03f4c, 0x03e98, 0x2f8f4, 0x40908, 0x3f42c,
        0x39458, 0x33cb4, 0x33dcc, 0x403c8, 0x0bcb0, 0x0172c, 0x31fa0, 0x3268c, 0x05cb8)}
    services = {
        0x06c28: lambda c: modes.append(c.r[3]), 0x343dc: allocate,
        0x542dc: fopen, 0x5441c: transfer, 0x54494: transfer, 0x543a4: close,
        0x54808: lambda c: len(fds[c.r[3]][1].getvalue()),
        0x5450c: lambda c: fds[c.r[3]][1].seek(c.r[4], c.r[5]),
        0x1bfa8: lambda c: now, 0x1be50: receive, 0x18130: lambda c: FB,
        0x190bc: snapshot, 0x1cac8: acquire, 0x302fc: lambda c: mem.w(SYS+92, 1, 0),
        0x07268: new_photo, 0x40920: encode,
    }
    stubs.update({RAM0+k: v for k, v in services.items()})
    cpu = CPU(mem, stubs)
    cpu.r[1] = RAM0+0x1f0000
    for index, expected in enumerate((3, 2, 4, 8, 7, 5)):
        mem.w(SYS+96, 1, index)
        cpu.call(mem.r(RAM0+0x6c690, 4), [0, 1, FRAME+48])
        assert modes.pop() == expected and not opened
    print("PASS  All six native OK routes, zero SD opens")
    mem.w(SYS+96, 1, 4)
    mem.w(SYS+108, 4, FRAME+128)
    cpu.call(mem.r(RAM0+0x6c770, 4), [0])
    assert modes.pop() == 11 and mem.r(RAM0+0x75f30, 4) == RAM0+0x15c28
    if not previous:
        good = files.pop(executable)
        for bad in (None, good[:-1], good[:-4] + bytes(b ^ 255 for b in good[-4:])):
            if bad is not None:
                files[executable] = bad
            cpu.call(mem.r(RAM0+0x6c764, 4), [0])
            assert modes.pop() == 6 and not frames and not fds
            assert opened.pop() == executable
        files[executable] = good
        print("PASS  Missing, truncated and corrupt Arcade files return to the native menu")
    cpu.call(mem.r(RAM0+0x6c764, 4), [0])
    assert modes == [6] and not fds and opened[0] == executable
    assert "EXPLORER/QUESTS.BIN" not in opened
    assert frames[0] == (BUILD / "home.nv21").read_bytes()
    assert frames[1] == (BUILD / "first-week.nv21").read_bytes()
    assert frames[-1] == frames[0]
    assert int.from_bytes(files[STATE][508:], "little") == sum(files[STATE][:508])
    assert files[PHOTO] == jpeg and len(files[STATE]) == 512 and files[STATE][506] == 1
    print(f"PASS  {cpu.steps:,} instructions, Arcade and weekly pixels match the C tests")
    print("PASS  Open without QUESTS.BIN, capture, star saved, Back to native menu")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Smoke test requires assertions")
    run(Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]) if len(sys.argv)>2 else None)
