"""Reassemble TCP payload runs from little-endian pcap and pcapng captures."""

import struct
from collections.abc import Iterator

_SHB = b"\x0a\x0d\x0d\x0a"
_PCAP_MAGICS = (b"\xd4\xc3\xb2\xa1", b"\x4d\x3c\xb2\xa1")
_VLANS = (0x8100, 0x88A8, 0x9100)


def _ipv4_tcp(pkt: bytes):
    n = len(pkt)
    if n < 14:
        return None
    pos = 12
    ethertype = int.from_bytes(pkt[pos:pos + 2], "big")
    pos = 14
    while ethertype in _VLANS:
        if pos + 4 > n:
            return None
        ethertype = int.from_bytes(pkt[pos + 2:pos + 4], "big")
        pos += 4
    if ethertype != 0x0800:
        return None

    ip = pos
    if ip + 20 > n:
        return None
    vihl = pkt[ip]
    ihl = (vihl & 0x0F) * 4
    if vihl >> 4 != 4 or ihl < 20 or ip + ihl > n:
        return None
    total = int.from_bytes(pkt[ip + 2:ip + 4], "big")
    if total:
        if total < ihl:
            return None
        end = min(n, ip + total)
    else:
        end = n
    if pkt[ip + 9] != 6:
        return None
    # Later IPv4 fragments do not contain a TCP header.
    if int.from_bytes(pkt[ip + 6:ip + 8], "big") & 0x1FFF:
        return None

    tcp = ip + ihl
    if tcp + 20 > end:
        return None
    sport, dport, seq = struct.unpack_from(">HHI", pkt, tcp)
    hlen = (pkt[tcp + 12] >> 4) * 4
    if hlen < 20 or tcp + hlen > end:
        return None
    flags = pkt[tcp + 13]
    start = tcp + hlen
    payload = pkt[start:end]
    if not payload:
        return None
    if flags & 0x02:  # SYN occupies one sequence number before data.
        seq = (seq + 1) & 0xFFFFFFFF
    flow = (pkt[ip + 12:ip + 16], sport, pkt[ip + 16:ip + 20], dport)
    return flow, seq, payload


def _pcap_packets(data: bytes) -> Iterator[bytes]:
    if len(data) < 24 or data[:4] not in _PCAP_MAGICS:
        return
    if int.from_bytes(data[20:24], "little") & 0xFFFF != 1:
        return
    n = len(data)
    off = 24
    while off + 16 <= n:
        incl = int.from_bytes(data[off + 8:off + 12], "little")
        start = off + 16
        end = min(n, start + incl)
        if end > start:
            yield data[start:end]
        off = start + incl


def _pcapng_packets(data: bytes) -> Iterator[bytes]:
    n = len(data)
    off = 0
    order = "little"
    interfaces = []
    while off + 12 <= n:
        raw_type = data[off:off + 4]
        if raw_type == _SHB:
            bom = data[off + 8:off + 12]
            if bom == b"\x4d\x3c\x2b\x1a":
                order = "little"
            elif bom == b"\x1a\x2b\x3c\x4d":
                order = "big"
            interfaces = []
        btype = int.from_bytes(raw_type, order)
        blen = int.from_bytes(data[off + 4:off + 8], order)
        if blen < 12:
            break
        block_end = min(n, off + blen)
        body = data[off + 8:min(block_end, off + blen - 4)]
        if btype == 1 and len(body) >= 2:
            interfaces.append(int.from_bytes(body[:2], order))
        elif btype == 6 and len(body) >= 20:
            iface = int.from_bytes(body[:4], order)
            caplen = int.from_bytes(body[12:16], order)
            if iface < len(interfaces) and interfaces[iface] == 1:
                pkt = body[20:20 + caplen]
                if pkt:
                    yield pkt
        off += blen


def _assemble(segments) -> Iterator[bytes]:
    anchor = segments[0][0]
    normalized = []
    for order, (seq, payload) in enumerate(segments):
        rel = ((seq - anchor + 0x80000000) & 0xFFFFFFFF) - 0x80000000
        normalized.append((rel, order, payload))
    normalized.sort(key=lambda item: (item[0], item[1]))

    run_start = run_end = 0
    run = bytearray()
    for rel, _order, payload in normalized:
        end = rel + len(payload)
        if run and rel > run_end:
            yield bytes(run)
            run = bytearray()
        if not run:
            run_start, run_end, run = rel, end, bytearray(payload)
        else:
            offset = rel - run_start
            run[offset:offset + len(payload)] = payload
            run_end = max(run_end, end)
    if run:
        yield bytes(run)


def streams(data: bytes) -> Iterator[bytes]:
    """Yield contiguous TCP payload runs from Ethernet/IPv4 pcap or pcapng."""
    if data[:4] == _SHB:
        packets = _pcapng_packets(data)
    elif data[:4] in _PCAP_MAGICS:
        packets = _pcap_packets(data)
    else:
        return

    flows = {}
    for pkt in packets:
        parsed = _ipv4_tcp(pkt)
        if parsed:
            flow, seq, payload = parsed
            flows.setdefault(flow, []).append((seq, payload))
    for segments in flows.values():
        yield from _assemble(segments)


if __name__ == "__main__":
    def frame(seq, payload, flags=0x18):
        tcp = struct.pack(
            ">HHIIBBHHH", 1234, 80, seq & 0xFFFFFFFF, 0, 0x50, flags, 65535, 0, 0
        ) + payload
        ip = struct.pack(
            ">BBHHHBBH4s4s", 0x45, 0, 20 + len(tcp), 0, 0, 64, 6, 0,
            b"\x0a\x00\x00\x01", b"\x0a\x00\x00\x02"
        ) + tcp
        return b"\x00" * 12 + b"\x08\x00" + ip

    def pcap_bytes(frames):
        out = bytearray(struct.pack("<IHHIIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))
        for pkt in frames:
            out += struct.pack("<IIII", 0, 0, len(pkt), len(pkt)) + pkt
        return bytes(out)

    def ng_block(btype, body):
        pad = b"\x00" * (-len(body) % 4)
        total = 12 + len(body) + len(pad)
        return (struct.pack("<II", btype, total) + body + pad
                + struct.pack("<I", total))

    def pcapng_bytes(frames):
        out = ng_block(0x0A0D0D0A, struct.pack("<IHHq", 0x1A2B3C4D, 1, 0, -1))
        out += ng_block(1, struct.pack("<HHI", 1, 0, 65535))
        for pkt in frames:
            body = struct.pack("<IIIII", 0, 0, 0, len(pkt), len(pkt)) + pkt
            out += ng_block(6, body)
        return out

    sample = [
        frame(4, b"def"),
        frame(1, b"abc"),
        frame(3, b"cde"),
        frame(9, b"z"),
    ]
    expected = [b"abcdef", b"z"]
    assert list(streams(pcap_bytes(sample))) == expected
    assert list(streams(pcapng_bytes(sample))) == expected
    assert list(streams(pcap_bytes([frame(0, b"cd"), frame(0xFFFFFFFE, b"ab")]))) == [b"abcd"]
    assert list(streams(pcap_bytes([frame(1, b"abcdef")])[:-3])) == [b"abc"]
    print("oldcap_tcp self-test ok")
