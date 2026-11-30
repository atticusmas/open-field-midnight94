#!/usr/bin/env python3
"""Build the compact Optic audition maps from the pinned public recordings."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from prepare_optic_sfz import KEYS, events, midi, pcm16, prepare


def source_regions(text):
    global_settings = {}
    group_settings = global_settings
    settings = group_settings
    row = None
    for key, value in events(text):
        if key == 'section':
            if row is not None:
                yield row
                row = None
            if value == 'global':
                settings = group_settings = global_settings = {}
            elif value == 'group':
                settings = group_settings = global_settings.copy()
            elif value == 'region':
                settings = row = group_settings.copy()
            else:
                raise ValueError(f'Unrecognized section {value}')
        else:
            if key == 'key':
                settings.update(lokey=value, hikey=value, pitch_keycenter=value)
            else:
                settings[key] = value
    if row is not None:
        yield row


def note(row):
    return midi(row['pitch_keycenter'])


def arrange(rows, maximum):
    rows = sorted(rows, key=note)
    assert len({note(row) for row in rows}) == len(rows)
    if len(rows) <= maximum:
        return rows
    kept = [rows[round(i*(len(rows)-1)/(maximum-1))].copy() for i in range(maximum)]
    start = midi(rows[0]['lokey'])
    for i, row in enumerate(kept):
        end = (note(row)+note(kept[i+1]))//2 if i+1 < len(kept) else midi(rows[-1]['hikey'])
        row.update(lokey=str(start), hikey=str(end))
        start = end+1
    return kept


def pcm_for_playback(source, output, cents):
    if cents == 0:
        try:
            raw, _ = pcm16(source)
        except ValueError:
            pass
        else:
            output.write_bytes(raw)
            return
    source_rate = int(subprocess.check_output([
        'ffprobe','-v','error','-select_streams','a:0','-show_entries','stream=sample_rate',
        '-of','csv=p=0',source,
    ]))
    # Retag sample playback rate for tuning without changing any frame index.
    tuned_rate = round(source_rate * 2**(cents/1200))
    subprocess.run([
        'ffmpeg','-nostdin','-v','error','-i',source,'-af',
        f'asetrate={tuned_rate},aresample=osf=s16:dither_method=triangular',
        '-map_metadata','-1','-fflags','+bitexact','-c:a','pcm_s16le',output,
    ],check=True)


def instrument(name, rows, samples, output):
    with TemporaryDirectory() as temporary:
        work = Path(temporary)
        text = []
        for row in rows:
            wave = samples(row['sample'])
            filename = f'{name} {note(row):03d}.wav'
            pcm_for_playback(wave,work/filename,int(row.get('tune','0')))
            fields = [f'{k}={v}' for k,v in row.items() if k in KEYS and k not in {'sample','key','lovel','hivel'}]
            text.append(f'<region> sample="{filename}" ' + ' '.join(fields))
        source = work/(name+'.sfz')
        source.write_text('\n'.join(text)+'\n')
        regions, waves, bank_bytes = prepare(source,output/name)
    assert regions==waves and 1 < waves <= 11
    return {'name':name,'regions':regions,'wavs':waves,'disk_file_slots':waves+1,
            'ram_bank_bytes':bank_bytes,'midi_range':[midi(rows[0]['lokey']),midi(rows[-1]['hikey'])],
            'roots':[note(row) for row in rows],
            'loops':sum(row.get('loop_mode') in {'loop_continuous','loop_sustain'} for row in rows)}


def sha256(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source,'sha256').hexdigest()


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--inputs',type=Path,required=True,help='Archives and extracted FreePats sources in the pinned directories')
    cli.add_argument('--out',type=Path,required=True,help='A new output directory')
    args=cli.parse_args()
    args.out.mkdir(parents=True)
    originals=args.out/'Licenses'
    originals.mkdir()
    banks=args.out/'Audition Instruments'
    pins={
        'Finger Bass YR':('finger-bass.7z','https://github.com/freepats/electric-bass-YR/releases/download/2019-09-30/FingerBassYR-SFZ%2BWAV-20190930.7z'),
        'Tubular Bells':('tubular-bells.7z','https://github.com/freepats/tubular-bells1/releases/download/2024-11-30/TubularBells-small-SFZ%2BWAV-20241130.7z'),
        'Hohner Accordion':('accordion.7z','https://github.com/freepats/button-accordion-HN/releases/download/2024-03-29/ButtonAccordionHN-SFZ%2BWAV-20240329.7z'),
        'FSBS Jazz Guitar':('jazz-guitar.7z','https://github.com/freepats/electric-guitar-FSBS-jazz/releases/download/2026-08-07/EGuitarFSBS-jazz-bridge-small-SFZ%2BWAV-20260807.7z'),
        'Ergo Bowed':('ergo.zip','https://github.com/sfzinstruments/karoryfer.ergo/releases/download/v1.001/Karoryfer.Ergo_EUB.v1.001.zip'),
    }
    items=[]
    for name, directory in (('Finger Bass YR','finger-bass'),('Tubular Bells','tubular-bells-verified'),
                            ('Hohner Accordion','accordion'),('FSBS Jazz Guitar','jazz-guitar-verified')):
        path,=sorted((args.inputs/directory).rglob('*.sfz'))
        rows=[r for r in source_regions(path.read_text(encoding='utf-8-sig')) if r.get('trigger')!='release']
        item=instrument(name,arrange(rows,11),path.parent.joinpath,banks)
        shutil.copyfile(path.parent/'LICENSE.txt',originals/(name+'.txt'))
        items.append(item)
    with ZipFile(args.inputs/'ergo.zip') as bundle, TemporaryDirectory() as temp:
        tree='Ergo_EUB/'
        rows=list(source_regions(bundle.read(tree+'ergo_arco.sfz').decode('utf-8-sig')))
        medium=[r for r in rows if r.get('lovel')=='64' and r.get('seq_position','1')=='1']
        playable=arrange(medium,11)
        # The low register starts at MIDI 12 in the publisher's original map.
        names={name.casefold():name for name in bundle.namelist()}
        def materialize(sample):
            path=PurePosixPath(sample.replace('\\','/'))
            actual=names[(tree+path.as_posix()).casefold()]
            destination=Path(temp)/path.name
            destination.write_bytes(bundle.read(actual))
            return destination
        items.append(instrument('Ergo Bowed',playable,materialize,banks))
        (originals/'Ergo Bowed.txt').write_bytes(bundle.read(tree+'LICENSE'))
    for item in items:
        name, url = pins[item['name']]
        assert 'CC0 1.0 Universal' in (originals/(item['name']+'.txt')).read_text()
        item.update(license='CC0-1.0',source_url=url,source_archive=name,
                    source_sha256=sha256(args.inputs/name))
    (args.out/'manifest.json').write_text(json.dumps(items,indent=2)+'\n')
    for item in items:
        print(item['name'],item['disk_file_slots'],item['ram_bank_bytes'],item['midi_range'],item['loops'])


if __name__=='__main__':
    main()
