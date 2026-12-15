#!/usr/bin/env python3
"""mua-nx (2026-12-04): checks XMA input buffers captured with mua_xma_capture (sdk/src/audio/xma_context.cpp) against
the XMA packet rules, to find why the decoder loses frame sync on Marvel: Ultimate Alliance's in-game streams.

Each packet is 2048 bytes: a 32-bit header (frame count 6 bits, first frame offset 15 bits counted after the header,
metadata 3 bits, packet skip 8 bits) then frames. A frame starts with its length in bits (15 bits, the length field
included) and may run on into the next packet of the same stream (the packet skip + 1 packets on), past its header.
For each buffer: the header fields seen, and the frame walk from the first packet's first frame: each time a frame runs
into a later packet, the bits left over must equal that packet's first frame offset; a mismatch is where a decoder
following the chain loses sync.

  python tools/mua_xma_check.py app/out/pc/xma_capture [--verbose]
The walk starts at the first packet only, so with packet-interleaved streams (skip > 0) it checks the first stream;
2026-12-04 by hand: all four music streams of buffers 1F527800 + 1F548000, walked joined, chain with no mismatch.
Game data stays local (the captures are the game's audio).
"""
import collections
import os
import sys

PACKET = 2048
PBITS = PACKET * 8
HEADER = 32


def header(p):
    w = int.from_bytes(p[:4], 'big')
    return {'frames': w >> 26, 'offset': (w >> 11) & 0x7FFF, 'meta': (w >> 8) & 7, 'skip': w & 0xFF}


def bits(data, pos, n):
    v = 0
    for i in range(n):
        b = pos + i
        v = (v << 1) | ((data[b >> 3] >> (7 - (b & 7))) & 1)
    return v


def walk(buf, verbose):
    n = len(buf) // PACKET
    hs = [header(buf[i * PACKET:(i + 1) * PACKET]) for i in range(n)]
    stats = collections.Counter()
    for h in hs:
        stats['meta%d' % h['meta']] += 1
        stats['skip%d' % h['skip']] += 1 if h['skip'] in (0, 255) else 0
        if h['skip'] not in (0, 255):
            stats['skip_other'] += 1
    # the walk: packet index, bit position in the packet (from its start)
    pk = 0
    pos = HEADER + hs[0]['offset']
    frames = mismatches = 0
    notes = []
    def nxt_of(p):
        return p + (hs[p]['skip'] + 1 if hs[p]['skip'] != 255 else 1)

    while pk < n:
        if pos >= PBITS:  # the last frame ended exactly at the packet's end: the stream's next packet, its first frame
            pk = nxt_of(pk)
            if pk >= n:
                break
            pos = HEADER + hs[pk]['offset']
            continue
        if pos + 15 > PBITS:  # the length field itself runs on into the stream's next packet, past its header
            stats['split_header'] += 1
            k = PBITS - pos
            q = nxt_of(pk)
            if q >= n:
                break
            length = (bits(buf, pk * PACKET * 8 + pos, k) << (15 - k)) | bits(buf, q * PACKET * 8 + HEADER, 15 - k)
        else:
            length = bits(buf, pk * PACKET * 8 + pos, 15)
        if length == 0 or length == 0x7FFF:
            stats['end_marker'] += 1
            # the next packet of this stream starts again at its own first frame
            nxt = pk + hs[pk]['skip'] + 1 if hs[pk]['skip'] != 255 else pk + 1
            if nxt >= n:
                break
            pk, pos = nxt, HEADER + hs[nxt]['offset']
            continue
        frames += 1
        if length < 32 or length > 12000:
            stats['odd_length'] += 1
            if len(notes) < 8:
                notes.append(f'packet {pk} bit {pos}: frame length {length}')
        end = pos + length
        while end > PBITS:  # runs into the next packet of this stream
            left = end - PBITS
            nxt = pk + (hs[pk]['skip'] + 1 if hs[pk]['skip'] != 255 else 1)
            if nxt >= n:
                pk = n
                break
            if left != hs[nxt]['offset']:
                mismatches += 1
                if len(notes) < 8:
                    notes.append(f'packet {pk}->{nxt}: frame leaves {left} bits, next packet says {hs[nxt]["offset"]}'
                                 f' (skip {hs[pk]["skip"]}, meta {hs[nxt]["meta"]})')
            pk = nxt
            end = HEADER + left
        if pk >= n:
            break
        pos = end
    return n, frames, mismatches, stats, notes, hs


def main():
    folder = sys.argv[1]
    verbose = '--verbose' in sys.argv
    for name in sorted(os.listdir(folder)):
        if not name.endswith('.bin'):
            continue
        buf = open(os.path.join(folder, name), 'rb').read()
        n, frames, mism, stats, notes, hs = walk(buf, verbose)
        meta = ' '.join(f'{k}={v}' for k, v in sorted(stats.items()))
        print(f'{name}: {n} packets, {frames} frames walked, {mism} offset mismatches; {meta}')
        if verbose:
            print('   headers: ' + ' '.join(f"{h['frames']}/{h['offset']}/{h['meta']}/{h['skip']}" for h in hs[:12]))
        for t in notes:
            print('   ' + t)


if __name__ == '__main__':
    main()
