# Compiles the rebuild shaders offline with fxc (same profile as the mod's D3DCompile at start), so HLSL errors show
# before a launch. Usage: py -3.12 tools/hlsl_check.py [entry ...]   (default: every entry the mod compiles)
import re, subprocess, sys, os, tempfile

SRC = os.path.join(os.path.dirname(__file__), '..', 'mod', 'src', 'rebuild_gpu.inc')
FXC = r'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\fxc.exe'


def literal(text, name):
    i = text.index('static const char %s[] =' % name) + len('static const char %s[] =' % name)
    out = []
    while True:
        while text[i] in ' \t\r\n':
            i += 1
        if text.startswith('//', i):
            i = text.index('\n', i)
            continue
        if text[i] == ';':
            return ''.join(out)
        if text.startswith('R"', i):
            d = text[i + 2:text.index('(', i)]
            s = text.index('(', i) + 1
            e = text.index(')' + d + '"', s)
            out.append(text[s:e])
            i = e + len(d) + 2
            continue
        if text[i] == '"':
            j = i + 1
            buf = []
            while text[j] != '"':
                if text[j] == '\\':
                    c = text[j + 1]
                    buf.append({'n': '\n', 't': '\t', '"': '"', '\\': '\\'}.get(c, c))
                    j += 2
                else:
                    buf.append(text[j])
                    j += 1
            out.append(''.join(buf))
            i = j + 1
            continue
        raise SystemExit('parse error at %d: %r' % (i, text[i:i + 40]))


text = open(SRC, encoding='utf-8').read()
for name, entries in (('kRbHlsl', ['Clear', 'Splat', 'Resolve', 'SplatOwn', 'Resolve2', 'LookCell']), ('kRbMvHlsl', ['MvTile', 'MvFix']), ('kRbCloseHlsl', ['Close']), ('kRbLookHlsl', ['LookProbe'])):
    if name not in text:
        continue
    src = literal(text, name)
    want = sys.argv[1:] or entries
    f = os.path.join(tempfile.gettempdir(), name + '.hlsl')
    open(f, 'w').write(src)
    print('%s: %d bytes' % (name, len(src)))
    for e in entries:
        if e not in want:
            continue
        r = subprocess.run([FXC, '/nologo', '/T', 'cs_5_0', '/E', e, '/Fo', os.devnull, f], capture_output=True, text=True)
        msg = (r.stdout + r.stderr).strip().splitlines()
        bad = [m for m in msg if 'error' in m]
        print('  %-9s %s' % (e, 'OK' if r.returncode == 0 else 'FAIL'))
        for m in (bad or [m for m in msg if 'warning' in m])[:8]:
            print('     ', m.replace(f, name))
