"""ActionScript 3 lexer + parser (enough for the decompiler's output)."""
import re
TOK = re.compile(r'''
 (?P<ws>\s+|//[^\n]*|/\*.*?\*/)
|(?P<num>0[xX][0-9a-fA-F]+|(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)
|(?P<str>"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')
|(?P<id>[A-Za-z_$][\w$]*)
|(?P<op>>>>=|===|!==|>>>|<<=|>>=|&&=|\|\|=|\.\.\.|\.<|::|&&|\|\||==|!=|<=|>=|\+\+|--|\+=|-=|\*=|/=|%=|&=|\|=|\^=|<<|>>|[{}()\[\];,.?:=<>+\-*/%&|^!~@])
''', re.X | re.S)

class Tok:
    __slots__ = ('k', 'v', 'line')
    def __init__(s, k, v, line): s.k, s.v, s.line = k, v, line

def unescape(s):
    s = s[1:-1]; out = []; i = 0
    m = {'n': '\n', 't': '\t', 'r': '\r', 'b': '\b', 'f': '\f'}
    while i < len(s):
        c = s[i]
        if c == '\\':
            i += 1; c = s[i]
            if c == 'u': out.append(chr(int(s[i+1:i+5], 16))); i += 4
            elif c == 'x': out.append(chr(int(s[i+1:i+3], 16))); i += 2
            else: out.append(m.get(c, c))
        else: out.append(c)
        i += 1
    return ''.join(out)

def lex(src, fn):
    pos = 0; line = 1; out = []
    if src.startswith('\ufeff'): src = src[1:]
    while pos < len(src):
        m = TOK.match(src, pos)
        if not m: raise SyntaxError('%s:%d lex %r' % (fn, line, src[pos:pos+30]))
        k = m.lastgroup; v = m.group()
        if k != 'ws':
            out.append(Tok(k, unescape(v) if k == 'str' else v, line))
        line += v.count('\n'); pos = m.end()
    out.append(Tok('eof', '', line))
    return out

class N:
    """AST node"""
    def __init__(s, k, **kw): s.k = k; s.__dict__.update(kw)
    def __repr__(s): return 'N(%s)' % ', '.join('%s=%r' % i for i in s.__dict__.items())

ASSIGN = {'=', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '<<=', '>>=', '>>>=', '&&=', '||='}
BIN = [['||'], ['&&'], ['|'], ['^'], ['&'], ['==', '!=', '===', '!=='], ['<', '>', '<=', '>=', 'is', 'as', 'in', 'instanceof'],
       ['<<', '>>', '>>>'], ['+', '-'], ['*', '/', '%']]
PREC = {op: i for i, l in enumerate(BIN) for op in l}
MODS = {'public', 'private', 'protected', 'internal', 'static', 'override', 'final', 'dynamic', 'native', 'virtual'}

