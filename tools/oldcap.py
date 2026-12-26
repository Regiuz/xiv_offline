"""Offline historical XIV analysis. Raw payloads stay in memory."""
import argparse
import csv
import datetime
import hashlib
import re
import struct
import zlib
from collections import Counter, defaultdict
from pathlib import Path
from oldcap_tcp import streams


def u16(b, i=0):
    return struct.unpack_from('<H', b, i)[0]


def u32(b, i=0):
    return struct.unpack_from('<I', b, i)[0]


def records(b, i, count, layout):
    out = []
    for _ in range(count):
        if i+16 > len(b):
            return
        size = u16(b, i) if layout == 16 else u32(b, i)
        if size < 16 or i+size > len(b):
            return
        kind = u16(b, i+{16:2, 24:4, 25:12, 40:12}[layout])
        if kind == 3 and size >= 32 and u16(b, i+16) == 20:
            actor = u32(b, i+(8 if layout == 24 else 4))
            out.append((u32(b,i+24), actor, u16(b,i+18), b[i+32:i+size]))
        i += size
    return i, out


def monitor(d, h):
    i = 16
    header = re.compile(rb'[\x01-\x06]\0..\0{12}' + (b'\0'*8 if h==24 else b''), re.S)
    while (m := header.search(d,i)):
        i = m.start()
        if u16(d,i+2)>512:
            i += 1
            continue
        r = records(d, i+h, u16(d,i+2), h)
        if r is None:
            i += 1
            continue
        i, rows = r
        if rows:
            yield h, rows


# 25 denotes the June variant of the 24-byte header. Its first eight bytes
# contain a timestamp rather than a flags word. Limit matches to this corpus.
magic = re.compile(
    rb'RR\xa0A\xff\x5d\x46\xe2|....\x3f\x01\0\0..\0\0\0\0..\x01[\0\x01]\0{6}|'
    rb'\x01[\x00\x01]\0\0..\0\0..\0\0|\x01[\x00\x01]\0\0...[\0-\x03]', re.S)


def bundles(b):
    pos = 0
    while (m := magic.search(b, pos)):
        i = m.start()
        pos = i+1
        layout = {8:16, 12:24, 24:25}[len(m[0])]
        if len(m[0])==8 and m[0].startswith(b'RR\xa0A'):
            layout = 40
        h = 24 if layout == 25 else layout
        if i+h > len(b):
            break
        if layout == 40:
            size, count, compressed = u32(b,i+24),u16(b,i+30),b[i+33]
        elif layout == 25:
            size, count, compressed = u32(b,i+8),u16(b,i+14),b[i+17]
        elif layout == 16:
            size, count, compressed = u16(b,i+4),u16(b,i+6),b[i+1]
        else:
            size, count, compressed = u32(b,i+8),u16(b,i+4),b[i+1]
        if not (h<size<=65535 and 0<count<1024 and i+size<=len(b)):
            continue
        body = b[i+h:i+size]
        if compressed:
            try:
                z = zlib.decompressobj()
                body = z.decompress(body, 4*1024*1024)
                if not z.eof or z.unused_data:
                    continue
            except zlib.error:
                continue
        r = records(body, 0, count, layout)
        if r and r[0] == len(body):
            pos = i+size
            yield layout, r[1]


def read(path):
    d = path.read_bytes()
    if d.startswith(b'XIV_MON_V1'):
        # Some monitor files interleave raw wire bundles with exported records.
        rows = max(([r for h, group in monitor(d,k) for r in group] for k in (16,24)), key=len)
        rows.extend(r for h, group in bundles(d) for r in group)
        return rows
    return [r for s in streams(d) for h, rows in bundles(s) for r in rows]


