#!/usr/bin/env python3
"""Build, verify and install the client-side search index for the API reference.

The site navigates by tree — module page, class page, method page — and 1,500 pages deep a reader
who knows only a name has no way in. A search box in the sidebar closes that gap without adding the
one thing this site refuses to carry: duplicated navigation chrome. The index is one JSON file under
docs/assets/, fetched lazily on first keystroke by a dependency-free script, and the box itself is
chrome — emitted by docs_page.py for every page it writes and installed on the existing tree by
`inject`, never hand-edited.

Commands

  docs_search.py build    # write docs/assets/search-index.json from the pages on disk
  docs_search.py check    # rebuild in memory, fail if the file is missing or stale, print its size
  docs_search.py inject   # add the sidebar search box to every page that has a sidebar, idempotently

`check` is what makes the index trustworthy: it is wired into `docs_page.py check`, so a page that
changes without a rebuild fails the same gate that checks its HTML. The size is printed on every run
because an index that grows silently is a defect no one notices until a browser feels it.

Extraction is structural, never textual: title, heading, breadcrumb and subtitle come from their own
elements, entities are decoded once here, and rendering happens through textContent on the page —
so a title such as `operator&gt;&gt;` is stored as `operator>>` and displayed the same way.
"""

import html
import json
import os
import re
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, '..', '..', '..', '..'))
DOCS = os.path.join(REPO_ROOT, 'docs')
INDEX_PATH = os.path.join(DOCS, 'assets', 'search-index.json')

TITLE_SUFFIX = ' — HardBop Engine API reference'
TAG = re.compile(r'<[^>]+>')
SPAN_TAG = re.compile(r'<span class="tag">.*?</span>', re.S)


def die(message, code=2):
    print('docs_search: %s' % message, file=sys.stderr)
    raise SystemExit(code)


def collapse(markup):
    return re.sub(r'\s+', ' ', html.unescape(TAG.sub(' ', markup))).strip()


def searchbox(prefix):
    return ('<div class="searchbox">\n'
            '  <input id="site-search" type="search" placeholder="Search the reference" '
            'autocomplete="off" spellcheck="false">\n'
            '  <div class="search-results" hidden></div>\n'
            '</div>\n'
            '<script src="%sassets/search.js"></script>\n' % prefix)


def prefix_for(relative):
    directory = os.path.dirname(relative)
    return '../' * (directory.count('/') + 1) if directory else ''


def pages():
    for root, _dirs, files in os.walk(DOCS):
        for name in sorted(files):
            if name.endswith('.html'):
                yield os.path.join(root, name)


def entry_for(path):
    source = open(path, encoding='utf-8', errors='ignore').read()
    relative = os.path.relpath(path, DOCS).replace(os.sep, '/')
    title_match = re.search(r'<title>(.*?)</title>', source, re.S)
    h1_match = re.search(r'<h1>(.*?)</h1>', source, re.S)
    crumb_match = re.search(r'<p class="breadcrumb">(.*?)</p>', source, re.S)
    subtitle_match = re.search(r'<p class="subtitle">(.*?)</p>', source, re.S)
    title = collapse(title_match.group(1)) if title_match else ''
    if title.endswith(TITLE_SUFFIX):
        title = title[:-len(TITLE_SUFFIX)].strip()
    subtitle = collapse(SPAN_TAG.sub(' ', subtitle_match.group(1))) if subtitle_match else ''
    keywords = [collapse(h1_match.group(1)) if h1_match else title]
    if crumb_match:
        keywords += [part.strip() for part in collapse(crumb_match.group(1)).split('/') if part.strip()]
    keywords += [collapse(heading) for heading in
                 re.findall(r'<h[23][^>]*>(.*?)</h[23]>', source, re.S)]
    return {'p': relative, 't': title, 's': subtitle, 'k': ' '.join(part for part in keywords if part)}


def build_entries():
    return [entry_for(path) for path in sorted(pages())]


def serialize(entries):
    return json.dumps(entries, ensure_ascii=False, separators=(',', ':')) + '\n'


def command_build(_argv):
    entries = build_entries()
    payload = serialize(entries)
    os.makedirs(os.path.dirname(INDEX_PATH), exist_ok=True)
    with open(INDEX_PATH, 'w', encoding='utf-8') as handle:
        handle.write(payload)
    print('docs_search: wrote %s — %d page(s), %d bytes'
          % (os.path.relpath(INDEX_PATH, REPO_ROOT), len(entries), len(payload.encode('utf-8'))))


def command_check(_argv):
    entries = build_entries()
    payload = serialize(entries)
    size = len(payload.encode('utf-8'))
    if not os.path.isfile(INDEX_PATH):
        print('docs_search: %s is missing — run `docs_search.py build`' % os.path.relpath(INDEX_PATH, REPO_ROOT))
        raise SystemExit(1)
    if open(INDEX_PATH, encoding='utf-8').read() != payload:
        print('docs_search: %s is stale — pages changed since the last build'
              % os.path.relpath(INDEX_PATH, REPO_ROOT))
        raise SystemExit(1)
    print('search index: %d page(s), %d bytes, fresh' % (len(entries), size))


def command_inject(_argv):
    injected = kept = skipped = 0
    for path in pages():
        source = open(path, encoding='utf-8', errors='ignore').read()
        if '<nav class="sidebar">' not in source:
            skipped += 1
            continue
        if 'class="searchbox"' in source:
            kept += 1
            continue
        prefix = prefix_for(os.path.relpath(path, DOCS).replace(os.sep, '/'))
        box = searchbox(prefix)
        home = re.search(r'(  <a class="home"[^>]*>[^<]*</a>\n)', source)
        anchor = home.end() if home else source.index('<nav class="sidebar">') + len('<nav class="sidebar">\n')
        updated = source[:anchor] + '\n' + box + source[anchor:]
        with open(path, 'w', encoding='utf-8') as handle:
            handle.write(updated)
        injected += 1
    print('docs_search: inject — %d page(s) updated, %d already carried the box, %d have no sidebar'
          % (injected, kept, skipped))


def main(argv):
    handlers = {'build': command_build, 'check': command_check, 'inject': command_inject}
    if not argv or argv[0] not in handlers:
        die('usage: docs_search.py build|check|inject')
    handlers[argv[0]](argv[1:])
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
