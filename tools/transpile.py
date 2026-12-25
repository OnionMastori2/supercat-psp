#!/usr/bin/env python3
"""usage: transpile.py <decompiled scripts dir> <output dir>"""
import sys, os, json
from as2cpp import *
from emit import Fn, strip
from as3parse import N

def has_this_call(n):
    if isinstance(n, N):
        if n.k == 'call' and n.f.k == 'dot' and n.f.o.k == 'id' and n.f.o.n == 'this': return True
        return any(has_this_call(v) for v in n.__dict__.values())
    if isinstance(n, (list, tuple)): return any(has_this_call(x) for x in n)
    return False
def has_super(n):
    if isinstance(n, N):
        if n.k == 'call' and n.f.k == 'id' and n.f.n == 'super': return True
        return any(has_super(v) for v in n.__dict__.values())
    if isinstance(n, (list, tuple)): return any(has_super(x) for x in n)
    return False

class Gen(T):
    def fct(s, t):
        c = s.ct(t); return 'P<%s>' % c[:-1] if c[-1] == '*' else c        # object fields carry the GC write barrier
    def sig(s, ps, defaults, c):
        out = []
        for p in ps:
            d = ''
            if defaults and p.has:
                f = Fn(s, c, None, True); e = p.default
                d = '=' + s.co(f.ex(e, p.type), p.type)
            out.append('%s %s%s' % (s.ct(p.type), mg(p.name), d))
        return ','.join(out)
    def emit_fn(s, c, f, isctor=False):
        e = Fn(s, c, f, f.static); e.isctor = isctor; e.late = []; e.latenames = set()
        if isctor:
            for m in c.mem.values():
                if m.kind == 'field' and not m.static:
                    ty = e.ftype(m); i = m.node.init
                    if i is not None and not (i.k == 'id' and i.n == 'undefined'):
                        ff = Fn(s, c, None, False); v = ff.ex(i, ty); e.record((c.full, m.name), v[1])
                        if ty == 'Ext': continue
                        l = 'this->%s=%s;' % (mg(m.name), s.co(v, ty))
                        if has_this_call(i): e.late.append(l); e.latenames.add(m.name)
                        else: e.w(l)
                    elif ty == 'Number': e.w('this->%s=NAN;' % mg(m.name))
        if f.body: e.body()
        if isctor and not has_super(f.body) and c.sup: e.out.insert(0, '  %s::ctor();' % c.sup.cpp)
        if not isctor and s.ct(f.rt) != 'void': e.w('return %s;' % s.dflt(f.rt) if f.rt != 'Number' else 'return NAN;')
        return e.out
    def cpp_classes(s):
        """emit everything once; returns {class: text}"""
        out = {}
        for c in s.user:
            if c.embed or c.interface: continue
            o = []; f = c.ctornode or N('func', params=[], ps=[], rt='void', body=N('block', body=[]), name=c.name, kind='method', static=False)
            o.append('void %s::ctor(%s){' % (c.cpp, s.sig(f.ps, False, c))); o += s.emit_fn(c, f, True); o.append('}')
            for m in c.node.methods:
                if m is c.ctornode: continue
                n = mg(m.name) if m.kind == 'method' else m.kind + '_' + m.name
                o.append('%s %s::%s(%s){' % (s.ct(m.rt), c.cpp, n, s.sig(m.ps, False, c))); o += s.emit_fn(c, m); o.append('}')
            ini = []; e = Fn(s, c, None, True)
            for m in c.mem.values():
                if m.kind == 'field' and m.static:
                    ty = e.ftype(m)
                    if ty == 'Ext': continue
                    o.append('%s %s::%s%s;' % (s.fct(ty), c.cpp, mg(m.name), '{}' if s.ct(ty)[-1] == '*' else '=' + s.dflt(ty)))
                    if m.node.init is not None:
                        v = e.ex(m.node.init, ty); e.record((c.full, m.name), v[1])
                        if not (m.node.init.k == 'id' and m.node.init.n == 'undefined'): ini.append('  %s=%s;' % (mg(m.name), s.co(v, ty)))
            o.append('void %s::cinit(){' % c.cpp); o += ini; o.append('}')
            o.append('void %s::gc__(){' % c.cpp)
            if c.sup: o.append('  %s::gc__();' % c.sup.cpp)
            for m in c.mem.values():
                if m.kind == 'field' and not m.static:
                    ty = e.ftype(m)
                    if ty != 'Ext' and (s.isobj(ty) or ty == '*'): o.append('  gcm(%s);' % mg(m.name))
            o.append('}')
            out[c] = '\n'.join(o)
        return out
    def decl(s, c):
        e = Fn(s, c, None, True); o = ['struct %s : %s {' % (c.cpp, c.sup.cpp if c.sup else 'Obj'), ' CLS(%s)' % c.cpp]
        for m in c.mem.values():
            if m.kind == 'field':
                ty = e.ftype(m)
                if ty == 'Ext': continue
                o.append(' %s%s %s;' % ('static ' if m.static else '', s.fct(ty), mg(m.name)))
        o.append(' void ctor(%s);' % s.sig(c.ctor or [], True, c))
        for m in c.node.methods:
            if m is c.ctornode: continue
            me = c.mem[m.name]; v = 'static ' if m.static else 'virtual ' if me.virt or getattr(me, 'over', False) else ''
            n = mg(m.name) if m.kind == 'method' else m.kind + '_' + m.name
            o.append(' %s%s %s(%s);' % (v, s.ct(m.rt), n, s.sig(m.ps, True, c)))
        o.append(' static void cinit(); void gc__() override;\n};'); return '\n'.join(o)
    def declarers(s, name):
        r = []
        for c in s.classes.values():
            if c.embed or c.interface: continue
            m = c.mem.get(name)
            if m and not m.static and not (c.sup and c.sup.find(name, False)): r.append((c, m))
        return sorted(r, key=lambda x: s.cid[x[0]])
    def dyn(s):
        h, o = [], []; e = Fn(s, s.user[0], None, True)
        rng = lambda c: 'case CID_%s ... CIDE_%s:' % (c.cpp, c.cpp)
        for n in sorted(s.dyn_get):
            h.append('Var dget_%s(Obj* o);' % n); o.append('Var dget_%s(Obj* o){ if(!o) npe(); switch(o->cid__){' % n)
            if n == 'length': o.append(' case CID_Str: return Var(((Str*)o)->len);')
            o.append(' case CID_Dictionary: return ((Dictionary*)o)->get(Var(%s));' % s.lit(n))
            for c, m in s.declarers(n):
                if m.kind == 'field': ty = e.ftype(m); x = '((%s*)o)->%s' % (c.cpp, mg(n))
                elif m.kind == 'prop': ty = m.type; x = '((%s*)o)->get_%s()' % (c.cpp, n)
                else: continue
                if ty != 'Ext': o.append(' %s return %s;' % (rng(c), s.co((x, ty), '*')))
            o.append(' } return dbad(o,"%s"); }' % n)
        for n in sorted(s.dyn_set):
            h.append('Var dset_%s(Obj* o,Var v);' % n); o.append('Var dset_%s(Obj* o,Var v){ if(!o) npe(); switch(o->cid__){' % n)
            o.append(' case CID_Dictionary: ((Dictionary*)o)->put(Var(%s),v); return v;' % s.lit(n))
            for c, m in s.declarers(n):
                if m.kind == 'field': ty = e.ftype(m); x = '((%s*)o)->%s=%%s' % (c.cpp, mg(n))
                elif m.kind == 'prop' and m.set: ty = m.type; x = '((%s*)o)->set_%s(%%s)' % (c.cpp, n)
                else: continue
                if ty != 'Ext': o.append(' %s %s; return v;' % (rng(c), x % s.co(('v', '*'), ty)))
            o.append(' } return dbad(o,"%s="); }' % n)
        for n, k in sorted(s.dyn_call):
            a = ''.join(',Var a%d' % i for i in range(k)); h.append('Var dcall_%s_%d(Obj* o%s);' % (n, k, a))
            o.append('Var dcall_%s_%d(Obj* o%s){ if(!o) npe(); switch(o->cid__){' % (n, k, a))
            for c, m in s.declarers(n):
                if m.kind != 'method': continue
                if not (sum(not p.has for p in m.params) <= k <= len(m.params)): continue
                x = '((%s*)o)->%s(%s)' % (c.cpp, mg(n), ','.join(s.co(('a%d' % i, '*'), m.params[i].type) for i in range(k)))
                o.append(' %s %s' % (rng(c), x + '; return Var();' if m.ret in ('void', 'Ext') else 'return %s;' % s.co((x, m.ret), '*')))
            o.append(' } return dbad(o,"%s()"); }' % n)
        for (c, n), m in s.tramps.items():
            h.append('Var tr_%s_%s(Obj* o,int n,Var* a);' % (c.cpp, n)); args = []
            for i, p in enumerate(m.params):
                d = s.co(Fn(s, c, None, True).ex(p.default, p.type), p.type) if p.has else s.dflt(p.type)
                args.append('n>%d?%s:%s' % (i, s.co(('a[%d]' % i, '*'), p.type), d))
            x = '%s%s(%s)' % ('%s::' % c.cpp if m.static else '((%s*)o)->' % c.cpp, mg(n), ','.join(args))
            o.append('Var tr_%s_%s(Obj* o,int n,Var* a){ %s }' % (c.cpp, n, x + '; return Var();' if m.ret in ('void', 'Ext') else 'return %s;' % s.co((x, m.ret), '*')))
        return h, o
    def gather(s, S):
        """type of an untyped variable from everything assigned to it"""
        S = set(S)
        if not S or '*' in S or 'Ext' in S and len(S) > 1: return '*'
        if S == {'Ext'}: return 'Ext'
        if S <= {'int', 'uint'}: return 'int'
        if S <= {'int', 'uint', 'Number'}: return 'Number'
        return next(iter(S)) if len(S) == 1 and S != {'void'} else '*'
    def run(s):
        for it in range(8):
            s.rec = {}; s.starvars = set(); s.dyn_get, s.dyn_set, s.dyn_call = set(), set(), set(); s.tramps = {}; s.warn = {k: v for k, v in s.warn.items() if not k.startswith('ext')}; s.warn = defaultdict(int, s.warn)
            s.lits = {}; s.litl = []
            txt = s.cpp_classes()
            new = {k: s.gather(s.rec.get(k, ())) for k in s.starvars}
            for k in list(new):               # written through an untyped reference: stay dynamic
                if len(k) == 2 and k[1] in s.dyn_set: new[k] = '*'
            print('pass', it, 'untyped vars:', len(new), 'still dynamic:', sum(v == '*' for v in new.values())); done = new == s.inf; s.inf = new
            if done: break
        O = s.out; os.makedirs(O, exist_ok=True); order = []; seen = set()
        def top(c):
            if c in seen or c is None: return
            seen.add(c); top(c.sup)
            if c.node and not c.embed and not c.interface: order.append(c)
        for c in s.user: top(c)
        decls = [s.decl(c) for c in order]; h, dy = s.dyn()
        def wr(n, t):
            p = os.path.join(O, n)
            if os.path.exists(p) and open(p).read() == t: return
            open(p, 'w').write(t)
        wr('cids.h', '#pragma once\nenum {\n' + ''.join(' CID_%s=%d, CIDE_%s=%d,\n' % (c.cpp, lo, c.cpp, hi) for c, (lo, hi) in s.cid.items()) + ' CID_COUNT=%d };\n' % s.ncid)
        wr('gen.h', '#pragma once\n#include "rt.h"\n' + ''.join('struct %s;\n' % c.cpp for c in order) + '\n'.join(decls) + '\n' + '\n'.join(h) + '\n')
        parts = []; cur = ''
        for c in order:
            cur += txt[c] + '\n'
            if len(cur) > 260000: parts.append(cur); cur = ''
        parts.append(cur)
        for i, p in enumerate(parts): wr('gen%02d.cpp' % i, '#include "gen.h"\n' + p)
        L = ['#include "gen.h"']; L += dy
        L.append('const char16_t* const lit_text[]={%s};' % ',\n'.join('u' + json.dumps(v) for v in s.litl)); L.append('const int lit_count=%d; Str LIT[%d];' % (len(s.litl), len(s.litl)))
        e = Fn(s, s.user[0], None, True); roots = []
        for c in order:
            for m in c.mem.values():
                if m.kind == 'field' and m.static:
                    ty = e.ftype(m)
                    if ty != 'Ext' and (s.isobj(ty) or ty == '*'): roots.append('gcm(%s::%s);' % (c.cpp, mg(m.name)))
        L.append('void gen_roots(){%s}' % '\n '.join(roots)); L.append('void gen_init(){%s}' % '\n '.join('%s::cinit();' % c.cpp for c in order))
        L.append('const char* const class_names[]={%s};' % ','.join('"%s"' % n for n in s.names()))
        wr('gen_tables.cpp', '\n'.join(L) + '\n')
        emb = {c.cpp: dict(cid=lo, sym=c.embed, base=[b for b in self_bases(c)]) for c, (lo, hi) in s.cid.items() if c.embed}
        json.dump(dict(embed=emb, ncid=s.ncid), open(os.path.join(O, 'embed.json'), 'w'))
        for k, v in sorted(s.warn.items(), key=lambda x: -x[1]): print('%5d %s' % (v, k))
        print(len(order), 'classes', len(parts), 'files', len(s.litl), 'strings; dynamic get/set/call:', len(s.dyn_get), len(s.dyn_set), len(s.dyn_call))
    def names(s):
        r = ['?'] * s.ncid
        for c, (lo, hi) in s.cid.items(): r[lo] = c.cpp
        return r
def self_bases(c):
    while c.sup: c = c.sup; yield c.cpp
if __name__ == '__main__':
    sys.setrecursionlimit(100000); import threading; threading.stack_size(512 * 1024 * 1024)
    ok = []
    def go():
        try: Gen(sys.argv[1], sys.argv[2]).run(); ok.append(1)
        except Err as e: print('ERROR', e)
    th = threading.Thread(target=go); th.start(); th.join(); sys.exit(0 if ok else 1)