RUNS = {
    'TamTara_Run.pcap': ('Tam-Tara', 1332316, 0x80030002),
    'TotoRakRun.pcap': ('Toto-Rak', 3446839, 0x80030001),
    'HaukkeManorFullRunCapture.pcap': ('Haukke', 3632938, 0x8003000e),
}
SOLO = {
    'DutyFailed!!!.pcap': ('Failed', None, 0x80030016),
    'TrainingWithSilvaire_Update4_FightInstanceZone.pcap': ('Silvaire', None, 0x80030016),
    'ADangerousProposition_Update5_DutyComplete_backToZone.pcap': ('Proposition', None, 0x80030017),
    'UnderneathTheSultantree_InstanceKillCS.pcap': ('Sultantree', None, 0x80060025),
}


def period(t):
    return datetime.datetime.fromtimestamp(t, datetime.timezone.utc).strftime('%Y-%m')


def scene(o, b, month):
    if month in ('2013-02','2013-03','2013-04','2013-06'):
        size = {0x1c3:32, 0x1c4:40, 0x1c7:152, 0x1c8:280, 0x1ca:1048}.get(o)
    elif month=='2016-01' and o==0x1c3:
        size = 40
    else:
        return
    if len(b)==size and b[20] <= (size-24)//4:
        return u32(b,8), u16(b,12), u32(b,16)


def skill(o, b, month):
    if o == 0x196 and len(b)==32 and u32(b)==u32(b,8):
        duration = struct.unpack_from('<f',b,12)[0]
        if 0 < duration <= 120:
            return 'cast', u32(b), round(duration,3)
    if month == '2013-06':
        if (o,len(b)) not in ((0x146,96),(0x147,1192)):
            return
    elif (o,len(b)) not in ((0x198,88),(0x1a9,1192)):
        return
    i = 8 if o in (0x1a9,0x147) else 0
    if u16(b,i)==u32(b,i+4):
        return 'multi' if i else 'single', u16(b,i), ''


def dungeon(r, run, boss, director):
    # Keep stream order. Exclude client responses whose clocks differ.
    start = r[0][0]
    spawns = {}
    pending = {}
    hp = previous = ''
    for t,a,o,b in r:
        month = period(t)
        if month != ('2013-06' if director>>16==0x8006 else '2013-04'):
            continue
        def row(kind, layout='', base='', value='', detail=''):
            return run, t-start, kind, layout, base, value, detail, hp, previous
        if boss and o==0x190 and len(b)==640 and a>>24 in (68,69):
            spawns[a] = u32(b), u32(b,4)
            if spawns[a][0]==boss:
                hp = previous = ''
            yield row('create', *spawns[a], u32(b,88))
        if a in spawns:
            if spawns[a][0]==boss and (o,len(b)) in ((0x140,392),(0x141,96)):
                sample = f'{u32(b,16 if o==0x140 else 12)}/{u32(b,20)}'
                if sample != hp:
                    previous, hp = hp, sample
            if o==0x142 and len(b)==24:
                category = u16(b)
                if category==15:
                    key = u32(b,12)
                    pending.pop((a,key),None)
                    yield row('interrupt', *spawns[a], key, u32(b,4))
                if spawns[a][0]==boss and category in (30,31):
                    yield row('part-control', *spawns[a], category, u32(b,4))
            if spawns[a][1]==266 and o==0x141 and len(b)==96 and not u32(b,12):
                yield row('part-zero', *spawns[a], u32(b,20))
            action = skill(o,b,'2013-04')
            if action:
                kind, key, duration = action
                if kind=='cast':
                    pending[a,key] = t,duration
                elif (a,key) in pending:
                    at,seconds = pending.pop((a,key))
                    if abs(t-at-seconds)<=1:
                        duration = f'cast+{t-at}s'
                yield row(kind, *spawns[a], key, duration)
        if o==0x226 and len(b)==16 and u32(b)==director:
            yield row('progress',value=b[6:10].hex(' '))
        if o==0x143 and len(b)==32 and u32(b,4)==director and u16(b) in (100,101,109):
            yield row('control',value=u16(b),detail=f'{u32(b,8):08x} {u32(b,12):08x}')
        if o==0x142 and len(b)==24 and u16(b)==207 and a==u32(b,8):
            yield row('transfer',value=u32(b,4),detail=u32(b,16))
        if o==0x1cc and len(b)==24 and u32(b,8)==director:
            yield row('start',value=b[12],detail=u32(b,16))
        if o==0x1cd and len(b)==16 and u32(b)==director:
            yield row('finish',value=b[4])
        event = scene(o,b,month)
        if event:
            h,s,f = event
            yield row('scene',value=f'{h:08x}/{s}',detail=f'{f:08x}')


