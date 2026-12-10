#!/usr/bin/env python3
"""Two mechanical passes over one class's reference folder.

  docs_pass.py reskin     docs/<Module>/<Class>
      Re-emit every method page through docs_page.py with the trimmed chrome, and fail if any prose
      moved. Run it after docs_page.py grows a new shape, or on a folder written before it existed.

  docs_pass.py signatures docs/<Module>/<Class> Engine/<Module>/<Class>.h <Class>
      Replace each method page's Signature section with the declaration the header carries for that
      name -- every overload of the family on one page, in header order. Fails, and writes nothing,
      unless the page's text then equals the header character for character and nothing outside the
      Signature section moved.

Neither pass touches prose it does not have to, which is the point: the judgement about what a
contract means belongs to an author, and these two are the parts where judgement can only add error.
"""
import glob, html, os, re, subprocess, sys, tempfile

# The generators live here; the gates they feed stay in hb-standards, whose comment lexer and member
# layout parser they are built on. Both directories go on the import path, and neither skill's script is
# copied into the other to fake independence.
HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = os.path.normpath(os.path.join(HERE, '..', '..', 'hb-standards', 'scripts'))
sys.path.insert(0, SCRIPTS)
from docs_methods import OPERATOR_PAGES      # the gates' own operator-spelling table, inverted below


def main_content(src, module, cls):
    heading = re.search(r'<h1>(.*?)</h1>', src, re.S).group(1)
    label = re.sub(r'</?span[^>]*>', '', heading).strip()
    sub = re.search(r'<p class="subtitle">(.*?)</p>', src, re.S).group(1)
    # The tag row is chrome, and docs_page.py supplies it. Reading the whole subtitle back and handing it
    # over as the summary nests the row inside the summary, so every re-emit adds another copy of it: the
    # tags come out of the sentence and the extras that are not generated are passed on as --tag.
    tags = re.findall(r'<span class="tag">(.*?)</span>', sub, re.S)
    sub = re.sub(r'\s*<span class="tag">.*?</span>', '', sub, flags=re.S)
    keep = {'member of hbe::%s' % cls, 'Engine/%s/%s.h' % (module, cls)}
    extras = [t for t in dict.fromkeys(tags) if t not in keep]
    start = src.index('<h2 id=', src.index('<p class="subtitle">'))
    # Pages older than the footer convention have none, which is the one case where adding chrome is
    # adding content the author owed — so the body runs to </main> there and the footer arrives with it.
    end = src.find('<footer class="prevnext">')
    if end < 0:
        end = src.index('</main>')
    return label, sub.strip(), extras, src[start:end]


def reskin(folder, module, cls):
    changed = 0
    for path in sorted(glob.glob(os.path.join(folder, '*.html'))):
        if os.path.basename(path) == 'index.html':
            continue
        src = open(path, encoding='utf-8').read()
        label, summary, extras, body = main_content(src, module, cls)
        stem = os.path.basename(path)[:-len('.html')]
        frag = os.path.join(tempfile.gettempdir(), 'hbe-frag', module, cls, stem + '.body.html')
        os.makedirs(os.path.dirname(frag), exist_ok=True)
        open(frag, 'w', encoding='utf-8', newline='').write(body)
        done = subprocess.run([sys.executable, os.path.join(HERE, 'docs_page.py'), 'method', module, cls, stem,
                               '--source', 'Engine/%s/%s.h' % (module, cls), '--summary', summary,
                               '--label', label, '--body', frag]
                              + sum([['--tag', t] for t in extras], []),
                              capture_output=True, text=True, encoding='utf-8')
        if done.returncode != 0:
            print('FAILED', stem, done.stdout, done.stderr); continue
        _, _, _, reborn = main_content(open(path, encoding='utf-8').read(), module, cls)
        if reborn.rstrip('\n') != body.rstrip('\n'):
            print('DRIFT', stem)
        changed += 1
    print('reskin: %d page(s)' % changed)


