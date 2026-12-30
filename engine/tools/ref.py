#!/usr/bin/env python3
"""ref.py all.c Class[::method] ...   print decompiled functions with the noise taken out
   ref.py -s all.c                    code size per class"""
import re, sys, collections

def load(p):
    t = open(p, encoding='utf-8', errors='replace').read()
    out = []
    for part in re.split(r'(?m)^(?=// ==== )', t):
        m = re.match(r'// ==== (\S+)\s+(\S+)\s+size=(\d+)', part)
        if m and not (sys.argv[1] != '-s' and SKIP.search(m.group(2))): out.append((m.group(1), m.group(2), int(m.group(3)), part))
    return out

SKIP0 = 0
DECL = re.compile(r'^\s+(?:const |struct |unsigned |undefined\d* |[A-Za-z_]\w*(?:::\w+)? )[\w ]*\**\s*\(?\**\w+\)?(?:\s*\[\d+\])*(?:\([^)]*\))?;$')
NOISE = re.compile(r'savedExceptionList|exceptionHandler|unwindState|ExceptionList|^\s*/\* WARNING|Recovered name|^\s*local_8(?:\._\d_\d_)? = |^\s*$|local_8 = \(uint\)local_8\._1_3_')

SKIP = re.compile(r'staticInit|staticDtor|[rR]egisterClass|[dD]eletingDestructor|::List(Iterator)?::|atexit|::getLoad|::setLoad|::createCopy|::clone$')

def shrink(s):
    s = re.sub(r'\((?:\w+::)?\w+ \*\)0x0', '0', s)
    s = re.sub(r'\n(\s*)(\w+) = operator_new\(\w+\);\n\s*if \(\2 == 0\) \{\n\s*(\w+) = 0;\n\s*\}\n\s*else \{\n\s*(\3 = [^;]*;)\n\s*\}', r'\n\1\4', s)
    s = re.sub(r'\(\*\(?([\w.\->\[\]]+?)->vtable(?:\[\d\])?[.\->]+(\w+)\)\(\1,?', r'\1->\2(', s)
    s = re.sub(r'\(\*\(?([\w.\->\[\]]+?)->vtable->(\w+)\)\s*\(', r'\1->\2(', s)
    s = re.sub(r'RLedger::ListIterator::|::ListIterator::|\bListIterator::', 'LI::', s)
    s = re.sub(r'ExceptionList|__thiscall |__cdecl |undefined4 ', '', s)
    s = re.sub(r'\((\w+) \*\)(?=\w)', '', s)
    s = re.sub(r'\n  return;\n\}', '\n}', s)
    s = re.sub(r'\n(\s*)\{\n', ' {\n', s)
    s = re.sub(r'\n\s*else \{', ' else {', s)
    s = re.sub(r'(?m)^( +)', lambda m: ' ' * (len(m.group(1)) // 2), s)
    s = re.sub(r',\n\s*', ',', s)
    s = re.sub(r'(?m)^// ==== (\S+)\s+(\S+)\s+size=\d+\s+callers:(.*)$', r'//\3', s)
    return s

def clean(part):
    s = re.sub(r'/\*.*?\*/', '', part, flags=re.S)
    # property registration on one line
    s = re.sub(r'ScriptEngine::nextArgument\(\)', 'ARG()', s)
    s = re.sub(r'stringToInt\((\w+)\)', r'int(\1)', s)
    s = re.sub(r'formatString\((\w+),"%d",', r'RETINT(\1,', s)
    s = s.replace('ScriptObject::', '').replace('(ScriptObject *)', '').replace('MethodCallback::MethodCallback', 'MC')
    lines, body = [], False
    for l in s.split('\n'):
        l = l.rstrip()
        if NOISE.search(l): continue
        if DECL.match(l) and '=' not in l and not l.strip().startswith('return') and not l.strip().startswith('goto'): continue
        lines.append(l)
    s = '\n'.join(lines)
    s = shrink(s)
    if 'registerScriptInterface' in s[:300]:
        s = re.sub(r'\n\s+methodCallback2? = \(MethodCallback \*\)0x0;', '', s)
        items, cb = [], {}
        for st in re.sub(r'\s+', ' ', s).split(';'):
            m = re.search(r'(\w+) = MC(?:_withArg)?\(&\w+,[^,]*,(\w+)', st)
            if m: cb[m.group(1)] = m.group(2)
            m = re.search(r'(\w+)\.method(?:WithArg)? = &?(\w+)', st)
            if m and m.group(2) != '0x0': cb[m.group(1)] = m.group(2)
            m = re.search(r'register(Property|Verb|Signal|PlayVerb|\w+)\((.*)\)', st)
            if m:
                a = m.group(2)
                a = re.sub(r'&?\b(methodCallback\d*|callback\w*)\b', lambda k: cb.get(k.group(1), '-'), a)
                items.append('  ' + m.group(1) + ' ' + a.replace('(Callback *)', '').replace('(MethodCallback *)0x0', '-').replace('this,', ''))
        return lines[1] + '\n' + '\n'.join(items) + '\n'
    return s + '\n'

if sys.argv[1] == '-s':
    n = collections.Counter(); c = collections.Counter()
    for a, name, size, p in load(sys.argv[2]):
        k = name.split('::')[0] if '::' in name else '-'
        n[k] += size; c[k] += 1
    for k, v in n.most_common(): print(f'{k} {v}/{c[k]}', end='  ')
    print()
else:
    fs = load(sys.argv[1])
    for w in sys.argv[2:]:
        for a, name, size, p in fs:
            if (name == w if '::' in w or not name.startswith(w + '::') and '*' not in w else name.startswith(w + '::')) or ('*' in w and re.fullmatch(w.replace('*', '.*'), name)):
                sys.stdout.write(clean(p))
