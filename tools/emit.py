"""Function/expression emission."""
import re
from as3parse import N
from as2cpp import CI, Mem, Vec, Err, mg, NUMT, balanced, Param
CMP = ('==', '!=', '===', '!==', '<', '>', '<=', '>=')
STRM = {'charAt': (['int'], 'String'), 'charCodeAt': (['int'], 'int'), 'indexOf': (['String'], 'int'), 'substr': (['int', 'int'], 'String'), 'substring': (['int', 'int'], 'String'),
        'split': (['String'], None), 'toLowerCase': ([], 'String'), 'toUpperCase': ([], 'String'), 'toLocaleLowerCase': ([], 'String'), 'concat': (['String'], 'String'), 'toString': ([], 'String'), 'replace': (['String', 'String'], 'String')}
class Fn:
    """Emits one function body."""
    def __init__(s, t, c, f, static):
        s.t, s.c, s.f, s.static = t, c, f, static; s.loc = {}; s.key = (c.full, f.name if f else '<init>', f.kind if f else ''); s.out = []; s.ind = 1; s.tmp = 0
        if f:
            for p in f.ps: s.loc[p.name] = p.type
            s.order = []; s.hoist(f.body)
    def hoist(s, n):
        if isinstance(n, N):
            if n.k == 'var':
                for v, ty, _ in n.decls:
                    if v in s.loc: continue
                    ty = s.t.ty(s.c, ty)
                    if ty == '*': ty = s.t.inf.get(s.key + (v,), '*'); s.star(v)
                    s.loc[v] = ty; s.order.append(v)
            if n.k == 'lambda': return
            for v in n.__dict__.values(): s.hoist(v)
        elif isinstance(n, (list, tuple)):
            for x in n: s.hoist(x)
    def star(s, v): s.t.starvars.add(s.key + (v,))
    def record(s, key, ty):
        if key in s.t.starvars and ty != 'null': s.t.rec.setdefault(key, set()).add(ty)
    def w(s, l): s.out.append('  ' * s.ind + l)
    # ----- statements
    def body(s):
        for v in s.order: s.w('%s %s=%s;' % (s.t.ct(s.loc[v]), mg(v), s.t.dflt(s.loc[v])))
        for x in s.f.body.body:
            if getattr(s, 'late', None) and mentions(x, s.latenames): s.w(''.join(s.late)); s.late = []
            s.st(x)
    def blk(s, n):
        s.ind += 1
        if n.k == 'block':
            for x in n.body: s.st(x)
        else: s.st(n)
        s.ind -= 1
    def st(s, n):
        try: s.st_(n)
        except Err as e:
            raise Err('%s:%s %s' % (s.c.full, getattr(n, 'line', '?'), e)) if ':' not in str(e)[:60] else e
    def st_(s, n):
        k = n.k
        if k == 'block':
            for x in n.body: s.st(x)
        elif k == 'expr':
            c, ty = s.ex(n.e, stmt=True)
            if ty != 'Ext' and c: s.w(c + ';')
        elif k == 'var':
            for v, ty, init in n.decls:
                if init is None or (init.k == 'id' and init.n == 'undefined'): continue
                own = s.loc.pop(v) if s.c.find(v, False) else None       # 'var aabb = f(aabb.x)': the initialiser means the inherited member
                e = s.ex(init, own or s.loc[v])
                if own: s.loc[v] = own
                s.record(s.key + (v,), e[1])
                if s.loc[v] != 'Ext': s.w('%s=%s;' % (mg(v), s.t.co(e, s.loc[v])))
        elif k == 'if':
            c = s.cond(n.cond); first = True
            while True:
                s.w(('if(%s){' if first else '}else if(%s){') % c); s.blk(n.a); first = False
                if n.b is None: s.w('}'); return
                if n.b.k == 'if': n = n.b; c = s.cond(n.cond); continue
                s.w('}else{'); s.blk(n.b); s.w('}'); return
        elif k == 'while': s.w('while(%s){' % s.cond(n.cond)); s.blk(n.body); s.w('}')
        elif k == 'do': s.w('do{'); s.blk(n.body); s.w('}while(%s);' % s.cond(n.cond))
        elif k == 'for':
            if n.init: s.st(n.init)
            u = s.ex(n.upd, stmt=True)[0] if n.upd else ''
            s.w('for(;%s;%s){' % (s.cond(n.cond) if n.cond else '', u)); s.blk(n.body); s.w('}')
        elif k == 'return':
            if n.e is None: s.w('return%s;' % (' Var()' if s.f.rt in ('*', 'Ext') and not s.isctor else '')); return
            e = s.ex(n.e, s.f.rt); s.w('return %s;' % s.t.co(e, s.f.rt))
        elif k in ('break', 'continue'):
            if n.label: raise Err('label')
            s.w(k + ';')
        elif k == 'throw': s.w('as_throw("%s");' % s.c.name)
        elif k == 'switch':
            e = s.ex(n.e); consts = []
            for cv, b in n.cases:
                if cv is not None:
                    v = s.const(cv); consts.append(v if isinstance(v, int) and not isinstance(v, bool) else None)
            if e[1] in ('int', 'uint') and None not in consts and len(set(consts)) == len(consts):
                s.w('switch(%s){' % s.t.co(e, 'int')); it = iter(consts)
                for cv, b in n.cases: s.w('default:' if cv is None else 'case %d:' % next(it)); s.blk(N('block', body=b))
                s.w(';}')
            else:
                s.tmp += 1; v = 'sw%d_' % s.tmp; s.w('{auto %s=%s;int %sc=-1;' % (v, e[0], v)); i = 0
                for cv, b in n.cases:
                    if cv is not None: s.w('%sif(%s)%sc=%d;' % ('else ' if i else '', s.eq((v, e[1]), s.ex(cv)), v, i)); i += 1
                s.w('switch(%sc){' % v); i = 0
                for cv, b in n.cases:
                    if cv is None: s.w('default:')
                    else: s.w('case %d:' % i); i += 1
                    s.blk(N('block', body=b))
                s.w(';}}')
        elif k == 'try':
            s.w('try{'); s.blk(n.body); s.w('}catch(AsError&){')
            for _, _, b in n.catches: s.blk(b)
            s.w('}')
            if n.fin: s.w('{'); s.blk(n.fin); s.w('}')
        elif k == 'forin':
            o = s.ex(n.obj)
            if o[1] == 'Ext': return
            if not n.each: raise Err('for in')
            v = n.init.decls[0][0] if n.init.k == 'var' else n.init.e.n
            s.tmp += 1; a = 'fa%d_' % s.tmp; s.w('{Array* %s=%s;for(int %si=0;%si<%s->len;%si++){%s=%s;' % (a, s.t.co(o, s.t.bycpp['Array']), a, a, a, a, mg(v), s.t.co(('%s->at(%si)' % (a, a), '*'), s.loc[v])))
            s.blk(n.body); s.w('}}')
        else: raise Err('stmt ' + k)
    def cond(s, n): return strip(s.t.tb(s.ex(n)))
    # ----- constants
    def const(s, n):
        if n.k == 'num': return num(n.v)
        if n.k == 'str': return n.v
        if n.k == 'un' and n.op == '-':
            v = s.const(n.e); return -v if isinstance(v, (int, float)) else None
        if n.k == 'id' and n.n in ('true', 'false'): return n.n == 'true'
        if n.k in ('dot', 'id'):
            r = s.static_ref(n)
            if isinstance(r, Mem) and r.kind == 'field' and r.node and r.isconst and r.node.init is not None and r.node.init.k in ('num', 'str', 'un', 'id'):
                v = Fn(s.t, r.owner, None, True).const(r.node.init)
                if isinstance(v, (int, float)) and not isinstance(v, bool) and r.type == 'Number': return float(v)
                return v
        return None
    def cexp(s, v):
        if isinstance(v, bool): return ('true' if v else 'false', 'Boolean')
        if isinstance(v, int): return ('%du' % v, 'uint') if v > 0x7fffffff else (str(v), 'int')
        if isinstance(v, float): return (flt(v), 'Number')
        return (s.t.lit(v), 'String')
    # ----- names
    def flat(s, n):
        if n.k == 'id': return n.n
        if n.k == 'dot': f = s.flat(n.o); return f + '.' + n.n if f else None
        return None
    def cls(s, n):
        """is this node a class reference? CI | 'Ext' | None"""
        if n.k == 'id':
            if n.n in s.loc or s.c.find(n.n): return None
            r = s.t.resolve(s.c, n.n)
            if r is None and n.n in s.t.EXTN: return 'Ext'
            return r
        if n.k == 'dot':
            f = s.flat(n)
            if f and f.split('.')[0] in ('flash', 'starling', 'com') or f in s.t.classes:
                if f in s.t.classes: return s.t.classes[f]
                return 'Ext' if f and f.split('.')[-1][0].isupper() else None
        return None
    def static_ref(s, n):
        if n.k == 'id':
            if n.n in s.loc: return None
            m = s.c.find(n.n); return m if m and m.static else None
        c = s.cls(n.o)
        if isinstance(c, CI): return c.find(n.n, True)
        return None
    def this(s): return ('this', s.c)
    def recv(s, c): return c if c == 'this' else 'NN(%s)' % c
    def ftype(s, m):
        if m.kind == 'field' and m.type == '*' and m.node:
            key = (m.owner.full, m.name); s.t.starvars.add(key); return s.t.inf.get(key, '*')
        return m.type
    def lname(s, m): return ('%s::%s' % (m.owner.cpp, mg(m.name)))
    # ----- lvalues: returns ('raw', code, type) | ('prop', recvcode, mem) | ('idx',...) | ('dyn',...) | ('Ext',)
    def lv(s, n):
        if n.k == 'id':
            if n.n in s.loc: return ('raw', mg(n.n), s.loc[n.n], s.key + (n.n,)) if s.loc[n.n] != 'Ext' else ('Ext',)
            m = s.c.find(n.n)
            if m is None: raise Err('unknown id ' + n.n)
            return s.lvm('this' if not m.static else None, m)
        if n.k == 'dot':
            r = s.static_ref(n)
            if r: return s.lvm(None, r)
            if s.cls(n.o) is not None: s.ext('static %s' % s.flat(n)); return ('Ext',)
            o = s.ex(n.o); t = o[1]
            if t == 'Ext': return ('Ext',)
            if t == '*' or isinstance(t, CI) and t.interface: return ('dyn', s.t.co(o, s.t.OBJ) if t == '*' else o[0], n.n)
            if isinstance(t, CI):
                if t.cpp == 'Dictionary': return ('idx', o, s.cexp(n.n))
                m = t.find(n.n)
                if m is None: s.ext('%s.%s' % (t.cpp, n.n)); return ('Ext',)
                return s.lvm(o[0], m)
            if isinstance(t, Vec): return s.lvm(o[0], s.t.bycpp['Array'].find(n.n))
            raise Err('lv on %r' % (t,))
        if n.k == 'idx':
            o = s.ex(n.o)
            if o[1] == 'Ext': return ('Ext',)
            return ('idx', o, s.ex(n.i))
        raise Err('lvalue ' + n.k)
    def lvm(s, recv, m):
        if m.kind == 'field':
            ty = s.ftype(m)
            if ty == 'Ext': return ('Ext',)
            if m.node and m.isconst:
                pass
            return ('raw', s.lname(m) if m.static else '%s->%s' % (s.recv(recv), mg(m.name)), ty, (m.owner.full, m.name))
        if m.kind == 'prop': return ('prop', (m.owner.cpp + '::') if m.static else s.recv(recv) + '->', m)
        raise Err('assign to method ' + m.name)
    def ext(s, w): s.t.warn['ext ' + w] += 1
    def elem(s, t): return t.e if isinstance(t, Vec) else '*'
    def rdidx(s, o, i):
        c, t = o
        if isinstance(t, Vec) or isinstance(t, CI) and t.cpp == 'Array':
            return s.un_var('%s->at(%s)' % (s.recv(c), s.t.co(i, 'int')), s.elem(t))
        if isinstance(t, CI) and t.cpp == 'Dictionary': return ('%s->get(%s)' % (s.recv(c), s.t.co(i, '*')), '*')
        if t == '*' or isinstance(t, CI) and t.interface: return ('vidx(%s,%s)' % (s.t.co(o, '*'), s.t.co(i, '*' if i[1] not in ('int', 'uint', 'Number') else 'int')), '*')
        raise Err('index %r' % (t,))
    def un_var(s, c, t): return (c, '*') if t == '*' else (s.t.co((c, '*'), t), t)
    def refidx(s, o, i):
        c, t = o
        if isinstance(t, Vec) or isinstance(t, CI) and t.cpp == 'Array': return '%s->ref(%s)' % (s.recv(c), s.t.co(i, 'int'))
        if isinstance(t, CI) and t.cpp == 'Dictionary': return '%s->ref(%s)' % (s.recv(c), s.t.co(i, '*'))
        return 'vref(%s,%s)' % (s.t.co(o, '*'), s.t.co(i, '*' if i[1] not in ('int', 'uint', 'Number') else 'int'))
    def rdlv(s, l):
        if l[0] == 'Ext': return ('Var()', 'Ext')
        if l[0] == 'raw': return (l[1], l[2])
        if l[0] == 'prop': return ('%sget_%s()' % (l[1], l[2].name), l[2].type)
        if l[0] == 'idx': return s.rdidx(l[1], l[2])
        s.t.dyn_get.add(l[2]); return ('dget_%s(%s)' % (l[2], l[1]), '*')
    def wrlv(s, l, e, stmt):
        """store; returns (code,type)"""
        if l[0] == 'Ext': return (('' if e[1] == 'Ext' or pure(e[0]) else e[0]), 'Ext' if e[1] == 'Ext' or pure(e[0]) else e[1])
        if l[0] == 'raw':
            s.record(l[3], e[1]); r = '%s=%s' % (l[1], s.t.co(e, l[2])); return (r if stmt else '(%s)' % r, l[2])
        if l[0] == 'prop':
            m = l[2]
            if stmt: return ('%sset_%s(%s)' % (l[1], m.name, s.t.co(e, m.type)), 'void')
            return ('({auto v_=%s;%sset_%s(v_);v_;})' % (s.t.co(e, m.type), l[1], m.name), m.type)
        if l[0] == 'idx':
            el = s.elem(l[1][1]); v = s.t.co((s.t.co(e, el), el) if el != '*' else e, '*'); r = s.refidx(l[1], l[2])
            return ('({Var v_=%s;%s=v_;v_;})' % (v, r), '*')
        s.t.dyn_set.add(l[2]); return ('dset_%s(%s,%s)' % (l[2], l[1], s.t.co(e, '*')), '*')
    # ----- expressions
    def ex(s, n, want=None, stmt=False):
        k = n.k
        if k == 'num': return s.cexp(num(n.v))
        if k == 'str': return (s.t.lit(n.v), 'String')
        if k == 'id': return s.ident(n)
        if k == 'dot': return s.dot(n)
        if k == 'idx':
            o = s.ex(n.o)
            if o[1] == 'Ext': return ('Var()', 'Ext')
            return s.rdidx(o, s.ex(n.i))
        if k == 'call': return s.call(n)
        if k == 'new': return s.new(n)
        if k == 'array': return ('mkarr({%s})' % ','.join(s.t.co(s.ex(x), '*') for x in n.items), want if isinstance(want, Vec) else s.t.bycpp['Array'])
        if k == 'assign': return s.assign(n, stmt)
        if k in ('preinc', 'postinc'): return s.inc(n, stmt)
        if k == 'cond':
            c = s.t.tb(s.ex(n.c)); a = s.ex(n.a, want); b = s.ex(n.b, want); ta, tb = a[1], b[1]
            if ta == tb: t = ta
            elif ta in NUMT and tb in NUMT: t = 'Number' if 'Number' in (ta, tb) else 'int'
            elif ta == 'null' and s.t.isobj(tb): t = tb
            elif tb == 'null' and s.t.isobj(ta): t = ta
            elif isinstance(ta, CI) and isinstance(tb, CI): t = ta if tb.isa(ta) else tb if ta.isa(tb) else s.t.OBJ
            else: t = '*'
            return ('(%s?%s:%s)' % (c, s.t.co(a, t), s.t.co(b, t)), t)
        if k == 'comma': a = s.ex(n.a, stmt=True); b = s.ex(n.b, stmt=stmt); return ('(%s,%s)' % (a[0] or '(void)0', b[0]), b[1])
        if k == 'un':
            e = s.ex(n.e)
            if n.op == '!': return ('!%s' % paren(s.t.tb(e)), 'Boolean')
            if n.op == '-':
                if e[1] in ('int', 'uint', 'Boolean'): return ('-%s' % paren(s.t.co(e, 'int')), 'int')
                return ('-%s' % paren(s.t.co(e, 'Number')), 'Number')
            if n.op == '+': return e
            if n.op == '~': return ('~%s' % paren(s.t.co(e, 'int')), 'int')
            raise Err('unary ' + n.op)
        if k == 'bin': return s.bin(n)
        if k == 'object': return ('mkobj({%s})' % ','.join('%s,%s' % (s.t.co(s.cexp(a), '*'), s.t.co(s.ex(b), '*')) for a, b in n.items), '*')
        raise Err('expr ' + k)
    def ident(s, n):
        v = n.n
        if v == 'this': return s.this()
        if v == 'null': return ('nullptr', 'null')
        if v in ('true', 'false'): return (v, 'Boolean')
        if v == 'undefined': return ('Var()', '*')
        if v == 'NaN': return ('NAN', 'Number')
        if v in s.loc: return (mg(v), s.loc[v]) if s.loc[v] != 'Ext' else ('Var()', 'Ext')
        m = s.c.find(v)
        if m:
            cv = s.const(n)
            if cv is not None: return s.t2(cv, m)
            return s.rdm('this' if not m.static else None, m)
        if s.cls(n) is not None: return ('Var()', 'Ext')
        raise Err('unknown id ' + v)
    def t2(s, cv, m):
        e = s.cexp(cv); return (s.t.co(e, m.type), m.type) if m.type not in ('*',) else e
    def rdm(s, recv, m):
        if m.kind == 'method':
            if m.owner.native: raise Err('native method ref %s' % m.name)
            s.t.tramps[(m.owner, m.name)] = m
            return ('mkfn(%s,&tr_%s_%s)' % ('(Obj*)' + recv if recv else '(Obj*)nullptr', m.owner.cpp, m.name), 'Function')
        return s.rdlv(s.lvm(recv, m))
    def dot(s, n):
        cv = s.const(n)
        if cv is not None: return s.t2(cv, s.static_ref(n))
        r = s.static_ref(n)
        if r: return s.rdm(None, r)
        c = s.cls(n.o)
        if c is not None:
            f = s.flat(n)
            if f == 'Math.PI': return ('3.14159265f', 'Number')
            s.ext('static %s' % f); return ('Var()', 'Ext')
        if n.o.k == 'id' and n.o.n == 'Math': return ({'PI': '3.14159265f'}[n.n], 'Number')
        if n.o.k == 'id' and n.o.n == 'super': return s.superprop(n.n)
        o = s.ex(n.o); t = o[1]
        if t == 'Ext': return o
        if t == 'String' and n.n == 'length': return ('%s->len' % s.recv(o[0]), 'int')
        if isinstance(t, CI) and not t.interface and t.cpp != 'Dictionary' or isinstance(t, Vec):
            m = (s.t.bycpp['Array'] if isinstance(t, Vec) else t).find(n.n)
            if m is None: s.ext('%s.%s' % (getattr(t, 'cpp', 'Vec'), n.n)); return ('Var()', 'Ext')
            return s.rdm(o[0], m)
        return s.rdlv(s.lv(n))
    def superprop(s, name):
        m = s.c.sup.find(name); return ('%s::get_%s()' % (m.owner.cpp, name), m.type)
    def args(s, ps, args, what=''):
        out = []
        for i, a in enumerate(args):
            if i >= len(ps): s.t.warn['extra args ' + what] += 1; break
            out.append(s.t.co(s.ex(a, ps[i].type), ps[i].type))
        for p in ps[len(args):]:
            if not p.has: raise Err('missing arg %s for %s' % (p.name, what))
        return ','.join(out)
    def call(s, n):
        f = n.f; A = n.args
        if f.k == 'id':
            v = f.n
            if v == 'super':
                b = s.c.sup
                late = ''.join(s.late); s.late = []
                if b is None: return (late or '', 'void') if late else ('', 'Ext')
                return (late + '%s::ctor(%s)' % (b.cpp, s.args(b.ctor or [], A, b.cpp)), 'void')
            if v == 'trace': return ('', 'Ext')
            if v in ('int', 'uint', 'Number', 'Boolean', 'String') and v not in s.loc:
                e = s.ex(A[0]) if A else ('0', 'int')
                if v == 'String' and e[1] == 'null': return (s.t.lit('null'), 'String')
                if v == 'String' and e[1] == '*': return ('tostr(%s)' % e[0], 'String')
                return (s.t.co(e, v), v)
            if v == 'getTimer': return ('getTimer()', 'int')
            if v == 'isNaN': return ('nan_(%s)' % s.t.co(s.ex(A[0]), 'Number'), 'Boolean')
            if v in ('parseInt', 'parseFloat'): e = s.t.co(s.ex(A[0]), 'String'); return ('str2num(%s)' % e, 'Number') if v == 'parseFloat' else ('toint(str2num(%s))' % e, 'int')
            if v in ('navigateToURL', 'setTimeout', 'XML'): return ('Var()', 'Ext')
            if v not in s.loc and not s.c.find(v):
                c = s.cls(f)
                if c == 'Ext': return ('Var()', 'Ext')
                if isinstance(c, CI):
                    e = s.ex(A[0], c)
                    if e[1] == 'Ext': return e
                    return (s.t.co(e, c), c)
                raise Err('call ' + v)
            m = s.c.find(v)
            if m and m.kind == 'method': return s.callm('this' if not m.static else None, m, A)
        elif f.k == 'dot':
            if f.o.k == 'id' and f.o.n == 'Math' and f.o.n not in s.loc: return s.math(f.n, A)
            if f.o.k == 'id' and f.o.n == 'super':
                m = s.c.sup.find(f.n)
                if m is None: raise Err('super.' + f.n)
                r = s.callm('this', m, A); return (r[0].replace('this->', m.owner.cpp + '::', 1), r[1])
            if f.o.k == 'id' and f.o.n == 'String' and f.n == 'fromCharCode': return ('chr(%s)' % s.t.co(s.ex(A[0]), 'int'), 'String')
            r = s.static_ref(f)
            if r and r.kind == 'method': return s.callm(None, r, A)
            if r is None:
                if s.cls(f.o) is not None: s.ext('static %s()' % s.flat(f)); return ('Var()', 'Ext')
                o = s.ex(f.o); t = o[1]
                if t == 'Ext': return o
                if t == 'String':
                    ps, rt = STRM[f.n]; return ('%s->%s(%s)' % (s.recv(o[0]), f.n, ','.join(s.t.co(s.ex(a), p) for a, p in zip(A, ps))), rt or s.t.bycpp['Array'])
                if f.n == 'toString' : return ('tostr(%s)' % o[0], 'String')
                if t in NUMT: raise Err('method on number ' + f.n)
                if t == 'Function' and f.n in ('call', 'apply'): raise Err('fn.call')
                if isinstance(t, Vec) or isinstance(t, CI) and not t.interface and t.cpp != 'Dictionary':
                    m = (s.t.bycpp['Array'] if isinstance(t, Vec) else t).find(f.n)
                    if m is None: s.ext('%s.%s()' % (getattr(t, 'cpp', 'Vec'), f.n)); return ('Var()', 'Ext')
                    if m.kind == 'method':
                        r = s.callm(o[0], m, A)
                        if isinstance(t, Vec) and f.n in ('pop', 'shift') and t.e != '*': return s.un_var(r[0], t.e)
                        if isinstance(t, Vec) and f.n in ('splice', 'concat', 'slice'): return (r[0], t)
                        return r
                elif t == '*' or isinstance(t, CI):
                    if not (isinstance(t, CI) and t.cpp == 'Dictionary'):
                        s.t.dyn_call.add((f.n, len(A)))
                        return ('dcall_%s_%d(%s)' % (f.n, len(A), ','.join([s.t.co(o, s.t.OBJ)] + [s.t.co(s.ex(a), '*') for a in A])), '*')
        e = s.ex(f)
        if e[1] == 'Ext': return e
        return ('callfn(%s,{%s})' % (s.t.co(e, 'Function'), ','.join(s.t.co(s.ex(a), '*') for a in A)), '*')
    def callm(s, recv, m, A):
        a = s.args(m.params, A, m.owner.cpp + '.' + m.name)
        if m.static: return ('%s::%s(%s)' % (m.owner.cpp, mg(m.name), a), m.ret)
        return ('%s->%s(%s)' % (s.recv(recv), mg(m.name), a), m.ret)
    def math(s, f, A):
        a = [s.ex(x) for x in A]; na = [s.t.co(x, 'Number') for x in a]
        if f == 'random': return ('frand()', 'Number')
        if f in ('floor', 'ceil', 'round'):
            if a[0][1] in ('int', 'uint'): return a[0]
            return ('f%s(%s)' % (f, na[0]), 'Number')
        if f == 'abs':
            if a[0][1] in ('int', 'uint'): return ('iabs(%s)' % a[0][0], 'int')
            return ('fabsf(%s)' % na[0], 'Number')
        if f in ('min', 'max'):
            if a[0][1] == a[1][1] == 'int': return ('i%s(%s,%s)' % (f, a[0][0], a[1][0]), 'int')
            return ('f%s_(%s,%s)' % (f, na[0], na[1]), 'Number')
        if f in ('sin', 'cos', 'sqrt', 'pow', 'atan2', 'asin', 'acos', 'tan', 'atan', 'exp', 'log'): return ('m_%s(%s)' % (f, ','.join(na)), 'Number')
        raise Err('Math.' + f)
    def new(s, n):
        t = n.t
        if isinstance(t, tuple):
            v = s.t.ty(s.c, t); a = [s.t.co(s.ex(x), 'int') for x in n.args[:1]]
            return ('mkvec(%s,%s)' % (a[0] if a else '0', {'int': 'Var(0)', 'uint': 'Var(0)', 'Number': 'Var(0.0f)', 'Boolean': 'Var(false)'}.get(v.e if isinstance(v.e, str) else '', 'Var((Obj*)nullptr)')), v)
        if isinstance(t, N): raise Err('new expr')
        if t == 'String': return s.call(N('call', f=N('id', n='String'), args=n.args)) if n.args else (s.t.lit(''), 'String')
        if t == 'Object': return ('New<Dictionary>()', '*')
        if t == 'Array':
            if len(n.args) == 1 and s.ex(n.args[0])[1] in ('int', 'uint', 'Number'): return ('mkvec(%s,Var())' % s.t.co(s.ex(n.args[0]), 'int'), s.t.bycpp['Array'])
            return s.ex(N('array', items=n.args))
        c = s.t.ty(s.c, t)
        if c == 'Ext': return ('Var()', 'Ext')
        if c.embed:
            b = c
            while b.embed: b = b.sup
            if b.cpp == 'Sound': return ('newSound(CID_%s)' % c.cpp, c)
            return ('newMap(CID_%s)' % c.cpp, c)
        return ('New<%s>(%s)' % (c.cpp, s.args(c.ctor or [], n.args, c.cpp)), c)
    def assign(s, n, stmt):
        if n.op == '=':
            l = s.lv(n.l); want = l[2] if l[0] == 'raw' else l[2].type if l[0] == 'prop' else None
            return s.wrlv(l, s.ex(n.r, want), stmt)
        l = s.lv(n.l)
        if l[0] == 'Ext': return ('Var()', 'Ext')
        op = n.op[:-1]; r = s.ex(n.r)
        if l[0] == 'raw' and op in '+-*' and (l[2], r[1]) in (('int', 'int'), ('Number', 'Number'), ('Number', 'int')):
            s.record(l[3], r[1]); c = '%s%s=%s' % (l[1], op, strip(s.t.co(r, l[2]))); return (c if stmt else '(%s)' % c, l[2])
        v = s.binop(op, s.rdlv(l), r); return s.wrlv(l, v, stmt)
    def inc(s, n, stmt):
        l = s.lv(n.e); post = n.k == 'postinc'; d = '1' if n.op == '++' else '-1'
        if l[0] == 'Ext': return ('Var()', 'Ext')
        if l[0] == 'raw':
            if l[2] in ('int', 'uint', 'Number'):
                s.record(l[3], l[2]); return ('%s%s' % (l[1], n.op) if post and not stmt else '%s%s' % (n.op, l[1]), l[2])
            if l[2] == '*': s.record(l[3], 'int'); return ('v%sinc(%s,%s)' % ('post' if post else 'pre', l[1], d), '*')
        if l[0] == 'idx':
            r = s.un_var('v%sinc(%s,%s)' % ('post' if post else 'pre', s.refidx(l[1], l[2]), d), s.elem(l[1][1]) if not stmt else '*'); return r
        cur = s.rdlv(l)
        if stmt or not post: return s.wrlv(l, s.binop('+', (s.t.co(cur, 'Number') if cur[1] == '*' else cur[0], 'Number' if cur[1] == '*' else cur[1]), (d, 'int')), stmt)
        w = s.wrlv(l, s.binop('+', ('o_', cur[1]), (d, 'int')), True); return ('({auto o_=%s;%s;o_;})' % (cur[0], w[0]), cur[1])
    def bin(s, n):
        op = n.op
        if op in ('&&', '||'):
            a, b = s.ex(n.a), s.ex(n.b)
            if op == '&&' and (a[1] == 'Ext'): return ('false', 'Boolean')
            return ('(%s%s%s)' % (s.t.tb(a), op, s.t.tb(b)), 'Boolean')
        if op in ('is', 'as'):
            a = s.ex(n.a)
            if n.b.k == 'vectype': t = s.t.ty(s.c, n.b.t)
            else: t = s.t.ty(s.c, s.flat(n.b))
            if a[1] == 'Ext' or t == 'Ext': return ('false', 'Boolean') if op == 'is' else ('Var()', 'Ext')
            if t in NUMT or t == 'String':
                if op == 'as': return (s.t.co(a, t), t)
                return ('vis_%s(%s)' % (t, s.t.co(a, '*')), 'Boolean')
            if op == 'is': return ('isa(%s,CID_%s,CIDE_%s)' % (s.t.co(a, s.t.OBJ), t.cpp, t.cpp), 'Boolean')
            return ('as_<%s>(%s)' % (s.t.ct(t)[:-1], s.t.co(a, s.t.OBJ)), t)
        if op == 'in': raise Err('in')
        a, b = s.ex(n.a), s.ex(n.b)
        if op in CMP: return (s.cmp(op, a, b), 'Boolean')
        return s.binop(op, a, b)
    def eq(s, a, b): return s.cmp('==', a, b)
    def cmp(s, op, a, b):
        op = op[:2] if op in ('===', '!==') else op; ta, tb = a[1], b[1]
        if ta == 'Ext' or tb == 'Ext':
            o = b if ta == 'Ext' else a
            if o[1] in ('null', 'Ext'): return 'true' if op == '==' else 'false'
            a, b = (s.t.dflt(o[1]) if o[1] != 'Number' else '0.0f', o[1]), o; ta, tb = a[1], b[1]
        if ta in NUMT and tb in NUMT:
            if ta == tb or 'Number' not in (ta, tb): return '(%s%s%s)' % (a[0], op, s.t.co(b, 'int') if ta == 'int' and tb == 'uint' else b[0]) if not (ta == 'uint' and tb == 'int') else '(int(%s)%s%s)' % (a[0], op, b[0])
            return '(%s%s%s)' % (s.t.co(a, 'Number'), op, s.t.co(b, 'Number'))
        if op in ('==', '!='):
            neg = '!' if op == '!=' else ''
            if ta == 'null': a, b = b, a; ta, tb = tb, ta
            if tb == 'null':
                if ta == '*': return '%s%s.isnull()' % (neg, s.t.pr(a[0]))
                if ta in NUMT: return 'false' if op == '==' else 'true'
                return '(%s%snullptr)' % (a[0], op)
            if ta == tb == 'String': return '%sseq(%s,%s)' % (neg, a[0], b[0])
            if s.t.isobj(ta) and s.t.isobj(tb) and ta != 'String' and tb != 'String': return '((Obj*)(%s)%s(Obj*)(%s))' % (a[0], op, b[0])
            if ta == '*' and tb in ('int', 'Number') : return '%sveq_n(%s,%s)' % (neg, a[0], s.t.co(b, 'Number'))
            if tb == '*' and ta in ('int', 'Number') : return '%sveq_n(%s,%s)' % (neg, b[0], s.t.co(a, 'Number'))
            return '%sveq(%s,%s)' % (neg, s.t.co(a, '*'), s.t.co(b, '*'))
        return '(%s%s%s)' % (s.t.co(a, 'Number'), op, s.t.co(b, 'Number'))
    def binop(s, op, a, b):
        ta, tb = a[1], b[1]
        if ta == 'Ext': a = ('0', 'int') if tb != 'String' else (s.t.lit(''), 'String'); ta = a[1]
        if tb == 'Ext': b = ('0', 'int') if ta != 'String' else (s.t.lit(''), 'String'); tb = b[1]
        if op == '+':
            if ta == 'String' or tb == 'String': return ('cat(%s,%s)' % (s.tos(a), s.tos(b)), 'String')
            if ta not in NUMT or tb not in NUMT: return ('vadd(%s,%s)' % (s.t.co(a, '*'), s.t.co(b, '*')), '*')
        if op in '+-*%' and op != '':
            if ta in ('int', 'uint', 'Boolean') and tb in ('int', 'uint', 'Boolean'):
                x, y = s.t.co(a, 'int') if ta != 'int' else a[0], s.t.co(b, 'int') if tb != 'int' else b[0]
                return ('imod(%s,%s)' % (x, y), 'int') if op == '%' else ('(%s%s%s)' % (x, op, paren(y) if y.startswith('-') else y), 'int')
            x, y = s.t.co(a, 'Number'), s.t.co(b, 'Number')
            return ('fmodf(%s,%s)' % (x, y), 'Number') if op == '%' else ('(%s%s%s)' % (x, op, paren(y) if y.startswith('-') else y), 'Number')
        if op == '/':
            v = b[0]
            if re.fullmatch(r'\d+(\.\d*f)?', v):
                f = float(v.rstrip('f'))
                if f and (int(f) & (int(f) - 1)) == 0 and f == int(f): return ('(%s*%s)' % (s.t.co(a, 'Number'), flt(1.0 / f)), 'Number')
            return ('(%s/%s)' % (s.t.co(a, 'Number'), s.t.co(b, 'Number')), 'Number')
        if op in ('&', '|', '^', '<<', '>>'): return ('(%s%s%s)' % (s.t.co(a, 'int'), op, s.t.co(b, 'int')), 'int')
        if op == '>>>': return ('(%s>>%s)' % (s.t.co(a, 'uint'), s.t.co(b, 'int')), 'uint')
        raise Err('binop ' + op)
    def tos(s, e): return e[0] if e[1] == 'String' else s.t.lit('null') if e[1] == 'null' else 'tostr(%s)' % e[0]

def mentions(n, names):
    if isinstance(n, N): return n.k == 'dot' and n.n in names and n.o.k == 'id' and n.o.n == 'this' or any(mentions(v, names) for v in n.__dict__.values())
    return isinstance(n, (list, tuple)) and any(mentions(x, names) for x in n)
def num(v):
    if v[:2] in ('0x', '0X'): return int(v, 16)
    if re.fullmatch(r'\d+', v): return int(v)
    f = float(v); return int(f) if f == int(f) and abs(f) < 2**31 and '.' not in v and 'e' in v.lower() else f
def flt(f):
    r = '%.9g' % f
    if 'e' not in r and '.' not in r: r += '.0'
    return r + 'f'
def paren(c): return c if re.fullmatch(r'[\w.]+', c) or c.startswith('(') and balanced(c[1:-1]) and c.endswith(')') else '(%s)' % c
def strip(c): return c[1:-1] if c.startswith('(') and c.endswith(')') and balanced(c[1:-1]) and not c.startswith('({') else c
def pure(c): return re.fullmatch(r'[\w.\->:()]*', c) is not None and '->' not in c and '(' not in c