def strip_comments(text):
    """Blank out comments so a doc comment's parentheses cannot open a declaration.

    A comment line inside a class body is text, and text contains `(`: `Push` in prose opened a depth
    that never closed and swallowed every declaration below it, which is why the first version of this
    parser found one destructor in a class with six members.
    """
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    return re.sub(r'//[^\n]*', lambda m: ' ' * len(m.group(0)), text)


def declarations(header, cls):
    """Every declared member of `class <cls>`, grouped by the name a caller would write.

    Bodies are cut out before anything else is done. A header in this tree mixes declarations with inline
    bodies, and a body is full of `{`, `;` and `<` — the three characters a declaration splitter would
    otherwise read as its own delimiters, which is what made the first two versions of this parser find
    one destructor in a class with six members.
    """
    src = strip_comments(open(header, encoding='utf-8').read())
    # Expand the in-class `.inl` include in place: the fragment's members belong to the class that
    # includes it — exactly how `docs_methods.py` reads them from the AST — and a text parser that
    # leaves the directive in place reports every shared-impl method as NOT IN HEADER.
    src = re.sub(r'#include\s*"([^"]+\.inl)"',
                 lambda m: open(os.path.join(os.path.dirname(os.path.abspath(header)), m.group(1)), encoding='utf-8').read(), src)
    # `class` or `struct`, and anything the name may wear in between: `struct TaskID final` and
    # `class alignas(std::uint64_t) ResultPacket final` are both declarations of the entry being asked about,
    # and a literal `class <name>` search finds neither and reads the whole header as one declaration.
    head = re.search(r'\b(?:class|struct)\s[^;{}]*\b%s\b[^;{}]*\{' % re.escape(cls), src)
    if not head:
        raise SystemExit('%s: %s declares no class or struct named %s' % (header, header, cls))
    body = src[head.end():]
    out, depth, i = [], 0, 0
    while i < len(body):
        ch = body[i]
        if ch == '{':
            depth += 1
            if depth == 1:                       # an inline body: skip to its match, keep neither
                nest, j = 1, i + 1
                while j < len(body) and nest:
                    if body[j] == '{':
                        nest += 1
                    elif body[j] == '}':
                        nest -= 1
                    j += 1
                i = j
                depth = 0        # the body is gone, so the class body is back at depth zero
                out.append(';')  # a body is where a declaration ends; without this the chunk would
                continue         # run on into whatever declaration carries the next semicolon
        elif ch == '}':
            if depth == 1:
                break
            depth -= 1
        out.append(ch)
        i += 1
    grouped = {}
    for chunk in ''.join(out).split(';'):
        lines = [l.rstrip() for l in chunk.split('\n')]
        while lines and (not lines[0].strip() or re.fullmatch(r'(public|private|protected):', lines[0].strip())
                         or lines[0].strip().startswith('#')):
            lines.pop(0)
        while lines and not lines[-1].strip():
            lines.pop()
        text = '\n'.join(lines).strip()
        if text.startswith('using '):
            continue
        if '(' not in text and not text.startswith('static constexpr'):
            continue
        # A `static constexpr` chunk is data when the `=` sits before the first `(` — the initialiser —
        # and a function when the `(` comes first, with any `=` inside the parameter list a default
        # argument. `static constexpr SourceLocation current(...)` was once skipped wholesale, which left
        # a factory function owning no page and its page unverifiable. The data shape is collected too,
        # because a constant with a page of its own (TestCollection's retention ceiling) must verify
        # against the header like any other entry; its name is the identifier before the `=`.
        # `friend` declarations were skipped wholesale, which left an in-class friend operator owning no
        # page — the same shape the operator search below exists to catch. A friend declaration without a
        # parenthesis is a class friendship and is dropped by the paren test above.
        # `operator<(` has no identifier before its parenthesis, so the plain-name pattern finds nothing
        # and an operator's declaration silently owns no page. `operator()` is the sharper case: the
        # parenthesis pair IS the operator's spelling. And a conversion operator's type may carry spaces
        # (`operator const char*()`), so the general capture admits anything but a parenthesis up to the
        # parameter list's own `(`.
        operator = re.search(r'\boperator\s*(\(\)|[^()]+?)\s*\(', text)
        name = ('operator' + operator.group(1)) if (operator and operator.group(1)) else None
        if name is None:
            match = re.search(r'([A-Za-z_~]\w*)\s*\(', text)
            if match is None and text.startswith('static constexpr'):
                match = re.search(r'static\s+constexpr\s+[\w:&<>\s]+?([A-Za-z_]\w*)\s*=', text)
            name = match.group(1) if match else None
        if name:
            grouped.setdefault(name, []).append(text)
    return grouped


