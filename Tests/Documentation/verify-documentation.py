"""Tracked first-party documentation audit; deliberately independent of rgignore."""
import argparse
import hashlib
import json
import pathlib
import re
import subprocess
import sys
import urllib.parse

ROOT = pathlib.Path(__file__).resolve().parents[2]
EXCEPTIONS = pathlib.Path(__file__).with_name('historical-link-exceptions.json')

def git(*args):
    return subprocess.check_output(['git', '-C', str(ROOT), *args]).decode('utf-8').splitlines()

def historical(path):
    feature=re.match(r'^specs/(\d+)-',path)
    closed_feature=bool(feature) and 1<=int(feature[1])<=13
    return closed_feature or '/Reviews/' in path or path.endswith('08-core-lifecycle-design.md') or '/Decisions/' in path and not path.endswith('README.md') or path.startswith('.specify/memory/')

def feature_selection_errors(data, root):
    if not isinstance(data,dict) or not isinstance(data.get('feature_directory'),str) or not data['feature_directory'].strip():
        return ['Invalid local feature selection: feature_directory must be a nonempty path']
    directory=(root/data['feature_directory']).resolve()
    try:
        relative=(directory/'spec.md').relative_to(root.resolve()).as_posix()
    except ValueError:
        relative=None  # Explicit custom feature directories may live outside the repo.
    if relative and historical(relative):
        return ['Stale local feature pointer selects closed historical content']
    if not (directory/'spec.md').is_file():
        return ['Invalid local feature selection: selected spec.md does not exist']
    return []

def stripped(text):
    # Fenced examples are not links; inline paths are audited separately below.
    out=[]; fence=None
    for line in text.splitlines():
        m=re.match(r'^\s*(`{3,}|~{3,})',line)
        if m:
            token=m[1][0]
            if fence==token: fence=None
            elif fence is None:fence=token
            continue
        if fence is None:out.append(line)
    return re.sub(r'`[^`\n]*`','', '\n'.join(out))

def slug(s):
    return re.sub(r'[^\w\- ]','',s.lower()).replace(' ','-')

def adr_status(body):
    metadata=body.split('## Context')[0]
    values=re.findall(r'(?im)^-?\s*Status:\s*(\w+)',metadata)
    return values[0] if len(values)==1 else None

def mutable_adr_revision(path, body):
    return bool(re.match(r'Docs/Architecture/Decisions/\d{4}-',path)) and adr_status(body)=='Proposed'

def constitution_version(body):
    m=re.search(r'(?im)^\*\*Version\*\*:\s*(\d+)\.(\d+)\.(\d+)\b',body)
    return tuple(int(x) for x in m.groups()) if m else None

def valid_constitution_amendment(path, old_text, current_text):
    if path!='.specify/memory/constitution.md':
        return False
    old_ver=constitution_version(old_text)
    new_ver=constitution_version(current_text)
    if not old_ver or not new_ver or new_ver<=old_ver:
        return False
    if re.search(r'NON-AUTHORITATIVE|DO NOT MERGE|Awaiting affected-owner approval|\| Pending \|',current_text):
        return False
    normalized_old=old_text.replace('\r\n','\n')
    normalized_current=current_text.replace('\r\n','\n')
    old_rows=re.findall(r'(?m)^\|[^\r\n]+\|\s*20\d{2}-\d{2}-\d{2}\s*\|[^\r\n]+\|$',normalized_old)
    return bool(old_rows) and all(row in normalized_current for row in old_rows)

def audit_adr_index(docs):
    """Check declared status and applied lineage without granting proposals authority."""
    index=docs['Docs/Architecture/Decisions/README.md']
    records={p:t for p,t in docs.items() if re.match(r'Docs/Architecture/Decisions/\d{4}-',p)}
    errors=[]
    valid={'Proposed','Accepted','Superseded','Deprecated'}
    for p,body in records.items():
        n=pathlib.Path(p).name[:4]
        rows=[line for line in index.splitlines() if line.startswith(f'| [{n}]')]
        status=adr_status(body)
        if len(rows)!=1:
            errors.append(f'ADR {n}: coverage/status mismatch')
            continue
        cells=rows[0].split('|')
        indexed=re.match(r'(Proposed|Accepted|Superseded|Deprecated)\b',cells[2].strip()) if len(cells)>2 else None
        link=re.match(r'^\| \['+n+r'\]\(([^)]+)\)',rows[0])
        if status not in valid or not indexed or indexed[1]!=status or not link or link[1]!=pathlib.Path(p).name:
            errors.append(f'ADR {n}: coverage/status mismatch')
        for other,successor in records.items():
            # A proposal does not supersede an accepted decision. Previously
            # applied lineage remains recorded if a successor is later retired.
            if adr_status(successor) not in {'Accepted','Superseded','Deprecated'}:
                continue
            metadata=successor.split('## Context')[0]
            match=re.search(r'(?im)^-?\s*(?:Partially )?supersedes:(.*?)(?=\n- [A-Z]|\n\n|\Z)',metadata,re.S)
            clause=match[1].split(' — see')[0].split(';')[0] if match else ''
            if clause.strip().lower().startswith('none'):
                clause=''
            number=pathlib.Path(other).name[:4]
            if re.search(r'(?:ADR-)?'+n+r'\b',clause) and number not in rows[0]:
                errors.append(f'ADR {n}: missing supersession {number}')
    return errors

