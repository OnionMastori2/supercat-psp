#!/usr/bin/env python3
"""ActionScript 3 -> C++ transpiler for the game's own scripts.
usage: as2cpp.py <decompiled scripts dir> <output dir>"""
import sys, os, re, json
from collections import defaultdict
import as3parse, psp_patches
from as3parse import N
HERE = os.path.dirname(os.path.abspath(__file__))
SKIP_DIRS = ('starling', 'com', 'mx')
SKIP = {'Main', 'StringsDebugState', 'StringsDebugState__StringXML', 'DebugInputPanel', 'StringsManager', 'TextureManager'}
SKIP_RE = re.compile(r'^(TextureManager_|StringsManager_)')
RES = set('''alignas alignof and asm auto bitand bitor bool char class compl const constexpr decltype delete double enum explicit export extern
float friend goto inline int long mutable namespace new noexcept not operator or private protected public register short signed sizeof static struct
template this throw typedef typeid typename union unsigned using virtual void volatile wchar_t xor default EOF NULL near far M_PI unix linux mips
sin cos time Num Var Obj Str S cid__'''.split())
def mg(n): return n + '_' if n in RES else n

class CI:
    def __init__(s, name, pkg):
        s.name, s.pkg = name, pkg; s.full = (pkg + '.' if pkg else '') + name; s.cpp = name; s.sup = None; s.native = False
        s.embed = None; s.interface = False; s.mem = {}; s.ctor = None; s.node = None; s.subs = []; s.members = []
    def __repr__(s): return '<%s>' % s.full
    def find(s, n, static=None):
        c = s
        while c:
            m = c.mem.get(n)
            if m and (static is None or m.static == static): return m
            c = c.sup
        return None
    def isa(s, o):
        c = s
        while c:
            if c is o: return True
            c = c.sup
        return False
class Mem:
    def __init__(s, kind, name, owner, static=False, type=None, params=None, ret=None, node=None):
        s.kind, s.name, s.owner, s.static, s.type, s.params, s.ret, s.node = kind, name, owner, static, type, params, ret, node
        s.get = s.set = False; s.const = None; s.virt = False; s.infer = None
class Vec:
    def __init__(s, e): s.e = e
    def __eq__(s, o): return isinstance(o, Vec) and o.e == s.e
    def __hash__(s): return hash(('v', s.e))
NUMT = ('int', 'uint', 'Number', 'Boolean')
class Err(Exception): pass

class Param:
    def __init__(s, name, type, default=None, has=False, rest=False): s.name, s.type, s.default, s.has, s.rest = name, type, default, has, rest

