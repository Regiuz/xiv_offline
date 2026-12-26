"""Synthetic boundaries. Optionally check the local evidence tables as well."""
import csv
import struct
import sys
import zlib
from pathlib import Path

from oldcap import bundles, monitor, scene, skill


def synthetic():
    body = struct.pack('<QIH2xIB3xII',0,0x10027,60000,0x2000,0,0,0)
    assert scene(0x1c3,body,'2013-04') == (0x10027,60000,0x2000)
    assert scene(0x1c3,body,'2016-01') is None
    assert scene(0x1c3,body[:20]+bytes([3])+body[21:],'2013-04') is None
    assert scene(0x1c3,body+bytes(8),'2016-01') == (0x10027,60000,0x2000)
    multi = struct.pack('<QH2xI',42,362,362) + bytes(1176)
    assert skill(0x1a9,multi,'2013-04') == ('multi',362,'')
    assert skill(0x1a9,multi,'2013-06') is None
    assert skill(0x147,multi,'2013-06') == ('multi',362,'')
    assert skill(0x147,multi[:12]+bytes(1180),'2013-06') is None
    ipc = struct.pack('<HHIII',20,0x1c3,0,1372000000,0)+body
    msg = struct.pack('<IIII',64,7,9,3)+ipc
    payload = zlib.compress(msg)
    header = struct.pack('<IIIHHII',1,0x13f,len(payload)+24,0,1,257,0)
    assert list(bundles(header+payload)) == [(25,[(1372000000,7,0x1c3,body)])]
    assert not list(bundles(header+payload[:-1]))
    legacy = struct.pack('<HHIII',64,3,7,9,0)+ipc
    wire = struct.pack('<IHHQ',1,16+256*64,256,0)+legacy*256
    assert len(next(bundles(wire))[1])==256
    for h,record in [(16,legacy),(24,struct.pack('<IIII',64,3,7,9)+ipc)]:
        data = b'XIV_MON_V1'+bytes(6)+struct.pack('<HH',1,1)+bytes(h-4)+record
        assert list(monitor(data,h))==[(h,[(1372000000,7,0x1c3,body)])]
        assert not list(monitor(data[:-1],h))


def evidence(folder):
    with (folder/'runs.csv').open() as f:
        rows = list(csv.DictReader(f))
    for duty,casts,matches in [('Tam-Tara',135,119),('Toto-Rak',53,48),('Haukke',48,42)]:
        run = [r for r in rows if r['duty']==duty]
        assert sum(r['packet']=='cast' for r in run)==casts
        assert sum(r['detail'].startswith('cast+') for r in run)==matches
        assert sum(r['packet']=='interrupt' for r in run)=={'Tam-Tara':16,'Toto-Rak':5,'Haukke':5}[duty]
        assert [r['detail'] for r in run if r['packet']=='scene' and r['value'].startswith('8003')] == (
            ['000183fc','00000400','00000000'] if duty=='Tam-Tara' else ['000183fc','00000000'])
    part = [r for r in rows if r['duty']=='Toto-Rak' and r['packet'].startswith('part-')]
    assert [(r['second'],r['value']) for r in part]==[('2210','31'),('2238','30'),('2238','2001'),('2238','31')]
    with (folder/'scenes.csv').open() as f:
        scenes = list(csv.reader(f))[1:]
        masks = {(m,h,s):v for m,h,s,v,*_ in scenes}
    assert len(masks)==len(scenes)==1140 and sum(int(r[-1]) for r in scenes)==1283
    assert masks['2013-04','00010027','2']=='00000001'
    assert masks['2013-06','00010027','2']=='00002000'
    assert masks['2016-01','0001006c','1']=='f8402efb'


if __name__ == '__main__':
    synthetic()
    if len(sys.argv)>1:
        evidence(Path(sys.argv[1]))
    print('oldcap checks passed')
