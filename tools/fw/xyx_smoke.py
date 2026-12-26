"""Run the private image and Arcade binary on hxsdk's OR1K-LE CPU with simulated peripherals."""
from io import BytesIO
from pathlib import Path
import struct
import sys

from PIL import Image

from emu_core import CPU, Mem, RAM0

BUILD = Path(__file__).resolve().parents[2] / "build"
SD = BUILD / "sd_card"
SYS, FB, FRAME = RAM0+0x75e38, RAM0+0x90000, RAM0+0x88000
PHOTO = "PHOTO/PHO00024.JPG"
STATE = "EXPLORER/DEX.BIN"
LOG = "EXPLORER/LOG.TXT"
TILES, TILE_BYTES, SELECTED, GAME_FN = 8, 21600, RAM0+0x72820, RAM0+0x75f30
STOCK_GAMES = [RAM0+a for a in (0x164a8, 0x16bac, 0x1a278, 0x1b2fc, 0x17b5c)]


def symbols():
    lines = (BUILD / "xyx4m/host.syms").read_text().splitlines()
    return {name: int(value, 16) for value, _, name in (line.split() for line in lines)}


def carousel():
    """Drive the patched stock Games mode: enter, slide both ways with wrap, blink, OK and leave."""
    image = (BUILD / "DestBin.bin").read_bytes()
    sym = symbols()
    offsets = struct.unpack_from(f"<{TILES}I", image, sym["fc_tile_flash"]-RAM0+0x2200)
    art = [image[o:o+TILE_BYTES] for o in offsets]
    assert len(set(art)) == TILES
    mem = Mem()
    mem.ram[:0x6e9e0] = image[0x2200:0x70be0]
    mem.w(RAM0+0x72058, 4, 7)
    mem.w(RAM0+0x7221c+12, 4, RAM0+0x1ff000)  # Page-turn step: finished
    for offset, value in ((32, 320), (34, 240)):
        mem.w(FRAME+offset, 2, value)
    mem.w(FRAME+4, 4, FB)
    live, peak, drawn, previous = {}, 0, [], 6
    top, fail_after, now = RAM0+0xb0000, 99, 5000

    def allocate(c):
        nonlocal top, peak, fail_after
        if not fail_after:
            return 0
        fail_after -= 1
        if not live:
            top = RAM0+0xb0000
        addr = top
        top += (c.r[3]+63) & ~63
        assert top < RAM0+0x1e0000
        live[addr] = c.r[3]
        peak = max(peak, sum(live.values()))
        return addr

    def flash_read(c):
        offset, dst, size = c.r[3:6]
        assert live[dst] == size == TILE_BYTES and offset in offsets
        mem.ram[dst-RAM0:dst-RAM0+size] = image[offset:offset+size]

    def screen(c):
        mem.w(c.r[3], 2, 320)
        mem.w(c.r[4], 2, 240)

    def blit(c):
        tile = mem.r(c.r[1]+4, 4)
        assert live.get(tile) == TILE_BYTES, "Drew a tile that is not loaded"
        drawn.append(art.index(bytes(mem.ram[tile-RAM0:tile-RAM0+TILE_BYTES])))

    def clock(c):
        nonlocal now
        now += 1000  # The selected tile bobs once a second.
        return now

    def clobber(stub):
        # A real call may destroy every caller-saved register.
        def wrapped(c):
            result = stub(c)
            for reg in (4, 5, 6, 7, 8, 12, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31):
                c.r[reg] = 0xDEADBEEF
            return result
        return wrapped

    services = {offset: lambda c: 0 for offset in (
        0x38c68, 0x5a334, 0x22f20, 0x03d08, 0x1bfc8, 0x1c18c)}
    services.update({0x343dc: allocate, 0x344ac: lambda c: live.pop(c.r[3]) and 0,
                     0x32bd4: flash_read, 0x30078: screen, 0x1c8b8: blit, 0x03d4c: lambda c: FRAME,
                     0x06bc8: lambda c: previous, 0x1bfa8: clock, 0x1ff000: lambda c: 1})
    cpu = CPU(mem, {RAM0+k: clobber(v) for k, v in services.items()})
    handlers = dict(struct.iter_unpack("<II", mem.ram[0x6c78c:0x6c7cc]))
    saved = (2, 14, 16, 18, 20, 22, 24, 26, 28, 30)

    def send(event):
        cpu.r[1] = RAM0+0x1f0000
        for reg in saved:
            cpu.r[reg] = 0x51000000+reg
        cpu.call(handlers[event], [0, 1, FRAME+48])
        assert cpu.r[1] == RAM0+0x1f0000 and all(cpu.r[r] == 0x51000000+r for r in saved)

    enter, leave, right, left, tick = 0x0f, 0x10, 0x21, 0x22, 0x0a
    send(enter)
    assert mem.r(SELECTED, 1) == 0 and drawn == [0]
    at = 0
    for key, step in [(right, 1)]*(TILES+2) + [(left, -1)]*(2*TILES+3) + [(right, 1), (left, -1)]*3:
        drawn.clear()
        send(key)
        new = (at+step) % TILES
        assert mem.r(SELECTED, 1) == new and drawn[-1] == new and set(drawn) == {at, new}
        at = new
        drawn.clear()
        send(tick)
        assert drawn == [at]
    assert len(live) == 3  # Background and two tiles. Stock holds five tiles.
    send(leave)
    assert not live and not any(mem.r(sym["fc_tiles"]+4*i, 4) for i in range(TILES))
    previous = 11  # Return from a game: the same tile stays selected.
    for index in range(TILES):
        mem.w(SELECTED, 1, index)
        drawn.clear()
        send(enter)
        assert mem.r(SELECTED, 1) == index and drawn[-1] == index
        send(leave)
        assert not live
    for fail_after in (0, 1, 2):
        drawn.clear()
        send(enter)
        assert not drawn
        send(leave)
        assert not live
    print(f"PASS  Eight Games tiles: enter, slide and wrap both ways, blink, resume, leave (peak {peak:,} B)")
    print("PASS  Games carousel leaves cleanly with no memory leak, including when memory runs out")


