"""Verify the Windows race transport ABI with the two locally built targets."""
import argparse
from contextlib import contextmanager
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess


def exercise(gen, frames):
    root = Path(__file__).resolve().parents[3] / "build/consensus-hostcost/bin"
    lib = ctypes.CDLL(str(root / "purr_consensus_livehost.dll"))
    ptr, uint, string = ctypes.c_void_p, ctypes.c_uint32, ctypes.c_char_p
    lib.race_create.argtypes = [string, uint, uint]
    lib.race_create.restype = ptr
    lib.race_submit.argtypes = [ptr, uint, string, uint]
    lib.race_submit.restype = ctypes.c_int
    lib.race_step.argtypes = [ptr, uint, ptr, uint]
    lib.race_step.restype = ctypes.c_int
    lib.race_destroy.argtypes = [ptr]
    lib.race_destroy.restype = None

    identity = (gen / "game_identity.c").read_bytes()
    build = re.search(rb'#define PURR_SIMULATION_ID "([a-f0-9]{64})"', identity)[1]
    table = (gen / "game_plumbing.c").read_bytes().split(b"const purr_game purr_game_api = {", 1)[1]
    game = int(re.search(rb'\.hash = (0x[0-9a-fA-F]+)', table)[1], 16)
    hello = struct.pack("<HBBQ32sIHQB32sH", 0x5449, 33, 1, game, bytes.fromhex(build.decode()),
                        1, 0, 0, 0, b"", 1200)
    out = ctypes.create_string_buffer(8192)

    @contextmanager
    def room():
        handle = lib.race_create(build, 1, frames)
        assert handle
        try:
            yield handle
        finally:
            lib.race_destroy(handle)

    def submit(handle, slot, packet):
        return lib.race_submit(handle, slot, packet, len(packet))

    def step(handle, tick):
        length = lib.race_step(handle, tick, out, len(out))
        assert 0 < length <= len(out)
        replies = {}
        at = 0
        while at < length:
            slot, size = struct.unpack_from("<BH", out, at)
            at += 3
            assert slot in (0, 1) and slot not in replies and 0 < size <= 1200 and at + size <= length
            replies[slot] = out[at:at + size]
            at += size
        assert len(replies) == 2
        return replies

    def start(handle):
        # Reverse socket order. The server must still assign slot 0 first.
        for i in (1, 0):
            assert submit(handle, i, hello)
        welcome = step(handle, 0)
        for i, data in welcome.items():
            assert len(data) == 51 and data[:4] == b"IT\x21\x02" and data[8] == i
        return welcome

    for wrong in (None, b"", build[:-1], build + b"0", b"0" * 64):
        assert not lib.race_create(wrong, 1, frames)
    for seed, count in ((0, 1), (2**31, 1), (1, 0), (1, 216001)):
        assert not lib.race_create(build, seed, count)
    lib.race_destroy(None)
    assert not submit(None, 0, hello)
    assert lib.race_step(None, 0, out, len(out)) == -1
    for slot, packet in ((0, hello), (2, hello), (1, b""), (1, b"wrong"), (1, hello + bytes(1200))):
        with room() as handle:
            assert submit(handle, 0, hello)
            assert not submit(handle, slot, packet)
            assert not submit(handle, 1, hello)
            assert lib.race_step(handle, 0, out, len(out)) == -1
    for second in (None, hello[:10], hello[:12] + bytes(32) + hello[44:]):
        with room() as handle:
            assert submit(handle, 0, hello)
            if second:
                assert submit(handle, 1, second)
            assert lib.race_step(handle, 0, out, len(out)) == -1
    with room() as handle:
        assert submit(handle, 0, hello) and submit(handle, 1, hello)
        out[1] = b"Z"
        assert lib.race_step(handle, 0, out, 1) == -1 and out[1] == b"Z"
    for tick in (0, 2):
        with room() as handle:
            start(handle)
            assert lib.race_step(handle, tick, out, len(out)) == -1
            assert lib.race_step(handle, 1, out, len(out)) == -1
    for packet, allowed in ((hello, 0), (b"IT\x85", 64), (b"IT\x85" + bytes(1197), 3)):
        with room() as handle:
            start(handle)
            for _ in range(allowed):
                assert submit(handle, 0, packet)
            assert not submit(handle, 0, packet)
            assert lib.race_step(handle, 1, out, len(out)) == -1

    # Two short traces with different inputs check per-tick order, byte
    # order, room order and the original command's unchanged JSON shape.
    records, hashes, traces = bytearray(), [], []
    for index in (0, 1):
        with room() as handle:
            welcome = start(handle)
            echo = [w[35:37] for w in welcome.values()]
            record, trace = bytearray(), hashlib.sha256()
            for tick in range(frames):
                record.extend([tick, 2, 0, 0, 0, 1, 0] if not tick else [tick, 0, 0])
                for slot in (0, 1):
                    space = (tick + slot + index) % 2
                    # Nonce 1 gives the cookie as the connection tag.
                    sample = bytes(11) + bytes([space << 1])
                    client = struct.pack("<HB8sH2sBBBB", 0x5449, 0x85, welcome[slot][41:49],
                                         tick * 1000 // 60, echo[slot], 64, tick, tick, 0) + sample
                    assert submit(handle, slot, client)
                    record.extend([len(sample) + 1, 0]) # Whole, not a difference from an earlier input
                    record.extend(sample)
                record.append(0)
                result = step(handle, tick + 1)
                for slot, data in result.items():
                    assert data[:3] == b"IT\x86" and (data[15] >> 3 & 3) == 1
                    echo[slot] = data[11:13]
                    pos = 16 + bool(data[15] & 1)
                    assert data[pos] == tick + 1
                    pos += 2 + bool(data[15] & 4)
                    assert data[pos] == 1 and data[pos + 1] == len(data) - pos - 2
                    current = data[pos + 2:pos + 10]
                    if slot == 0:
                        last = current
                    else:
                        assert last == current
                trace.update(last)
            assert not submit(handle, 0, client)
            assert lib.race_step(handle, frames + 1, out, len(out)) == -1
            hashes.append(last[::-1].hex())
            traces.append(trace.hexdigest())
            records.extend(struct.pack("<I", len(record)) + record)
    assert traces[0] != traces[1]
    command = [root / "purr_consensus_hostcost.exe", "--frames", str(frames), "--rooms", "2",
               "--seed", "1", "--build", build.decode()]
    for flags in ([], ["--traces"]):
        run = subprocess.run(command + flags, input=records, stdout=subprocess.PIPE,
                             timeout=30, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        report = json.loads(run.stdout)
        assert report["hashes"] == hashes
        if flags:
            assert report["traces"] == traces
        else:
            assert "traces" not in report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gen", type=Path, required=True)
    parser.add_argument("--frames", type=int, required=True)
    args = parser.parse_args()
    if not __debug__ or not 1 <= args.frames <= 60:
        parser.error("Use assertions and 1–60 ticks for the one-byte varint fixture.")
    os.environ.update(PURR_HIDDEN="1", PURR_EXTERNAL_DIRS="")
    exercise(args.gen, args.frames)
