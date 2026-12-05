"""Tracked first-party Living Docs & ADR audit; independent of .rgignore."""
import argparse
import hashlib
import json
import pathlib
import re
import subprocess
import sys
import urllib.parse

ROOT = pathlib.Path(__file__).resolve().parents[2]
ARCHIVED_SUPERSEDED_ADRS = {
    'Docs/Architecture/Decisions/0002-isolate-the-forge-behind-a-backend.md',
    'Docs/Architecture/Decisions/0004-use-foundation-application-host.md',
    'Docs/Architecture/Decisions/0005-foundation-android-host.md',
    'Docs/Architecture/Decisions/0006-public-forge-math-gateway.md',
    'Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md',
}


def git(*args):
    return subprocess.check_output(['git', '-C', str(ROOT), *args]).decode('utf-8').splitlines()


def is_adr_record(path):
    return bool(re.match(r'^Docs/Architecture/Decisions/\d{4}-', path))


def stripped(text):
    # Fenced examples are not links; inline paths are audited separately below.
    out = []
    fence = None
    for line in text.splitlines():
        m = re.match(r'^\s*(`{3,}|~{3,})', line)
        if m:
            token = m[1][0]
            if fence == token:
                fence = None
            elif fence is None:
                fence = token
            continue
        if fence is None:
            out.append(line)
    return re.sub(r'`[^`\n]*`', '', '\n'.join(out))


def slug(s):
    return re.sub(r'[^\w\- ]', '', s.lower()).replace(' ', '-')


def adr_status(body):
    metadata = body.split('## Context')[0]
    values = re.findall(r'(?im)^-?\s*Status:\s*(\w+)', metadata)
    return values[0] if len(values) == 1 else None


def is_frozen_adr(path, body):
    return is_adr_record(path) and adr_status(body) in {'Accepted', 'Superseded', 'Deprecated'}


def mutable_adr_revision(path, body):
    return is_adr_record(path) and adr_status(body) == 'Proposed'


def audit_adr_index(docs):
    """Check declared status and applied lineage across present ADR files."""
    index = docs.get('Docs/Architecture/Decisions/README.md', '')
    records = {p: t for p, t in docs.items() if is_adr_record(p)}
    errors = []
    valid = {'Proposed', 'Accepted', 'Superseded', 'Deprecated'}
    for p, body in sorted(records.items()):
        n = pathlib.Path(p).name[:4]
        rows = [line for line in index.splitlines() if line.startswith(f'| [{n}]')]
        status = adr_status(body)
        if len(rows) != 1:
            errors.append(f'ADR {n}: coverage/status mismatch')
            continue
        cells = rows[0].split('|')
        indexed = re.match(r'(Proposed|Accepted|Superseded|Deprecated)\b', cells[2].strip()) if len(cells) > 2 else None
        link = re.match(r'^\| \[' + n + r'\]\(([^)]+)\)', rows[0])
        if status not in valid or not indexed or indexed[1] != status or not link or link[1] != pathlib.Path(p).name:
            errors.append(f'ADR {n}: coverage/status mismatch')
        for other, successor in sorted(records.items()):
            # A proposal does not supersede an accepted decision.
            if adr_status(successor) not in {'Accepted', 'Superseded', 'Deprecated'}:
                continue
            metadata = successor.split('## Context')[0]
            match = re.search(r'(?im)^-?\s*(?:Partially )?supersedes:(.*?)(?=\n- [A-Z]|\n\n|\Z)', metadata, re.S)
            clause = match[1].split(' — see')[0].split(';')[0] if match else ''
            if clause.strip().lower().startswith('none'):
                clause = ''
            number = pathlib.Path(other).name[:4]
            if re.search(r'(?:ADR-)?' + n + r'\b', clause) and number not in rows[0]:
                errors.append(f'ADR {n}: missing supersession {number}')
    return errors