def audit(baseline=None, collect=False):
    paths=sorted(set(git('ls-files','--cached','--others','--exclude-standard')))
    docs={p:(ROOT/p).read_text(encoding='utf-8-sig') for p in paths if p.endswith('.md') and (ROOT/p).is_file() and not p.startswith(('Engine/Foundation/TheForge','Framework/ThirdParty/'))}
    errors=[]; missing=[]
    exceptions=json.loads(EXCEPTIONS.read_text()) if EXCEPTIONS.exists() else []
    allowed={(x['document'],x['target']):x for x in exceptions}
    for p,t in docs.items():
        if p.startswith(('.agents/','.claude/','.specify/templates/','.specify/extensions/')) or '/fixtures/' in p or '/Templates/' in p or p.startswith('Templates/') or '/Plans/' in p:continue
        clean=stripped(t)
        if not historical(p):
            for inline in re.findall(r'`([^`\n]+)`',t):
                if 'NNNN' not in inline and re.fullmatch(r'(?:Engine|Framework|Projects|Scripts|Tests|Docs)/[\w./-]+\.(?:h|cpp|ps1|psd1|py|md)',inline):
                    if not (ROOT/inline).is_file() and (p,inline) not in allowed:errors.append(f'{p}: missing maintained source path {inline}')
        targets=re.findall(r'!?\[[^\]]*\]\(\s*(<[^>]+>|[^\s)]+)(?:\s+"[^"\n]*")?\s*\)',clean)
        targets+=re.findall(r'(?m)^\s*\[[^\]]+\]:\s*(\S+)',clean)
        for target in targets:
            target=target.strip('<>')
            if re.match(r'^[a-zA-Z][a-zA-Z0-9+.-]*:',target) or any(x in target for x in ('<','>','{','*')):continue
            url=urllib.parse.unquote(target);path,_,anchor=url.partition('#')
            dest=((ROOT/p).parent/path).resolve() if path else ROOT/p
            if not dest.is_relative_to(ROOT):errors.append(f'{p}: escaping link {target}');continue
            if not dest.exists():
                row=dict(document=p,target=target)
                if not historical(p):
                    if (p,target) not in allowed:errors.append(f'{p}: missing maintained link {target}')
                elif (p,target) not in allowed:missing.append(row)
            elif anchor and dest.suffix=='.md' and not historical(p):
                headings=re.findall(r'(?m)^#{1,6}\s+(.+?)\s*#*$',stripped(dest.read_text(encoding='utf-8-sig')))
                if anchor not in {slug(h) for h in headings}:errors.append(f'{p}: missing anchor {target}')
        if not historical(p):
            sections=re.split(r'(?m)(?=^#{1,6} )',clean);seen=set()
            for section in sections:
                if not section.strip():continue
                key=section.strip()
                if key in seen:errors.append(f'{p}: duplicate heading/body {key.splitlines()[0]}')
                seen.add(key)
            if re.search(r'(?im)^.*ADR.?002[123].*\bProposed\b',clean):errors.append(f'{p}: stale Accepted/Proposed status')
            if '/Contracts/' in p and 'specs/' in t and not re.search(r'\]\([^)]*(?:Engine|Framework)/',t):errors.append(f'{p}: contract requires current source authority')
    errors.extend(audit_adr_index(docs))
    for p in paths:
        if p.startswith(('Scripts/','Tests/')) and pathlib.Path(p).suffix in ('.ps1','.py','.psd1') and (ROOT/p).exists() and p!='Tests/Documentation/verify-documentation.py':
            if 'specs/010-architecture-remediation/p1-resource-budgets.md' in (ROOT/p).read_text(encoding='utf-8-sig'):errors.append(f'{p}: live historical profile dependency')
    ignore=(ROOT/'.rgignore').read_text().splitlines()
    expected={'/specs/'+p.name+'/' for p in (ROOT/'specs').glob('[0-9][0-9][0-9]-*') if int(p.name[:3])<=13}
    actual={l for l in ignore if l.startswith('/specs')}
    if actual!=expected:errors.append('Search exclusions hide future features or omit reconciled history')
    if any('Contracts' in l or 'Decisions' in l for l in ignore):errors.append('Search exclusions hide maintained authority')
    pointer=ROOT/'.specify/feature.json'
    if pointer.exists():
        try:
            errors.extend(feature_selection_errors(json.loads(pointer.read_text(encoding='utf-8-sig')),ROOT))
        except (OSError,ValueError,TypeError) as error:
            errors.append(f'Invalid local feature selection: {error}')
    if baseline:
        b=json.loads(pathlib.Path(baseline).read_text(encoding='utf-8-sig'))
        editorial={'Docs/Architecture/Decisions/0008-handle-based-entity-core.md','specs/006-render-scene-boundary/checklists/requirements.md'}
        for p,h in b['protected'].items():
            if p=='Docs/Architecture/Decisions/README.md':continue  # maintained index, not an accepted decision body
            f=ROOT/p
            if p not in editorial and (not f.exists() or hashlib.sha256(f.read_bytes()).hexdigest()!=h):errors.append(f'{p}: protected bytes changed')
            if p in editorial:
                old=subprocess.check_output(['git','-C',str(ROOT),'show',b['commit']+':'+p]).decode('utf-8-sig')
                if re.findall(r'\[[ xX]\]',old)!=re.findall(r'\[[ xX]\]',docs[p]):errors.append(f'{p}: historical markers changed')
    else:
        # A normal invocation still checks historical changes against its Git base.
        for p in git('diff','--name-only','HEAD','--','specs','.specify/memory','Docs/Architecture/Decisions'):
            if p.endswith('/README.md') or p.endswith('.json') or not historical(p):continue
            try:old=subprocess.check_output(['git','-C',str(ROOT),'show','HEAD:'+p])
            except subprocess.CalledProcessError:continue
            # A proposal may be revised or accepted. Never unfreeze a previously
            # accepted record merely because its current status was edited.
            if mutable_adr_revision(p,old.decode('utf-8-sig')):continue
            current=(ROOT/p).read_bytes() if (ROOT/p).is_file() else b''
            if valid_constitution_amendment(p,old.decode('utf-8-sig'),current.decode('utf-8-sig')):continue
            if p.endswith('0008-handle-based-entity-core.md'):
                old=old.replace(b'[Core Engine Roadmap](../07-core-engine-roadmap.md)',b'[Implementation sequencing rules](../07-implementation-sequencing.md)')
                old=old.replace(b'(Sequence 2, items\n  003.06-003.14)',b'(current ordering rules;\n  the former roadmap Sequence 2, items 003.06-003.14, is historical)')
                old=old.replace(b'(Sequence 2, items\r\n  003.06-003.14)',b'(current ordering rules;\r\n  the former roadmap Sequence 2, items 003.06-003.14, is historical)')
            elif p=='specs/006-render-scene-boundary/checklists/requirements.md':
                old=old.replace(b'](../../Docs/Architecture/Decisions/0009-',b'](../../../Docs/Architecture/Decisions/0009-')
            if old.replace(b'\r\n',b'\n')!=current.replace(b'\r\n',b'\n'):errors.append(f'{p}: protected historical content differs from Git base')
    for x in exceptions:
        if not all(x.get(k) for k in ('document','target','reason','scope','retrieval','owner')):errors.append(f'Incomplete historical exception {x}')
    if not collect:errors += [f"{x['document']}: unexplained historical link {x['target']}" for x in missing]
    return errors,missing,len(docs)

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--baseline');parser.add_argument('--report');args=parser.parse_args()
    errors,missing,count=audit(args.baseline)
    if args.report:pathlib.Path(args.report).write_text(json.dumps(dict(documents=count,errors=errors,missing=missing),indent=2),encoding='utf-8')
    for error in errors:print(error)
    print(f'Documentation: {count} first-party pages; {len(errors)} failure(s).')
    sys.exit(bool(errors))