def legacy_ifrit(rows):
    # Keep packed codes separate from ARR. Select by frequency, not a name.
    events = [(t,a,u32(b,4)) for t,a,o,b in rows
              if period(t)=='2012-11' and a>>24==0x47 and (o,len(b)) in ((0x139,56),(0x13a,184))]
    if events:
        primary = Counter(a for t,a,key in events).most_common(1)[0][0]
        for t,a,key in events:
            if a==primary and key>>24==0x21:
                yield 'Ifrit-legacy',t-rows[0][0],'packed', '', '', f'{key:08x}', '', '', ''


def analyze(folder):
    cameras = Path(__file__).resolve().parents[1]/'server/Sapphire/src/world/Event/CameraScenes.inc'
    keys = {(int(h,16),int(s)) for h,s in re.findall(r'{\s*(0x\w+),\s*(\d+)\s*}',cameras.read_text())}
    assert keys and all(h>>16 in (1,11,0x8006) for h,s in keys)
    scenes, coverage, actions = Counter(), Counter(), Counter()
    timeline, digests = [], set()
    for path in sorted(folder.iterdir()):
        if path.suffix.lower() not in ('.xiv','.pcap','.pcapng'):
            continue
        digest = hashlib.sha256(path.read_bytes()).digest()
        if digest in digests:
            coverage[path.suffix,'duplicate'] += 1
            continue
        digests.add(digest)
        rows = read(path)
        months = Counter(period(t) for t,*_ in rows if t)
        coverage[path.suffix,months.most_common(1)[0][0] if months else 'no dated IPC'] += 1
        duty = RUNS.get(path.name) or SOLO.get(path.name)
        if duty and rows:
            timeline.extend(dungeon(rows,*duty))
        if path.name=='ifrit_fight.xiv':
            timeline.extend(legacy_ifrit(rows))
        seen = set()
        for t,a,o,b in rows:
            month = period(t)
            event = scene(o,b,month)
            if event and (t,event) not in seen:
                seen.add((t,event))
                h,s,f = event
                camera = int((h,s) in keys) if h>>16 in (1,11,0x8006) else ''
                scenes[month,f'{h:08x}',s,f'{f:08x}',camera] += 1
            if month in ('2013-04','2013-06') and 0x40 <= a>>24 < 0x50:
                action = skill(o,b,month)
                if action and (t,a,o,b) not in seen:
                    seen.add((t,a,o,b))
                    kind,key,duration = action
                    actions[month,key,kind,duration] += 1
    for key,count in sorted(coverage.items()):
        print(*key,count)
    return {
        'scenes': (('month','handler_hex','scene','mask_hex','camera_table_33','samples'),
                   [(*k,v) for k,v in sorted(scenes.items())]),
        'actions': (('month','action','packet','cast_seconds','samples'),
                    [(*k,v) for k,v in sorted(actions.items())]),
        'runs': (('duty','second','packet','layout','base','value','detail',
                  'last_final_boss_hp','previous_distinct_hp'),timeline)
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--out',type=Path)
    args = parser.parse_args()
    for name,(header,rows) in analyze(args.folder).items():
        print(name,len(rows))
        if args.out:
            args.out.mkdir(parents=True,exist_ok=True)
            with (args.out/(name+'.csv')).open('w',newline='',encoding='utf8') as f:
                writer = csv.writer(f,lineterminator='\n')
                writer.writerow(header)
                writer.writerows(rows)
