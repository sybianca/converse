# SPDX-License-Identifier: AGPL-3.0-only
"""Generate the eight-second CNVS-32 test material. No external dependencies."""
import math
from pathlib import Path
import struct
import wave
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1] / 'build' / 'renders' / 'cnvs-32'
RATE = 48000
SECONDS = 8


def write_tone(name, key):
    # The key alternates left/right so a missing channel is easy to identify.
    frames = bytearray()
    for i in range(RATE * SECONDS):
        sec, pos = divmod(i, RATE)
        fade = min(1, i / 480, (RATE * SECONDS - 1 - i) / 480)
        if key:
            fade = max(0, min(1, pos / 240, (RATE // 2 - pos) / 240)) if sec % 2 else 0
        value = round(32767 * fade * (0.25 if key else 0.125)
                      * math.sin(math.tau * (880 if key else 220) * i / RATE))
        left = value if not key or sec % 4 == 1 else 0
        right = value if not key or sec % 4 == 3 else 0
        frames.extend(struct.pack('<hh', left, right))
    with wave.open(str(ROOT / name), 'wb') as f:
        f.setparams((2, 2, RATE, 0, 'NONE', ''))
        f.writeframes(frames)


def reaper_project():
    # The first track feeds only channels 3/4 of the second, never the master.
    tracks = []
    for name in ('KEY', 'MAIN'):
        routing = ('NCHAN 2\n    MAINSEND 0 0' if name == 'KEY' else
                   'NCHAN 4\n    MAINSEND 1 0\n    AUXRECV 0 0 1 0 0 0 0 0 2 -1.0 0 -1 \"\"')
        tracks.append(f'''  <TRACK
    NAME "{name}"
    {routing}
    <ITEM
      POSITION 0
      LENGTH {SECONDS}
      NAME "{name}.wav"
      <SOURCE WAVE
        FILE "{name}.wav"
      >
    >
  >''')
    return '\n'.join(['<REAPER_PROJECT 0.1 "7.86" 0', '  TEMPO 120 4 4',
                      '  SAMPLERATE 48000 1 0', *tracks, '>', ''])


def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    project = ROOT / 'CNVS-32.RPP'
    if not project.exists():
        project.write_text(reaper_project(), encoding='utf-8')
    write_tone('MAIN.wav', False)
    write_tone('KEY.wav', True)
    xml = ET.Element('Converse', stateVersion='1', preset='CNVS-32')
    for key, value in dict(mode=0, time=250, feedback=0, mix=0, drive=0, wear=0,
                           wobble=0, duck=0, duck_dry=100, duck_source=1,
                           duck_threshold=-24, duck_release=150, output=0).items():
        ET.SubElement(xml, 'PARAM', id=key, value=str(value))
    ET.indent(xml)
    ET.ElementTree(xml).write(ROOT / 'CNVS-32.converse', encoding='utf-8', xml_declaration=True)


if __name__ == '__main__':
    main()
