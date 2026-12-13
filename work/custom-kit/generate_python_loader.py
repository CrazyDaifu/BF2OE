from pathlib import Path
import json


def generate(work):
    source = (work / 'custom-kit/bf2oe_progression_loader.py').read_text(encoding='ascii')
    # Native buffer is 8192 bytes; a 511-byte path can quote to 1022 bytes.
    # Reserve another 128 bytes for prefix/newline/NUL, without enlarging it.
    if len(source) + 1024 + 128 > 8192:
        raise ValueError('Fixed loader exceeds the bounded native bootstrap buffer')
    (work / 'native/custom_kit_p349/python_loader_source.h').write_text(
        '// Generated from custom-kit/bf2oe_progression_loader.py.\n'
        'static const char ProgressionPythonLoaderSource[]=' + json.dumps(source) + ';\n',
        encoding='ascii')


if __name__ == '__main__':
    generate(Path(__file__).resolve().parent.parent)