def signatures(folder, header, cls):
    grouped = declarations(header, cls)
    n, problems = 0, []
    for path in sorted(glob.glob(os.path.join(folder, '*.html'))):
        if os.path.basename(path) == 'index.html':
            continue
        src = open(path, encoding='utf-8').read()
        stem = os.path.basename(path)[:-len('.html')]
        label = html.unescape(re.sub(r'</?span[^>]*>', '', re.search(r'<h1>(.*?)</h1>', src, re.S).group(1)).strip())
        if stem.startswith('operator-'):
            spelling = {page: symbol for symbol, page in OPERATOR_PAGES.items()}.get(stem)
            name = 'operator' + spelling if spelling else label
        else:
            name = cls if stem == 'constructors' else ('~' + cls if stem == 'destructor' else label)
        # A conversion operator is spelled `operator bool` on a page and collected as `operatorbool` here,
        # because the space belongs to the reading and not to the grammar.
        decls = grouped.get(name) or grouped.get(name.replace(' ', ''))
        if not decls:
            # A conversion operator's key carries the whitespace the capture kept (`operatorconst char*`),
            # while the page's label spells it with the space the grammar has (`operator const char*`).
            # Compare both sides with all whitespace removed before declaring a page unverifiable.
            norm = re.sub(r'\s+', '', name).lower()
            for key, value in grouped.items():
                if re.sub(r'\s+', '', key).lower() == norm:
                    decls = value
                    break
        if not decls:
            problems.append((stem, name, 'NOT IN HEADER')); continue
        block = '<pre><code>%s</code></pre>' % '\n\n'.join(
            d.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;') for d in decls)
        found = re.search(r'<h2 id="signature">Signature</h2>\n\n.*?</pre>', src, re.S)
        if not found:
            problems.append((stem, name, 'NO SIGNATURE BLOCK')); continue
        replacement = '<h2 id="signature">Signature</h2>\n\n' + block
        new = src.replace(found.group(0), replacement, 1)
        if new != src[:found.start()] + replacement + src[found.end():]:
            problems.append((stem, name, 'TOUCHED BEYOND THE BLOCK')); continue
        inside = re.search(r'<h2 id="signature">.*?<pre><code>(.*?)</code></pre>', new, re.S).group(1)
        if html.unescape(inside) != '\n\n'.join(decls):
            problems.append((stem, name, 'VERBATIM CHECK FAILED')); continue
        open(path, 'w', encoding='utf-8', newline='').write(new)
        n += 1
    for stem, name, verdict in problems:
        print('PROBLEM %-28s %-22s %s' % (stem, name, verdict))
    print('signatures: %d page(s) verbatim against %s, %d problem(s)' % (n, header, len(problems)))


if __name__ == '__main__':
    # The docstring puts the command first and every author writes it that way, so accept either order
    # rather than reporting a usage error two pages into somebody's run.
    words = [a for a in sys.argv[1:] if a in ('reskin', 'signatures')]
    rest = [a for a in sys.argv[1:] if a not in ('reskin', 'signatures')]
    if len(words) != 1 or len(rest) < (1 if words[0] == 'reskin' else 3):
        sys.exit(__doc__)
    command, folder = words[0], rest[0]
    if folder.count('/') < 2:
        sys.exit('%s: expected a path like docs/<Module>/<Class>, got %s' % (command, folder))
    module, cls = folder.split('/')[-2], folder.split('/')[-1]
    if command == 'reskin':
        reskin(folder, module, cls)
    else:
        signatures(folder, rest[1], rest[2])