class T:
    def __init__(s, src, out):
        s.src, s.out = src, out; s.classes = {}; s.bycpp = {}; s.simple = defaultdict(list); s.lits = {}; s.litl = []
        s.warn = defaultdict(int); s.inf = {}; s.rec = None; s.dyn_get = set(); s.dyn_set = set(); s.dyn_call = set(); s.tramps = {}
        s.OBJ = CI('Obj', ''); s.OBJ.native = True; s.OBJ.interface = True; s.bycpp['Obj'] = s.OBJ
        s.starvars = set(); s.rec = {}; s.load_stub(); s.load_user()
    def lit(s, v):
        if v not in s.lits: s.lits[v] = len(s.litl); s.litl.append(v)
        return 'S(%d)' % s.lits[v]
    # ---------- native API
    def stubtype(s, t):
        t = t.strip()
        if t in ('int', 'uint', 'Number', 'Boolean', 'String', '*', 'void', 'Function'): return t
        if t.startswith('vec '): return Vec(s.stubtype(t[4:]))
        if t in s.classes: return s.classes[t]
        if t in s.bycpp: return s.bycpp[t]
        raise Err('stub type ' + t)
    def load_stub(s):
        lines = [l.rstrip() for l in open(HERE + '/native.stub') if l.strip() and l[0] != '#']
        for l in lines:
            m = re.match(r'class ([\w.]+)(?: : ([\w.]+))? = (\w+)', l)
            if m:
                pkg, _, n = m.group(1).rpartition('.'); c = CI(n, pkg); c.native = True; c.cpp = m.group(3); s.classes[c.full] = c; s.bycpp[c.cpp] = c
        cur = None
        for l in lines:
            m = re.match(r'class ([\w.]+)(?: : ([\w.]+))? = (\w+)', l)
            if m: cur = s.classes[m.group(1)]; cur.sup = s.classes[m.group(2)] if m.group(2) else None; continue
            k, rest = l.split(' ', 1)
            def ps(t):
                out = []
                for a in (t.split(',') if t.strip() else []):
                    n, ty = a.split(':', 1); ty, _, d = ty.partition('=')
                    out.append(Param(n, s.stubtype(ty), None, bool(d)))
                return out
            if k == 'c': cur.ctor = ps(rest.strip()[1:-1]); continue
            static = k[0] == 's'; k = k[-1] if static else k
            if k == 'f':
                m = re.match(r'(\w+)\((.*)\):(.+)', rest); cur.mem[m.group(1)] = Mem('method', m.group(1), cur, static, params=ps(m.group(2)), ret=s.stubtype(m.group(3)))
            else:
                n, ty = rest.split(':'); me = Mem('prop' if k == 'p' else 'field', n, cur, static, s.stubtype(ty)); me.get = me.set = True; cur.mem[n] = me
    # ---------- user classes
    def load_user(s):
        nodes = []
        for r, d, f in sorted(os.walk(s.src)):
            rel = os.path.relpath(r, s.src)
            if rel.split(os.sep)[0] in SKIP_DIRS: continue
            for x in sorted(f):
                n = x[:-3]
                if not x.endswith('.as') or n in SKIP or SKIP_RE.match(n): continue
                nodes += as3parse.Parser(psp_patches.apply(n, open(os.path.join(r, x), encoding='utf8').read()), x).file()
        for n in nodes:
            c = CI(n.name, n.pkg); c.node = n; c.interface = n.interface
            for a, args in n.meta:
                if a == 'Embed': c.embed = args.get('symbol', '?')
            if c.cpp in s.bycpp: c.cpp = n.pkg.split('.')[0] + '_' + n.name
            s.classes[c.full] = c; s.bycpp[c.cpp] = c
        s.pkgs = {c.pkg for c in s.classes.values()}
        s.user = [c for c in s.classes.values() if c.node]
        for c in s.user:
            c.sup = s.resolve(c, c.node.ext) if c.node.ext else None
            if c.node.ext and not isinstance(c.sup, CI): raise Err('%s extends %s?' % (c, c.node.ext))
        for c in s.user:
            for f in c.node.fields:
                m = Mem('field', f.name, c, f.static, s.ty(c, f.type), node=f); c.mem[f.name] = m
                m.isconst = f.const; m.decl = m.type
            for f in c.node.methods:
                f.owner = c; f.ps = [Param(p.name, s.ty(c, p.type), p.default, p.default is not None, p.rest) for p in f.params]; f.rt = s.ty(c, f.ret)
                if f.name == c.name and f.kind == 'method': c.ctor = f.ps; c.ctornode = f; continue
                if f.kind == 'method': c.mem[f.name] = Mem('method', f.name, c, f.static, params=f.ps, ret=f.rt, node=f)
                else:
                    m = c.mem.get(f.name) or Mem('prop', f.name, c, f.static); m.type = f.rt if f.kind == 'get' else f.ps[0].type
                    setattr(m, f.kind, True); setattr(m, f.kind + 'node', f); c.mem[f.name] = m
            if c.ctor is None: c.ctornode = None
        s.assigned = set()
        for c in s.user: s.scan_assign(c)
        for c in s.user:
            if c.sup: c.sup.subs.append(c)
        for c in s.classes.values():
            if c.native and c.sup: c.sup.subs.append(c)
        # virtual methods
        for c in s.user:
            for n, m in c.mem.items():
                if m.kind in ('method', 'prop') and not m.static and c.sup:
                    b = c.sup.find(n, False)
                    if b:
                        if b.owner.native: s.warn['override native %s.%s' % (b.owner.cpp, n)] += 1
                        b.virt = True; m.over = True
                        while b.owner.sup and b.owner.sup.find(n, False): b = b.owner.sup.find(n, False); b.virt = True
        # class ids: preorder
        s.cid = {}; k = [1]
        def walk(c):
            lo = k[0]; k[0] += 1
            for x in sorted(c.subs, key=lambda x: x.cpp): walk(x)
            s.cid[c] = (lo, k[0] - 1)
        for c in sorted(s.classes.values(), key=lambda c: c.cpp):
            if not c.sup: walk(c)
        s.ncid = k[0]
    def scan_assign(s, c):
        def rec(n):
            if isinstance(n, N):
                if n.k in ('assign', 'preinc', 'postinc'):
                    l = n.l if n.k == 'assign' else n.e
                    if l.k == 'dot': s.assigned.add(l.n)
                    elif l.k == 'id': s.assigned.add(l.n)
                for v in n.__dict__.values():
                    if not isinstance(v, (CI, Mem)): rec(v)
            elif isinstance(n, (list, tuple)):
                for x in n: rec(x)
        rec(c.node.methods); rec(c.node.fields)
    def resolve(s, c, name):
        """class name -> CI | 'Ext' | None"""
        if '.' in name:
            if name in s.classes: return s.classes[name]
            return 'Ext' if name.split('.')[0] in ('flash', 'com', 'mx', 'starling') else None
        imps = c.node.imports; ext = None
        for i in imps:
            if i.endswith('.' + name): return s.classes.get(i) or 'Ext'
        p = (c.pkg + '.' if c.pkg else '') + name
        if p in s.classes: return s.classes[p]
        hits = [s.classes[i[:-1] + name] for i in imps if i.endswith('.*') and i[:-1] + name in s.classes]
        if hits:
            st = [h for h in hits if h.pkg.startswith('starling')]; return (st or hits)[0]
        if name in s.classes: return s.classes[name]
        return None
    EXTN = {'ContextMenu', 'DebugInputPanel', 'StringsDebugState', 'Main', 'KeyboardEvent', 'Event', 'Error', 'ArgumentError', 'Capabilities', 'URLRequest', 'URLVariables', 'TextField', 'TextFormat', 'SoundMixer', 'AudioPlaybackMode',
            'NativeApplication', 'Keyboard', 'ByteArray', 'SystemIdleMode', 'Bitmap', 'BitmapData', 'TimerEvent', 'MouseEvent', 'Shape', 'XML', 'XMLList', 'Class', 'Matrix3D', 'Vector3D'}
    def ty(s, c, t):
        if isinstance(t, tuple): return Vec(s.ty(c, t[1]))
        if t in ('int', 'uint', 'Number', 'Boolean', 'String', '*', 'void', 'Function'): return t
        if t == 'Object': return '*'
        r = s.resolve(c, t)
        if r is None:
            if t in s.EXTN: return 'Ext'
            s.warn['unknown type ' + t] += 1; return 'Ext'
        return r
    # ---------- C++ types
    def ct(s, t):
        if isinstance(t, CI):
            if t.interface: return 'Obj*'
            while t.embed: t = t.sup
            return t.cpp + '*'
        if isinstance(t, Vec): return 'Array*'
        return {'int': 'int', 'uint': 'uint', 'Number': 'Num', 'Boolean': 'bool', 'String': 'Str*', '*': 'Var', 'void': 'void', 'Function': 'Fn*', 'Ext': 'Var', 'null': 'Obj*'}[t]
    def isobj(s, t): return isinstance(t, (CI, Vec)) or t in ('String', 'Function', 'null')
    def dflt(s, t): return {'int': '0', 'uint': '0', 'Number': 'NAN', 'Boolean': 'false', '*': 'Var()', 'Ext': 'Var()'}.get(t, 'nullptr') if not isinstance(t, (CI, Vec)) else 'nullptr'
    def co(s, e, t):
        """coerce (code,type) to type t"""
        c, f = e
        if f == t: return c
        if t == 'Ext' or t == '*':
            if f == '*': return c
            if f == 'Ext': return 'Var()'
            if f == 'null': return 'Var((Obj*)nullptr)'
            if f == 'Boolean': return 'Var(bool(%s))' % c
            return 'Var(%s)' % c
        if f == 'Ext':
            return s.dflt(t) if t != 'Number' else '0.0f'
        if f == 'void': return '(%s,%s)' % (c, s.dflt(t))
        if t == 'void': return c
        if t == 'Number':
            if re.fullmatch(r'-?\d+', c): return c + '.0f'
            if f in ('int', 'uint', 'Boolean'): return 'Num(%s)' % c
            if f == '*': return '%s.n()' % s.pr(c)
            if f == 'null': return '0.0f'
            return 'str2num(%s)' % c if f == 'String' else 'NAN'
        if t in ('int', 'uint'):
            if f in ('int', 'uint', 'Boolean'): return '%s(%s)' % (t, c) if not re.fullmatch(r'\d+', c) else c
            if f == 'Number':
                if c.startswith('Num(int(') and False: return c
                m = re.fullmatch(r'(ffloor|fceil|fround)\((.*)\)', c)
                if m and balanced(m.group(2)): return 'i%s(%s)' % (m.group(1)[1:], m.group(2))
                return 'toint(%s)' % c
            if f == '*': return '%s.i()' % s.pr(c)
            if f == 'null': return '0'
            return 'toint(str2num(%s))' % c if f == 'String' else '0'
        if t == 'Boolean': return s.tb(e)
        if t == 'String':
            if f == 'null': return '(Str*)nullptr'
            if f == '*': return '%s.s()' % s.pr(c)
            return 'tostr(%s)' % c
        if t == 'Function': return '(Fn*)nullptr' if f == 'null' else '(Fn*)(%s)%s' % (c, '.o()' if f == '*' else '')
        ctt = s.ct(t)
        if f == 'null': return '(%s)nullptr' % ctt
        if f == '*': return 'cast<%s>(%s.o())' % (ctt[:-1], s.pr(c))
        if isinstance(t, CI) and isinstance(f, CI):
            if t.interface: return '(Obj*)(%s)' % c
            if f.isa(t): return c
            return 'cast<%s>(%s)' % (ctt[:-1], c)
        if isinstance(f, Vec) or isinstance(t, Vec): return '(%s)(%s)' % (ctt, c)
        if f == 'String' or t == 'String' or f == 'Function': return '(%s)(Obj*)(%s)' % (ctt, c)
        raise Err('coerce %r -> %r: %s' % (f, t, c))
    def pr(s, c): return c if re.fullmatch(r'[\w.>\-]+|[\w:>\-]+\([^()]*\)', c) and not c.startswith('-') else '(%s)' % c
    def tb(s, e):
        c, f = e
        if f == 'Boolean': return c
        if f in ('int', 'uint'): return '(%s!=0)' % c
        if f == 'Number': return 'nb(%s)' % c
        if f == '*': return '%s.b()' % s.pr(c)
        if f in ('Ext', 'null'): return 'false'
        if f == 'String': return 'sb(%s)' % c
        return '((%s)!=nullptr)' % c

def balanced(t):
    d = 0
    for ch in t:
        if ch == '(': d += 1
        elif ch == ')':
            d -= 1
            if d < 0: return False
    return d == 0