class Parser:
    def __init__(s, src, fn): s.t = lex(src, fn); s.p = 0; s.fn = fn; s.noin = False
    @property
    def cur(s): return s.t[s.p]
    def err(s, m): raise SyntaxError('%s:%d %s near %r' % (s.fn, s.cur.line, m, [x.v for x in s.t[s.p:s.p+6]]))
    def at(s, v): c = s.t[s.p]; return c.v == v and c.k != 'str'
    def acc(s, v):
        if s.at(v): s.p += 1; return True
        return False
    def exp(s, v):
        if not s.acc(v): s.err('expected ' + v)
    def ident(s):
        c = s.cur
        if c.k != 'id': s.err('ident')
        s.p += 1; return c.v

    def file(s):
        classes = []; s.exp('package'); pkg = ''
        if not s.at('{'): pkg = s.dotted()
        s.exp('{'); imports = []
        s.decls(classes, imports, pkg, '}')
        s.exp('}')
        s.decls(classes, imports, pkg, '')      # helper classes after the package
        for c in classes: c.pkg = pkg; c.imports = imports; c.fn = s.fn
        return classes
    def dotted(s):
        n = s.ident()
        while s.at('.'):
            s.p += 1
            if s.acc('*'): return n + '.*'
            n += '.' + s.ident()
        return n
    def decls(s, classes, imports, pkg, end):
        while not s.at(end) and s.cur.k != 'eof':
            if s.acc(';'): continue
            if s.acc('import'): imports.append(s.dotted()); s.acc(';'); continue
            if s.acc('use'):
                while not s.acc(';'): s.p += 1
                continue
            meta = s.metas(); mods = s.mods()
            if s.acc('class'): classes.append(s.klass(meta, mods))
            elif s.acc('interface'): c = s.klass(meta, mods); c.interface = True; classes.append(c)
            else: s.err('decl')
    def metas(s):
        out = []
        while s.at('['):
            s.p += 1; n = s.ident(); args = {}
            if s.acc('('):
                while not s.acc(')'):
                    if s.cur.k == 'id' and s.t[s.p+1].v == '=':
                        k = s.ident(); s.p += 1; args[k] = s.cur.v; s.p += 1
                    else: s.p += 1
                    s.acc(',')
            s.exp(']'); out.append((n, args))
        return out
    def mods(s):
        m = set()
        while s.cur.k == 'id' and s.cur.v in MODS: m.add(s.ident())
        return m
    def klass(s, meta, mods):
        c = N('class', name=s.ident(), meta=meta, mods=mods, ext=None, impl=[], fields=[], methods=[], interface=False, statics=[])
        if s.acc('extends'): c.ext = s.dotted()
        if s.acc('implements'):
            c.impl.append(s.dotted())
            while s.acc(','): c.impl.append(s.dotted())
        s.exp('{')
        while not s.acc('}'):
            if s.acc(';'): continue
            meta = s.metas(); mods = s.mods()
            if s.at('var') or s.at('const'):
                const = s.ident() == 'const'
                while True:
                    n = s.ident(); ty = s.type() if s.acc(':') else '*'
                    init = s.assign() if s.acc('=') else None
                    c.fields.append(N('field', name=n, type=ty, init=init, static='static' in mods, const=const))
                    if not s.acc(','): break
                s.acc(';')
            elif s.acc('function'):
                kind = 'method'
                if (s.at('get') or s.at('set')) and s.t[s.p+1].k == 'id': kind = s.ident()
                n = s.ident(); f = s.func(); f.name = n; f.kind = kind; f.mods = mods
                f.static = 'static' in mods; c.methods.append(f)
            elif s.at('{'): c.statics.append(s.stmt())
            else: s.err('member')
        return c
    def type(s):
        if s.acc('*'): return '*'
        n = s.dotted()
        if n == 'Vector' and s.acc('.<'):
            t = s.type()
            if s.at('>'): s.p += 1
            elif s.at('>>'): s.t[s.p] = Tok('op', '>', s.cur.line)
            else: s.err('vector >')
            return ('vec', t)
        return n
    def func(s):
        s.exp('('); ps = []
        while not s.acc(')'):
            rest = s.acc('...'); n = s.ident(); ty = s.type() if s.acc(':') else '*'
            d = s.assign() if s.acc('=') else None
            ps.append(N('param', name=n, type=ty, default=d, rest=rest)); s.acc(',')
        ret = s.type() if s.acc(':') else '*'
        body = None
        if s.at('{'): body = s.block()
        else: s.acc(';')
        return N('func', params=ps, ret=ret, body=body, name=None, kind='method', mods=set(), static=False)
    def block(s):
        s.exp('{'); out = []
        while not s.acc('}'): out.append(s.stmt())
        return N('block', body=out)
    def vardecl(s):
        out = []
        while True:
            n = s.ident(); ty = s.type() if s.acc(':') else '*'
            init = s.assign() if s.acc('=') else None
            out.append((n, ty, init))
            if not s.acc(','): break
        return N('var', decls=out)
    def stmt(s):
        c = s.cur; line = c.line; r = s.stmt_(); r.line = line; return r
    def stmt_(s):
        c = s.cur
        if s.at('{'): return s.block()
        if s.acc(';'): return N('block', body=[])
        if c.k == 'id':
            v = c.v
            if v in ('var', 'const'): s.p += 1; r = s.vardecl(); s.acc(';'); return r
            if v == 'if':
                s.p += 1; s.exp('('); cond = s.expr(); s.exp(')'); a = s.stmt(); b = None
                if s.acc('else'): b = s.stmt()
                return N('if', cond=cond, a=a, b=b)
            if v == 'while': s.p += 1; s.exp('('); cond = s.expr(); s.exp(')'); return N('while', cond=cond, body=s.stmt())
            if v == 'do':
                s.p += 1; b = s.stmt(); s.exp('while'); s.exp('('); cond = s.expr(); s.exp(')'); s.acc(';'); return N('do', cond=cond, body=b)
            if v == 'for':
                s.p += 1
                if s.acc('each') or True:
                    each = s.t[s.p-1].v == 'each'
                s.exp('('); init = None
                if not s.at(';'):
                    s.noin = True
                    if s.at('var'): s.p += 1; init = s.vardecl()
                    else: init = N('expr', e=s.expr())
                    s.noin = False
                    if s.acc('in'):
                        o = s.expr(); s.exp(')'); return N('forin', each=each, init=init, obj=o, body=s.stmt())
                s.exp(';'); cond = None if s.at(';') else s.expr(); s.exp(';'); upd = None if s.at(')') else s.expr(); s.exp(')')
                return N('for', init=init, cond=cond, upd=upd, body=s.stmt())
            if v == 'return': s.p += 1; e = None if (s.at(';') or s.at('}')) else s.expr(); s.acc(';'); return N('return', e=e)
            if v in ('break', 'continue'):
                s.p += 1; lab = s.ident() if s.cur.k == 'id' and s.cur.line == c.line else None; s.acc(';'); return N(v, label=lab)
            if v == 'throw': s.p += 1; e = s.expr(); s.acc(';'); return N('throw', e=e)
            if v == 'switch':
                s.p += 1; s.exp('('); e = s.expr(); s.exp(')'); s.exp('{'); cases = []
                while not s.acc('}'):
                    if s.acc('default'): cv = None
                    else: s.exp('case'); cv = s.expr()
                    s.exp(':'); body = []
                    while not (s.at('case') or s.at('default') or s.at('}')): body.append(s.stmt())
                    cases.append((cv, body))
                return N('switch', e=e, cases=cases)
            if v == 'try':
                s.p += 1; b = s.block(); cs = []; fin = None
                while s.acc('catch'):
                    s.exp('('); n = s.ident(); ty = s.type() if s.acc(':') else '*'; s.exp(')'); cs.append((n, ty, s.block()))
                if s.acc('finally'): fin = s.block()
                return N('try', body=b, catches=cs, fin=fin)
            if s.t[s.p+1].v == ':' and s.t[s.p+1].k == 'op' and v not in ('default',):
                s.p += 2; return N('label', name=v, body=s.stmt())
        e = s.expr(); s.acc(';'); return N('expr', e=e)
    def expr(s):
        e = s.assign()
        while s.at(','): s.p += 1; e = N('comma', a=e, b=s.assign())
        return e
    def assign(s):
        l = s.cond()
        if s.cur.k == 'op' and s.cur.v in ASSIGN:
            op = s.cur.v; s.p += 1; return N('assign', op=op, l=l, r=s.assign())
        return l
    def cond(s):
        c = s.binary(0)
        if s.acc('?'):
            sv, s.noin = s.noin, False
            a = s.assign(); s.exp(':'); s.noin = sv; b = s.assign(); return N('cond', c=c, a=a, b=b)
        return c
    def binary(s, lvl):
        if lvl == len(BIN): return s.unary()
        l = s.binary(lvl + 1)
        while True:
            c = s.cur
            if c.k in ('op', 'id') and PREC.get(c.v) == lvl and not (c.v == 'in' and s.noin):
                s.p += 1; l = N('bin', op=c.v, a=l, b=s.binary(lvl + 1))
            else: return l
    def unary(s):
        c = s.cur
        if c.k == 'op' and c.v in ('-', '+', '!', '~'): s.p += 1; return N('un', op=c.v, e=s.unary())
        if c.k == 'op' and c.v in ('++', '--'): s.p += 1; return N('preinc', op=c.v, e=s.unary())
        if c.k == 'id' and c.v in ('typeof', 'delete', 'void'): s.p += 1; return N('un', op=c.v, e=s.unary())
        e = s.postfix(s.primary())
        if s.cur.k == 'op' and s.cur.v in ('++', '--'): op = s.cur.v; s.p += 1; return N('postinc', op=op, e=e)
        return e
    def args(s):
        out = []; sv, s.noin = s.noin, False
        while not s.acc(')'): out.append(s.assign()); s.acc(',')
        s.noin = sv; return out
    def postfix(s, e, call=True):
        while True:
            if s.acc('.'):
                e = N('dot', o=e, n=s.ident())
            elif s.at('['): s.p += 1; i = s.expr(); s.exp(']'); e = N('idx', o=e, i=i)
            elif call and s.at('('): s.p += 1; e = N('call', f=e, args=s.args())
            else: return e
    def primary(s):
        c = s.cur; s.p += 1
        if c.k == 'num': return N('num', v=c.v)
        if c.k == 'str': return N('str', v=c.v)
        if c.k == 'id':
            v = c.v
            if v == 'new':
                if s.acc('<'):
                    t = s.type(); s.exp('>'); s.exp('['); items = []
                    while not s.acc(']'): items.append(s.assign()); s.acc(',')
                    return N('array', items=items)
                t = s.type_or_expr(); a = s.args() if s.acc('(') else []
                return N('new', t=t, args=a)
            if v == 'function':
                if s.cur.k == 'id': s.p += 1
                return N('lambda', f=s.func())
            if v == 'Vector' and s.at('.<'):
                s.p -= 1; return N('vectype', t=s.type())
            return N('id', n=v)
        if c.v == '(':
            sv, s.noin = s.noin, False
            e = s.expr(); s.exp(')'); s.noin = sv; return e
        if c.v == '[':
            items = []
            while not s.acc(']'): items.append(s.assign()); s.acc(',')
            return N('array', items=items)
        if c.v == '{':
            items = []
            while not s.acc('}'):
                k = s.cur.v; s.p += 1; s.exp(':'); items.append((k, s.assign())); s.acc(',')
            return N('object', items=items)
        s.p -= 1; s.err('primary')
    def type_or_expr(s):
        if s.at('('): s.p += 1; e = s.expr(); s.exp(')'); return e
        return s.type()