def factory_registers():
    """The GC0310 table the factory loader writes, by page and register."""
    image = (BUILD / "DestBin.bin").read_bytes()
    page, regs = 0, {}
    for i in range(0x7064c, 0x70898, 2):
        reg, value = image[i:i+2]
        if reg == 0xfe:
            page = value & 0x0f
        else:
            regs[page, reg] = value
    return regs


def run(jpeg):
    mem = Mem()
    image = (BUILD / "DestBin.bin").read_bytes()
    mem.ram[:0x6e9e0] = image[0x2200:0x70be0]
    mem.w(SYS+1, 1, 4)
    mem.w(SYS+5, 1, 4)
    mem.w(RAM0+0x72ba4, 4, 851126400)  # Same Monday as the C journey.
    mem.w(FRAME+4, 4, FB)
    mem.w(FRAME+8, 4, FB+76800)
    for offset, value in ((32, 320), (34, 240), (44, 320)):
        mem.w(FRAME+offset, 2, value)
    files = {p.relative_to(SD).as_posix(): p.read_bytes() for p in SD.rglob("*") if p.is_file()}
    del files["DestBin.bin"]
    del files["EXPLORER/QUESTS.BIN"]
    executable, loader = "ARCADE.BIN", symbols()["fc_host_entry"]
    fds, frames, camera, opened = {}, [], [], []
    big = BytesIO()
    Image.new("RGB", (1280, 960), (120, 87, 62)).save(big, "JPEG")
    doubled = big.getvalue()
    identity = FRAME+256
    mem.w(RAM0+0x74ff8, 4, identity)
    mem.w(identity+64, 1, 0xa3)
    for offset, value in ((4, 1), (5, 1), (6, 0x43), (7, 0x42)):
        mem.w(RAM0+0x75000+offset, 1, value)
    mode = RAM0+0x72058
    assert len(files[executable]) % 512 == 0
    print(f"Testing {executable}, {len(files[executable])//512} full sectors")
    heap, now = RAM0+0xb0000, 1000
    tick, ok, back = 11, 27, 36
    events = iter([tick, ok, ok, tick, tick, back, back])

    def allocate(c):
        nonlocal heap
        addr = heap
        heap += (c.r[3]+63) & ~63
        assert heap < RAM0+0x1e0000
        return addr

    def receive(c):
        nonlocal now
        key = next(events)
        now += 180001 if key == "idle" else 200
        mem.w(c.r[4], 1, 0)
        return tick if key == "idle" else key

    def fopen(c):
        start = c.r[3]-RAM0
        name = mem.ram[start:mem.ram.index(0, start)].decode("ascii")
        opened.append(name)
        if c.r[4] != 1:
            assert c.r[4] == 11 and name in (STATE, LOG)
            files[name] = b""
        if name not in files:
            return 0xffffffff
        fds[3] = (name, BytesIO(files[name]))
        return 3

    def transfer(c):
        name, handle = fds[c.r[3]]
        pos, n = c.r[4]-RAM0, c.r[5]
        assert 0 <= pos <= len(mem.ram)-n
        assert n < 512 or pos % 16 == 0, f"Whole-sector transfer of {name} to unaligned {pos:#x}"
        if c.pc == RAM0+0x54494:
            assert name in (STATE, LOG)
            return handle.write(mem.ram[pos:pos+n])
        data = handle.read(n)
        mem.ram[pos:pos+len(data)] = data
        return len(data)

    effect, decoded = None, False

    def invalidate(c):
        # Model a legacy host losing CPU-copied bytes after its last complete sector.
        assert not decoded, "stock follows a JPEG decode with 0x22f20, not 0x22ea4"
        addr, n = c.r[3:5]
        if addr == RAM0+0xb0000 and n % 512:
            end = addr-RAM0+n
            mem.ram[end-n%512:end] = bytes(n%512)

    def close(c):
        name, handle = fds.pop(c.r[3])
        files[name] = handle.getvalue()

    def display_mode(c):
        nonlocal effect
        effect = c.r[3]

    def flush(c):
        nonlocal decoded
        decoded = False

    def snapshot(c):
        # Every stock still screen (Gallery, Games, each built-in game) runs in display mode 7.
        assert effect == 7, f"still screen shown in live display mode {effect}"
        frames.append(bytes(mem.ram[FB-RAM0:FB-RAM0+115200]))

    def viewfinder(c):
        camera.append(bytes(mem.ram[FB-RAM0:FB-RAM0+115200]))
        mem.w(SYS+92, 1, 0)

    def acquire(c):
        mem.ram[FB-RAM0:FB-RAM0+115200] = b"\x80"*115200
        return FRAME

    def new_photo(c):
        mem.w(c.r[4], 4, FRAME+64)
        mem.ram[FRAME-RAM0+64:FRAME-RAM0+83] = PHOTO.encode()+b"\0"
        fds[3] = (PHOTO, BytesIO())
        return 3

    sensor, page, steps, trials = factory_registers(), 0, [], []
    stock_sensor = dict(sensor)

    def i2c_write(c):
        nonlocal page
        assert c.r[3] == 0x42 and c.r[6] == 1
        reg, value = c.r[4], mem.r(c.r[5], 1)
        if reg == 0xfe:
            page = value
        else:
            assert (page, reg) in sensor
            sensor[page, reg] = value

    def i2c_read(c):
        assert c.r[3] == 0x42 and c.r[6] == 1
        mem.w(c.r[5], 1, sensor[page, c.r[4]])

    def encode(c):
        size = tuple(c.r[4:6])
        assert size in ((640, 480), (1280, 960)) and c.r[6] == 3 and page == 0
        if size == (640, 480):
            fds[c.r[3]][1].write(jpeg)
            return 0
        # Ask the factory's own lookup (0x35078) which encoder step this photo would use.
        lookup = CPU(mem, {})
        lookup.r[1] = RAM0+0x1e8000
        lookup.call(RAM0+0x35078, [3, 1])
        steps.append(mem.r(RAM0+0x5d5a8+mem.r(RAM0+0x73f0b, 1), 1))
        trials.append((sensor[0, 0x95], sensor[0, 0x82]))
        fds[c.r[3]][1].write(doubled)
        return 0

    def decode(c):
        nonlocal decoded
        decoded = True
        # Hardware JPEG decode job struct (board.c: xyx_decode): y_ptr at +4, vu_ptr at +8, fd at +16
        job = c.r[3]
        y_ptr = mem.r(job+4, 4)
        vu_ptr = mem.r(job+8, 4)
        fd = mem.r(job+16, 4)
        assert fd in fds
        mem.ram[y_ptr-RAM0:y_ptr-RAM0+76800] = b"\x80"*76800
        mem.ram[vu_ptr-RAM0:vu_ptr-RAM0+38400] = b"\x80"*38400
        return 0

    # The factory dispatcher, Games trampoline, loader, relocation and app execute as compiled.
    stubs = {RAM0+offset: lambda c: 0 for offset in (
        0x431f0, 0x239e8, 0x17d34, 0x18ea4, 0x344ac, 0x22f20, 0x22ea4, 0x22e60,
        0x18fb4, 0x03adc, 0x1bfc8, 0x2540, 0x03704, 0x35ec4, 0x2b9bc, 0x39130,
        0x402f8, 0x394dc, 0x42224, 0x03f4c, 0x03e98, 0x2f8f4, 0x40908, 0x3f42c,
        0x39458, 0x33cb4, 0x33dcc, 0x403c8, 0x0bcb0, 0x0172c, 0x31fa0, 0x3268c, 0x05cb8)}
    services = {
        0x22ea4: invalidate, 0x22f20: flush, 0x03e98: display_mode, 0x343dc: allocate,
        0x542dc: fopen, 0x5441c: transfer, 0x54494: transfer, 0x543a4: close,
        0x54808: lambda c: len(fds[c.r[3]][1].getvalue()),
        0x5450c: lambda c: fds[c.r[3]][1].seek(c.r[4], c.r[5]),
        0x1bfa8: lambda c: now, 0x1be50: receive, 0x18130: lambda c: FB,
        0x190bc: snapshot, 0x1cac8: acquire, 0x302fc: viewfinder,
        0x345a0: lambda c: 2000000, 0x07268: new_photo, 0x40920: encode, 0x40540: decode,
        0x2ef84: i2c_write, 0x2f044: i2c_read,
    }
    stubs.update({RAM0+k: v for k, v in services.items()})
    cpu = CPU(mem, stubs)
    cpu.r[1] = RAM0+0x1f0000
    cpu.call(RAM0, [])  # Register the real mode handlers, including latched power-off.
    assert mem.r(RAM0+0x004e4, 4) == 0x9c600003
    mem.w(mode, 4, 3)
    cpu.call(RAM0+0x089bc, [0, 1, FRAME+48])
    assert mem.r(mode, 4) == 6 and not opened
    print("PASS  Power-on opens the native camera; Back opens the original menu")
    for index, expected in enumerate((3, 2, 4, 8, 7, 5)):
        mem.w(SYS+96, 1, index)
        cpu.call(mem.r(RAM0+0x6c690, 4), [0, 1, FRAME+48])
        assert mem.r(mode, 4) == expected and not opened
    print("PASS  All six native OK routes, zero SD opens")
    mem.w(SYS+96, 1, 4)
    mem.w(SYS+108, 4, FRAME+128)

    def choose(slot):
        mem.w(SELECTED, 1, slot)
        mem.w(mode, 4, 7)
        cpu.call(RAM0+0x19b30, [0, 1, FRAME+48])
        assert mem.r(mode, 4) == 11 and not fds
        return mem.r(GAME_FN, 4)

    def play(slot, *keys):
        """OK on a tile, then the stock game mode's enter routine."""
        nonlocal events, heap, effect
        assert choose(slot) == loader
        effect = 7  # The Games menu's enter routine (0x191d4) sets it on every path.
        events, heap = iter(keys), RAM0+0xb0000
        opened.clear()
        frames.clear()
        camera.clear()
        cpu.call(mem.r(RAM0+0x6c764, 4), [0])
        assert not fds and next(events, None) is None
        return mem.r(mode, 4)

    assert STATE not in files
    assert [choose(slot) for slot in range(TILES)] == [loader]*3 + STOCK_GAMES
    assert opened == [STATE]*5  # Only the five games consult the parent lock.
    opened.clear()
    print("PASS  OK on each tile: Field Dex, Colour Lab, Studio, then the five original games")
    good = files.pop(executable)
    for bad in (None, good[:-1], good[:-4] + bytes(b ^ 255 for b in good[-4:])):
        if bad is not None:
            files[executable] = bad
        assert play(0) == 7 and not frames and opened == [executable]
    files[executable] = good
    print("PASS  Missing, truncated and corrupt ARCADE.BIN return to Games")

    assert play(0, tick, ok, ok, tick, tick, back, back) == 7 and opened[0] == executable
    assert "EXPLORER/QUESTS.BIN" not in opened
    assert frames[0] == (BUILD / "first-week.nv21").read_bytes()
    assert int.from_bytes(files[STATE][508:], "little") == sum(files[STATE][:508])
    assert files[PHOTO] == doubled and len(files[STATE]) == 512 and files[STATE][506] == 1
    print(f"PASS  Field Dex: {cpu.steps:,} instructions, first screen matches the C tests")
    log = files[LOG].decode("ascii").splitlines()
    assert log[0].startswith("PHOTO 2 0 3 0 ") and log[1].startswith("JPEG ") and " 1 255 216 " not in log[0]
    print("PASS  Field Dex: photo taken, star saved, Back returns to Games. Log: " + "; ".join(log[:2]))
    first = {}
    for slot, name in ((1, "Colour Lab"), (2, "Studio")):
        assert play(slot, tick, tick, back) == 7 and camera
        first[slot] = camera[0]
        (BUILD / f"live-{slot}.nv21").write_bytes(camera[0])
        print(f"PASS  {name} opens, runs live and returns to Games")
    assert first[1] != first[2]
    right, up = 34, 29
    steps.clear()
    trials.clear()
    assert play(2, tick, right, up, up, ok, *[tick]*40, back) == 7
    assert steps == [3, 3, 3, 3, 1, 2, 3], steps
    assert trials == [(0x65, 0x14), (0x43, 0x14), (0x65, 0x0a), (0x43, 0x0a)] + [(0x65, 0x14)]*3, trials
    assert sensor == stock_sensor and page == 0 and mem.r(RAM0+0x5d5b2, 1) == 3
    print("PASS  Photo test: factory I2C and quality code see each setting, then the factory values again")
    for reason, last in (("Power hold", 38), ("Three idle minutes", "idle")):
        assert play(0, tick, last) == 1
        print(f"PASS  {reason} still powers off from inside an app")

    # Lock the games as the settings screen does. Only the parent hold may open them.
    state = bytearray(files[STATE])
    assert state[25] == 2
    state[25] = 1
    state[508:] = (sum(state[:508])).to_bytes(4, "little")
    files[STATE] = bytes(state)
    assert [choose(slot) for slot in range(TILES)] == [loader]*TILES
    assert play(3, tick, back) == 7 and frames
    assert choose(3) == loader
    mem.w(SYS+5, 1, 0)
    opened.clear()
    assert choose(3) == STOCK_GAMES[0] and not opened
    mem.w(SYS+5, 1, 4)
    state[100] ^= 1
    files[STATE] = bytes(state)
    assert choose(3) == STOCK_GAMES[0]
    print("PASS  Parent lock covers the five games; no card or damaged settings leaves them playable")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Smoke test requires assertions")
    carousel()
    run(Path(sys.argv[1]).read_bytes())