def audit(baseline=None):
    paths = sorted(set(git('ls-files', '--cached', '--others', '--exclude-standard')))
    docs = {
        p: (ROOT / p).read_text(encoding='utf-8-sig')
        for p in paths
        if p.endswith('.md')
        and (ROOT / p).is_file()
        and not p.startswith(('Engine/Foundation/TheForge', 'Framework/ThirdParty/'))
    }
    errors = []

    for p, t in sorted(docs.items()):
        if p.startswith(('.agents/', '.claude/', 'Templates/')) or '/fixtures/' in p or '/Templates/' in p:
            continue

        # Frozen Accepted/Superseded/Deprecated ADRs are immutable historical records:
        # their internal pre-streamline links are preserved verbatim and not link-checked.
        if is_frozen_adr(p, t):
            continue

        clean = stripped(t)

        # Inline backtick source-path verification on Living Docs & Proposed ADRs
        for inline in re.findall(r'`([^`\n]+)`', t):
            if 'NNNN' not in inline and re.fullmatch(
                r'(?:Engine|Framework|Projects|Scripts|Tests|Docs|Tools)/[\w./-]+\.(?:h|cpp|ps1|psd1|py|md)',
                inline,
            ):
                if not (ROOT / inline).is_file():
                    errors.append(f'{p}: missing maintained source path {inline}')

        # Strict markdown link & anchor resolution on Living Docs & Proposed ADRs
        targets = re.findall(r'!?\[[^\]]*\]\(\s*(<[^>]+>|[^\s)]+)(?:\s+"[^"\n]*")?\s*\)', clean)
        targets += re.findall(r'(?m)^\s*\[[^\]]+\]:\s*(\S+)', clean)
        for target in targets:
            target = target.strip('<>')
            if re.match(r'^[a-zA-Z][a-zA-Z0-9+.-]*:', target) or any(x in target for x in ('<', '>', '{', '*')):
                continue
            url = urllib.parse.unquote(target)
            path_part, _, anchor = url.partition('#')
            dest = ((ROOT / p).parent / path_part).resolve() if path_part else (ROOT / p)
            if not dest.is_relative_to(ROOT):
                errors.append(f'{p}: escaping link {target}')
                continue
            if not dest.exists():
                errors.append(f'{p}: missing maintained link {target}')
            elif anchor and dest.suffix == '.md':
                headings = re.findall(r'(?m)^#{1,6}\s+(.+?)\s*#*$', stripped(dest.read_text(encoding='utf-8-sig')))
                if anchor not in {slug(h) for h in headings}:
                    errors.append(f'{p}: missing anchor {target}')

        # Duplicate section & contract sanity checks
        sections = re.split(r'(?m)(?=^#{1,6} )', clean)
        seen = set()
        for section in sections:
            if not section.strip():
                continue
            key = section.strip()
            if key in seen:
                errors.append(f'{p}: duplicate heading/body {key.splitlines()[0]}')
            seen.add(key)

    errors.extend(audit_adr_index(docs))

    # Audit @je-contract and @je-adr annotations in tracked Public/**/*.h headers
    adr_dir = ROOT / 'Docs' / 'Architecture' / 'Decisions'
    for p in git('ls-files'):
        if '/Public/' not in p or not p.endswith('.h'):
            continue
        header_path = ROOT / p
        if not header_path.is_file():
            continue
        header_text = header_path.read_text(encoding='utf-8-sig', errors='replace')
        for m in re.finditer(r'@je-contract:\s*([^\s|]+)', header_text):
            contract_path = m.group(1).strip()
            if not contract_path.startswith('Docs/Architecture/Contracts/') or not (ROOT / contract_path).is_file():
                errors.append(f'{p}: invalid @je-contract target {contract_path}')
        for m in re.finditer(r'@je-adr:\s*([0-9,\s]+)', header_text):
            codes = re.findall(r'\b(\d{4})\b', m.group(1))
            if not codes:
                errors.append(f'{p}: empty @je-adr annotation')
            for code in codes:
                matches = list(adr_dir.glob(f'{code}-*.md'))
                if len(matches) != 1:
                    errors.append(f'{p}: invalid @je-adr code {code} (matched {len(matches)} ADR files)')

    # .rgignore must never hide maintained architecture authority
    rgignore_path = ROOT / '.rgignore'
    if rgignore_path.is_file():
        ignore_lines = rgignore_path.read_text(encoding='utf-8-sig').splitlines()
        if any('Contracts' in l or 'Decisions' in l for l in ignore_lines):
            errors.append('Search exclusions hide maintained authority')

    # Frozen ADR immutability check against Git HEAD (or optional baseline)
    if baseline:
        b = json.loads(pathlib.Path(baseline).read_text(encoding='utf-8-sig'))
        for p, h in b.get('protected', {}).items():
            if not is_adr_record(p) or p in ARCHIVED_SUPERSEDED_ADRS:
                continue
            f = ROOT / p
            if not f.exists() or hashlib.sha256(f.read_bytes()).hexdigest() != h:
                errors.append(f'{p}: protected bytes changed')
    else:
        for p in git('diff', '--name-only', 'HEAD', '--', 'Docs/Architecture/Decisions'):
            if not is_adr_record(p):
                continue
            if p in ARCHIVED_SUPERSEDED_ADRS and not (ROOT / p).is_file():
                continue
            try:
                old = subprocess.check_output(['git', '-C', str(ROOT), 'show', 'HEAD:' + p])
            except subprocess.CalledProcessError:
                continue
            if mutable_adr_revision(p, old.decode('utf-8-sig')):
                continue
            current = (ROOT / p).read_bytes() if (ROOT / p).is_file() else b''
            if old.replace(b'\r\n', b'\n') != current.replace(b'\r\n', b'\n'):
                errors.append(f'{p}: protected accepted ADR differs from Git base')

    return errors, len(docs)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--baseline')
    parser.add_argument('--report')
    args = parser.parse_args()
    errors, count = audit(args.baseline)
    if args.report:
        pathlib.Path(args.report).write_text(
            json.dumps(dict(documents=count, errors=errors), indent=2),
            encoding='utf-8',
        )
    for error in errors:
        print(error)
    print(f'Documentation: {count} first-party pages; {len(errors)} failure(s).')
    sys.exit(bool(errors))
