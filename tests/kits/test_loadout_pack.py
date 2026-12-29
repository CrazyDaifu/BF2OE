"""Read a prepared custom loadout ZIP and check browser actions, layout and textures."""
from pathlib import Path
import re
import sys
import zipfile


def check(path):
    with zipfile.ZipFile(path) as pack:
        assert pack.testzip() is None
        names = set(pack.namelist())
        panel = pack.read('BF2OECKXP/ui/layout/panel.con').decode('ascii')
        nodes = {}
        for line in panel.splitlines():
            match = re.fullmatch(r'hudBuilder.create\w+Node \S+ (\S+) (-?\d+) (-?\d+) (\d+) (\d+)', line)
            if match:
                name = match[1]
                assert name not in nodes, name
                nodes[name] = tuple(int(n) for n in match.groups()[1:])
        dx, dy, _, _ = nodes['CKXPTool0']
        dx -= 274
        dy -= 150
        buttons = []
        for index, command in enumerate(list('FTAGPLR') + ['S%d' % i for i in range(8)]):
            suffix = str(index) if index < 7 else command
            node = 'CKXPTool' + suffix
            bounds = nodes[node]
            assert nodes['CKXPToolLabel' + suffix] == bounds
            x, y, w, h = bounds
            assert 0 <= x < x + w <= 800 and 0 <= y < y + h <= 600
            action = 'BF2OECKXP/ui/actions/tool' + suffix + '.con'
            assert pack.read(action).decode('ascii').strip() == 'Console.run __ckxp_tool_' + command
            fragment = panel.split('ButtonNode CKXPPanel ' + node + ' ', 1)[1].split('hudBuilder.create', 1)[0]
            assert 'run /Menu/' + action in fragment
            assert 'setButtonNodeMouseArea 0 0 %d %d' % (w,h) in fragment
            buttons.append(bounds)
        for node in nodes:
            if re.fullmatch(r'CKXP(Pick\d+|Slot\d+|First|Prev|Next|Last|Reset)', node):
                x,y,w,h = nodes[node]
                buttons.append((x+dx,y+dy,w,h))
        for i,(x,y,w,h) in enumerate(buttons):
            for a,b,c,d in buttons[:i]:
                assert x+w<=a or a+c<=x or y+h<=b or b+d<=y, ((x,y,w,h),(a,b,c,d))
        aliases = set()
        for line in panel.splitlines():
            if line.startswith('Console.run __ckxp_catalog_'):
                assert len(line)<192 and panel.index(line)<panel.index('Console.run __ckxp_ready')
                match = re.fullmatch(r'Console.run __ckxp_catalog_[0-8]_(\d+)_(?:-|a[0-9a-f]*)_[A-Za-z0-9_-]{1,63}',line)
                assert match, line
                if int(match[1]):
                    aliases.add(match[1])
        for key in aliases:
            for variant in ('','s'):
                assert 'HUD/Texture/Ingame/BF2OECKXP/editor/alias'+key+variant+'.dds' in names
        for i in range(8):
            assert ('CKXPAlias%d'%i in nodes) == bool(aliases)
            assert ('CKXPSideAlias%d'%(i+1) in nodes) == bool(aliases)
        for i in range(1,5):
            assert pack.read('HUD/Texture/Ingame/BF2OECKXP/editor/grant%d.dds'%i)[:4] == b'DDS '
        assert nodes['CKXPGrantRoot'][:2] == (1600,1200)
        print(path.name, 'OK', len(buttons), 'buttons,', len(aliases), 'aliases')


if __name__ == '__main__':
    if len(sys.argv) < 2:
        raise SystemExit('Pass prepared loadout ZIP paths')
    for arg in sys.argv[1:]:
        check(Path(arg))
