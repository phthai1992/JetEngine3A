#!/usr/bin/env python3
"""Token-optimized C++ & architecture query CLI for JetEngine.

Backed by an incremental SQLite index at DerivedData/AgentIndex/index.sqlite,
using tree-sitter-cpp when available with a stdlib brace-depth fallback parser.
"""

from __future__ import annotations

import argparse
import fnmatch
import json
import os
import posixpath
import re
import shutil
import sqlite3
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Iterable

SCHEMA_VERSION = "2"
CPP_EXTENSIONS = {".h", ".hpp", ".hh", ".hxx", ".c", ".cc", ".cpp", ".cxx", ".inl"}
SKIP_DIR_NAMES = {
    ".git",
    "Build",
    "Binaries",
    "Intermediate",
    "DerivedData",
    "Saved",
    "Captures",
    "ThirdParty",
    "Foundation",
    "Content",
    "Config",
    "__pycache__",
}
LAYER_ORDER = ["L1", "L2", "L3", "L4", "L5", "L6", "L7", "Tools"]
MODULE_LAYER_MAP = {
    "Core": "L1",
    "Application": "L1",
    "Platform": "L1",
    "ObjectRuntime": "L2",
    "Asset": "L3",
    "RenderBackend": "L3",
    "FilamentBackend": "L3",
    "RenderCore": "L3",
    "Renderer": "L3",
    "EngineRuntime": "L4",
    "Launcher": "L4",
    "World": "L5",
    "GameFramework": "L6",
    "SceneFramework": "L6",
    "Sandbox": "L7",
    "AssetCooker": "Tools",
    "WorldLevelTool": "Tools",
    "TestSupport": "Tools",
}

_FALLBACK_WARNED = False


@dataclass
class ModuleInfo:
    name: str
    root: str
    layer: str
    platforms: list[str] = field(default_factory=list)
    public_roots: list[str] = field(default_factory=list)
    private_roots: list[str] = field(default_factory=list)
    public_deps: list[str] = field(default_factory=list)
    private_deps: list[str] = field(default_factory=list)


@dataclass
class SymbolRecord:
    name: str
    qualified: str
    kind: str
    is_def: int
    start_line: int
    end_line: int
    signature: str


@dataclass
class SymbolEdgeRecord:
    src_qual: str
    dst_name: str
    edge_kind: str
    line: int


@dataclass
class FileIncludeRecord:
    raw_include: str
    dst_file: str | None
    dst_module: str | None
    line: int


@dataclass
class DocLinkRecord:
    link_kind: str
    target_doc: str


# ---------------------------------------------------------------------------
# Minimal PowerShell Data (.psd1) parser (no subprocess, < 5ms)
# ---------------------------------------------------------------------------

_PSD1_TOKEN_RE = re.compile(
    r"""
    (?P<ws>\s+)
    | (?P<comment>\#[^\r\n]*)
    | (?P<hash_open>@\{)
    | (?P<arr_open>@\()
    | (?P<rbrace>\})
    | (?P<rparen>\))
    | (?P<eq>=)
    | (?P<semi>;)
    | (?P<comma>,)
    | (?P<squote>'(?:''|[^'])*')
    | (?P<dquote>"(?:`"|\\.|[^"])*")
    | (?P<bool>\$(?:true|false)\b)
    | (?P<number>-?\d+(?:\.\d+)?)
    | (?P<ident>[A-Za-z_][A-Za-z0-9_.\-]*)
    """,
    re.VERBOSE | re.IGNORECASE,
)


def _tokenize_psd1(text: str) -> list[tuple[str, str]]:
    tokens: list[tuple[str, str]] = []
    pos = 0
    length = len(text)
    while pos < length:
        match = _PSD1_TOKEN_RE.match(text, pos)
        if not match:
            pos += 1
            continue
        kind = match.lastgroup
        value = match.group()
        pos = match.end()
        if kind in ("ws", "comment"):
            continue
        tokens.append((kind or "", value))
    return tokens


class _Psd1Parser:
    def __init__(self, tokens: list[tuple[str, str]]) -> None:
        self.tokens = tokens
        self.pos = 0

    def peek(self) -> tuple[str, str] | None:
        if self.pos < len(self.tokens):
            return self.tokens[self.pos]
        return None

    def consume(self) -> tuple[str, str]:
        tok = self.tokens[self.pos]
        self.pos += 1
        return tok

    def parse_value(self) -> Any:
        tok = self.peek()
        if tok is None:
            return None
        kind, val = tok
        if kind == "hash_open":
            return self.parse_hashtable()
        if kind == "arr_open":
            return self.parse_array()
        if kind == "squote":
            self.consume()
            return val[1:-1].replace("''", "'")
        if kind == "dquote":
            self.consume()
            return val[1:-1].replace('`"', '"')
        if kind == "bool":
            self.consume()
            return val.lower() == "$true"
        if kind == "number":
            self.consume()
            return float(val) if "." in val else int(val)
        if kind == "ident":
            self.consume()
            return val
        self.consume()
        return val

    def parse_hashtable(self) -> dict[str, Any]:
        self.consume()  # @{
        result: dict[str, Any] = {}
        while True:
            tok = self.peek()
            if tok is None:
                break
            if tok[0] == "rbrace":
                self.consume()
                break
            if tok[0] in ("semi", "comma"):
                self.consume()
                continue
            key = str(self.parse_value())
            nxt = self.peek()
            if nxt and nxt[0] == "eq":
                self.consume()
                result[key] = self.parse_value()
        return result

    def parse_array(self) -> list[Any]:
        self.consume()  # @(
        items: list[Any] = []
        while True:
            tok = self.peek()
            if tok is None:
                break
            if tok[0] == "rparen":
                self.consume()
                break
            if tok[0] in ("semi", "comma"):
                self.consume()
                continue
            items.append(self.parse_value())
        return items


def _infer_layer(name: str, root: str) -> str:
    if name in MODULE_LAYER_MAP:
        return MODULE_LAYER_MAP[name]
    norm = root.replace("\\", "/")
    if "/Programs/" in norm or norm.startswith("Engine/Tests"):
        return "Tools"
    if norm.startswith("Projects/"):
        return "L7"
    if norm.startswith("Framework/Source/"):
        return "L6"
    if norm.startswith("Engine/Source/Runtime/"):
        return "L3"
    return "Tools"


def load_modules(repo_root: Path) -> list[ModuleInfo]:
    manifest_path = repo_root / "Scripts" / "Build" / "JetEngineModules.psd1"
    if not manifest_path.is_file():
        return []
    text = manifest_path.read_text(encoding="utf-8-sig", errors="replace")
    parsed = _Psd1Parser(_tokenize_psd1(text)).parse_value()
    if not isinstance(parsed, dict):
        return []
    raw_modules = parsed.get("Modules", [])
    modules: list[ModuleInfo] = []
    for entry in raw_modules:
        if not isinstance(entry, dict) or not entry.get("Name"):
            continue
        name = str(entry["Name"])
        root = str(entry.get("Root", "")).replace("\\", "/").strip("/")
        modules.append(
            ModuleInfo(
                name=name,
                root=root,
                layer=_infer_layer(name, root),
                platforms=[str(x) for x in entry.get("Platforms", []) or []],
                public_roots=[str(x).replace("\\", "/").strip("/") for x in entry.get("PublicRoots", []) or []],
                private_roots=[str(x).replace("\\", "/").strip("/") for x in entry.get("PrivateRoots", []) or []],
                public_deps=[str(x) for x in entry.get("PublicDependencies", []) or []],
                private_deps=[str(x) for x in entry.get("PrivateDependencies", []) or []],
            )
        )
    return modules


# ---------------------------------------------------------------------------
# Symbol extraction: tree-sitter-cpp with stdlib fallback
# ---------------------------------------------------------------------------

def _clean_signature(raw: str, max_len: int = 140) -> str:
    cleaned = re.sub(r"\s+", " ", raw).strip()
    cleaned = re.sub(r"\s*\{.*$", "", cleaned).strip()
    cleaned = cleaned.rstrip(";").strip()
    if len(cleaned) > max_len:
        return cleaned[: max_len - 3].rstrip() + "..."
    return cleaned


def _node_text(node: Any, src: bytes) -> str:
    return src[node.start_byte : node.end_byte].decode("utf-8", errors="replace")


def _extract_declarator_name(node: Any, src: bytes) -> str:
    if node is None:
        return ""
    ntype = node.type
    if ntype in ("identifier", "field_identifier", "type_identifier", "destructor_name", "operator_name"):
        return _node_text(node, src).strip()
    if ntype == "qualified_identifier":
        return _node_text(node, src).strip()
    if ntype == "template_function":
        name_node = node.child_by_field_name("name")
        if name_node is not None:
            return _extract_declarator_name(name_node, src)
    decl = node.child_by_field_name("declarator")
    if decl is not None:
        return _extract_declarator_name(decl, src)
    for child in node.children:
        if child.type in (
            "function_declarator",
            "pointer_declarator",
            "reference_declarator",
            "parenthesized_declarator",
            "qualified_identifier",
            "destructor_name",
            "operator_name",
            "field_identifier",
            "identifier",
            "type_identifier",
        ):
            found = _extract_declarator_name(child, src)
            if found:
                return found
    return ""


def _has_function_declarator(node: Any) -> bool:
    if node is None:
        return False
    if node.type == "function_declarator":
        return True
    for child in node.children:
        if child.type in (
            "function_declarator",
            "pointer_declarator",
            "reference_declarator",
            "parenthesized_declarator",
            "init_declarator",
        ):
            if _has_function_declarator(child):
                return True
    return False


def _short_and_qualified(raw_name: str, scope: list[str]) -> tuple[str, str]:
    clean = re.sub(r"\s+", "", raw_name)
    if "::" in clean:
        short = clean.rsplit("::", 1)[-1]
        if clean.startswith("::"):
            qualified = clean.lstrip(":")
        elif scope:
            qualified = "::".join(scope) + "::" + clean
        else:
            qualified = clean
        return short or clean, qualified
    qualified = "::".join([*scope, clean]) if scope else clean
    return clean, qualified


_CALL_IGNORE_NAMES = {
    "if",
    "for",
    "while",
    "switch",
    "catch",
    "return",
    "sizeof",
    "alignof",
    "decltype",
    "static_cast",
    "dynamic_cast",
    "reinterpret_cast",
    "const_cast",
    "typeid",
    "noexcept",
    "static_assert",
    "new",
    "delete",
}
_VALID_IDENT_RE = re.compile(r"^~?[A-Za-z_][A-Za-z0-9_]*$")
_INCLUDE_RE = re.compile(r'^\s*#\s*include\s*"([^"]+)"')
_DOC_CONTRACT_RE = re.compile(r"//\s*@je-contract:\s*([^\s|]+)")
_DOC_ADR_RE = re.compile(r"@je-adr:\s*([0-9,\s]+)")
_FB_CALL_RE = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")


def _extract_callee_name_ts(fn_node: Any, src: bytes) -> str:
    cur = fn_node
    for _ in range(8):
        if cur is None:
            return ""
        t = cur.type
        if t == "field_expression":
            cur = cur.child_by_field_name("field")
            continue
        if t == "qualified_identifier":
            cur = cur.child_by_field_name("name")
            continue
        if t == "template_function":
            cur = cur.child_by_field_name("name")
            continue
        if t == "parenthesized_expression":
            named = [c for c in cur.children if c.is_named]
            cur = named[0] if named else None
            continue
        break
    if cur is None:
        return ""
    raw = _node_text(cur, src).strip()
    if "<" in raw:
        raw = raw.split("<", 1)[0].strip()
    if "::" in raw:
        raw = raw.rsplit("::", 1)[-1].strip()
    if raw and raw not in _CALL_IGNORE_NAMES and _VALID_IDENT_RE.match(raw):
        return raw
    return ""


def _extract_base_types_ts(base_clause: Any, src: bytes) -> list[tuple[str, int]]:
    bases: list[tuple[str, int]] = []
    for child in base_clause.children:
        if not child.is_named:
            continue
        if child.type in ("access_specifier", "virtual", "comment"):
            continue
        target = child
        if target.type == "template_type":
            name_n = target.child_by_field_name("name")
            if name_n is not None:
                target = name_n
        raw = _node_text(target, src).strip()
        if "<" in raw:
            raw = raw.split("<", 1)[0].strip()
        if "::" in raw:
            raw = raw.rsplit("::", 1)[-1].strip()
        if raw and raw not in ("public", "private", "protected", "virtual", "final") and _VALID_IDENT_RE.match(raw):
            bases.append((raw, child.start_point.row + 1))
    return bases


def _extract_calls_from_body_ts(body_node: Any, src: bytes, caller_qual: str) -> list[SymbolEdgeRecord]:
    edges: list[SymbolEdgeRecord] = []
    seen: set[tuple[str, str, int]] = set()
    stack = [body_node]
    while stack:
        cur = stack.pop()
        if cur.type == "call_expression":
            fn_node = cur.child_by_field_name("function")
            callee = _extract_callee_name_ts(fn_node, src)
            if callee:
                lno = cur.start_point.row + 1
                key = (caller_qual, callee, lno)
                if key not in seen:
                    seen.add(key)
                    edges.append(SymbolEdgeRecord(caller_qual, callee, "CALLS", lno))
        for ch in reversed(cur.children):
            stack.append(ch)
    return edges


def _extract_symbols_treesitter(src: bytes, parser: Any) -> tuple[list[SymbolRecord], list[SymbolEdgeRecord]]:
    tree = parser.parse(src)
    symbols: list[SymbolRecord] = []
    edges: list[SymbolEdgeRecord] = []

    def walk(node: Any, scope: list[str], in_class: bool, start_override: int | None = None) -> None:
        ntype = node.type

        if ntype == "template_declaration":
            t_start = node.start_point.row + 1
            for child in node.children:
                if child.type not in ("template", "template_parameter_list", "comment"):
                    walk(child, scope, in_class, start_override=t_start)
            return

        if ntype == "namespace_definition":
            name_node = node.child_by_field_name("name")
            ns_name = _node_text(name_node, src).strip() if name_node is not None else "(anonymous)"
            start_line = start_override or (node.start_point.row + 1)
            end_line = node.end_point.row + 1
            short, qualified = _short_and_qualified(ns_name, scope)
            symbols.append(
                SymbolRecord(
                    name=short,
                    qualified=qualified,
                    kind="namespace",
                    is_def=1,
                    start_line=start_line,
                    end_line=end_line,
                    signature=f"namespace {ns_name}",
                )
            )
            body = node.child_by_field_name("body")
            next_scope = scope if ns_name == "(anonymous)" else [*scope, ns_name]
            if body is not None:
                for child in body.children:
                    walk(child, next_scope, False)
            return

        if ntype in ("class_specifier", "struct_specifier"):
            kind = "class" if ntype == "class_specifier" else "struct"
            name_node = node.child_by_field_name("name")
            body = node.child_by_field_name("body")
            if name_node is not None:
                raw_name = _node_text(name_node, src).strip()
                short, qualified = _short_and_qualified(raw_name, scope)
                start_line = start_override or (node.start_point.row + 1)
                end_line = node.end_point.row + 1
                header_end = body.start_byte if body is not None else node.end_byte
                sig = _clean_signature(src[node.start_byte : header_end].decode("utf-8", errors="replace"))
                symbols.append(
                    SymbolRecord(
                        name=short,
                        qualified=qualified,
                        kind=kind,
                        is_def=1 if body is not None else 0,
                        start_line=start_line,
                        end_line=end_line,
                        signature=sig or f"{kind} {raw_name}",
                    )
                )
                for child in node.children:
                    if child.type == "base_class_clause":
                        for base_name, base_line in _extract_base_types_ts(child, src):
                            edges.append(SymbolEdgeRecord(qualified, base_name, "INHERITS", base_line))
                if body is not None:
                    next_scope = [*scope, raw_name]
                    for child in body.children:
                        walk(child, next_scope, True)
            elif body is not None:
                for child in body.children:
                    walk(child, scope, True)
            return

        if ntype == "enum_specifier":
            name_node = node.child_by_field_name("name")
            body = node.child_by_field_name("body")
            if name_node is not None:
                raw_name = _node_text(name_node, src).strip()
                short, qualified = _short_and_qualified(raw_name, scope)
                start_line = start_override or (node.start_point.row + 1)
                end_line = node.end_point.row + 1
                header_end = body.start_byte if body is not None else node.end_byte
                sig = _clean_signature(src[node.start_byte : header_end].decode("utf-8", errors="replace"))
                symbols.append(
                    SymbolRecord(
                        name=short,
                        qualified=qualified,
                        kind="enum",
                        is_def=1 if body is not None else 0,
                        start_line=start_line,
                        end_line=end_line,
                        signature=sig or f"enum {raw_name}",
                    )
                )
            return

        if ntype == "function_definition":
            decl_node = node.child_by_field_name("declarator")
            body_node = node.child_by_field_name("body")
            raw_name = _extract_declarator_name(decl_node, src)
            if raw_name:
                short, qualified = _short_and_qualified(raw_name, scope)
                start_line = start_override or (node.start_point.row + 1)
                end_line = node.end_point.row + 1
                header_end = body_node.start_byte if body_node is not None else node.end_byte
                sig = _clean_signature(src[node.start_byte : header_end].decode("utf-8", errors="replace"))
                kind = "method" if (in_class or "::" in raw_name) else "function"
                symbols.append(
                    SymbolRecord(
                        name=short,
                        qualified=qualified,
                        kind=kind,
                        is_def=1,
                        start_line=start_line,
                        end_line=end_line,
                        signature=sig,
                    )
                )
                if body_node is not None:
                    edges.extend(_extract_calls_from_body_ts(body_node, src, qualified))
            return

        if ntype in ("declaration", "field_declaration"):
            # Nested class/struct/enum declarations inside declaration/field_declaration
            type_node = node.child_by_field_name("type")
            if type_node is not None and type_node.type in (
                "class_specifier",
                "struct_specifier",
                "enum_specifier",
            ):
                walk(type_node, scope, in_class, start_override=start_override)
            # Function / method prototypes (excluding variable declarations)
            decl_node = node.child_by_field_name("declarator")
            if _has_function_declarator(decl_node):
                raw_name = _extract_declarator_name(decl_node, src)
                if raw_name:
                    short, qualified = _short_and_qualified(raw_name, scope)
                    start_line = start_override or (node.start_point.row + 1)
                    end_line = node.end_point.row + 1
                    sig = _clean_signature(_node_text(node, src))
                    kind = "method" if (in_class or "::" in raw_name) else "function"
                    symbols.append(
                        SymbolRecord(
                            name=short,
                            qualified=qualified,
                            kind=kind,
                            is_def=0,
                            start_line=start_line,
                            end_line=end_line,
                            signature=sig,
                        )
                    )
            return

        if ntype == "alias_declaration":
            name_node = node.child_by_field_name("name")
            if name_node is not None:
                raw_name = _node_text(name_node, src).strip()
                short, qualified = _short_and_qualified(raw_name, scope)
                symbols.append(
                    SymbolRecord(
                        name=short,
                        qualified=qualified,
                        kind="using",
                        is_def=1,
                        start_line=start_override or (node.start_point.row + 1),
                        end_line=node.end_point.row + 1,
                        signature=_clean_signature(_node_text(node, src)),
                    )
                )
            return

        if ntype == "type_definition":
            decl_node = node.child_by_field_name("declarator")
            raw_name = _extract_declarator_name(decl_node, src)
            if raw_name:
                short, qualified = _short_and_qualified(raw_name, scope)
                symbols.append(
                    SymbolRecord(
                        name=short,
                        qualified=qualified,
                        kind="typedef",
                        is_def=1,
                        start_line=start_override or (node.start_point.row + 1),
                        end_line=node.end_point.row + 1,
                        signature=_clean_signature(_node_text(node, src)),
                    )
                )
            return

        # Container nodes to descend into
        if ntype in (
            "translation_unit",
            "declaration_list",
            "field_declaration_list",
            "linkage_specification",
            "preproc_if",
            "preproc_ifdef",
            "preproc_else",
            "preproc_elif",
            "preproc_elifdef",
        ):
            for child in node.children:
                walk(child, scope, in_class)

    walk(tree.root_node, [], False)
    return symbols, edges


# ---------------------------------------------------------------------------
# Stdlib fallback parser (brace-depth scanner + signature regex)
# ---------------------------------------------------------------------------

_FB_NAMESPACE_RE = re.compile(r"^\s*namespace(?:\s+([A-Za-z_][A-Za-z0-9_:]*))?\s*\{")
_FB_TYPE_RE = re.compile(
    r"^\s*(?:template\s*<[^>]*>\s*)?(class|struct)\s+(?:[A-Z0-9_]+\s+)?([A-Za-z_][A-Za-z0-9_:]*)\b"
)
_FB_ENUM_RE = re.compile(r"^\s*enum(?:\s+(?:class|struct))?\s+([A-Za-z_][A-Za-z0-9_:]*)\b")
_FB_USING_RE = re.compile(r"^\s*using\s+([A-Za-z_][A-Za-z0-9_]*)\s*=")
_FB_TYPEDEF_RE = re.compile(r"^\s*typedef\b.+\b([A-Za-z_][A-Za-z0-9_]*)\s*;")
_FB_FUNC_RE = re.compile(
    r"^\s*(?:(?:static|inline|virtual|explicit|constexpr|consteval|extern|friend|nodiscard|\[\[[^\]]+\]\])\s+)*"
    r"(?:[\w:<>,*&~\s]+?\s+)?(~?[A-Za-z_][A-Za-z0-9_:]*|operator\s*[^\s(]+)\s*\(([^;{}]*)\)"
    r"\s*(?:const|noexcept(?:\([^)]*\))?|override|final|=\s*(?:0|default|delete))*\s*([;{]|:\s*[A-Za-z_])"
)
_FB_CONTROL_KEYWORDS = {"if", "for", "while", "switch", "catch", "return", "sizeof", "alignof", "decltype"}


def _strip_comments_preserve_lines(text: str) -> str:
    out: list[str] = []
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if ch == "/" and nxt == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif ch == "/" and nxt == "*":
            i += 2
            while i < n:
                if text[i] == "*" and i + 1 < n and text[i + 1] == "/":
                    i += 2
                    break
                if text[i] == "\n":
                    out.append("\n")
                i += 1
        elif ch in ('"', "'"):
            quote = ch
            out.append(ch)
            i += 1
            while i < n:
                c = text[i]
                if c == "\\" and i + 1 < n:
                    out.append("  ")
                    i += 2
                    continue
                if c == quote:
                    out.append(c)
                    i += 1
                    break
                out.append("\n" if c == "\n" else " ")
                i += 1
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def _find_matching_brace_line(lines: list[str], start_idx: int) -> int:
    depth = 0
    started = False
    for idx in range(start_idx, len(lines)):
        for ch in lines[idx]:
            if ch == "{":
                depth += 1
                started = True
            elif ch == "}":
                depth -= 1
                if started and depth == 0:
                    return idx + 1
    return start_idx + 1


def _split_top_level_commas(text: str) -> list[str]:
    parts: list[str] = []
    cur: list[str] = []
    angle = 0
    for ch in text:
        if ch == "<":
            angle += 1
        elif ch == ">":
            angle = max(0, angle - 1)
        elif ch == "," and angle == 0:
            parts.append("".join(cur))
            cur = []
            continue
        cur.append(ch)
    if cur:
        parts.append("".join(cur))
    return parts


def _extract_fallback_bases(header_tail: str) -> list[str]:
    # Strip trailing '{' and anything after it
    if "{" in header_tail:
        header_tail = header_tail.split("{", 1)[0]
    # Find single ':' inheritance introducer (not '::')
    idx = 0
    colon_pos = -1
    n = len(header_tail)
    while idx < n:
        if header_tail[idx] == ":":
            if idx + 1 < n and header_tail[idx + 1] == ":":
                idx += 2
                continue
            colon_pos = idx
            break
        idx += 1
    if colon_pos == -1:
        return []
    bases_str = header_tail[colon_pos + 1 :]
    result: list[str] = []
    for part in _split_top_level_commas(bases_str):
        cleaned = re.sub(r"\b(public|private|protected|virtual|final)\b", " ", part).strip()
        if "<" in cleaned:
            cleaned = cleaned.split("<", 1)[0].strip()
        if "::" in cleaned:
            cleaned = cleaned.rsplit("::", 1)[-1].strip()
        if cleaned and _VALID_IDENT_RE.match(cleaned):
            result.append(cleaned)
    return result


def _strip_comments_keep_strings(text: str) -> str:
    out: list[str] = []
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if ch == "/" and nxt == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif ch == "/" and nxt == "*":
            i += 2
            while i < n:
                if text[i] == "*" and i + 1 < n and text[i + 1] == "/":
                    i += 2
                    break
                if text[i] == "\n":
                    out.append("\n")
                i += 1
        elif ch in ('"', "'"):
            quote = ch
            out.append(ch)
            i += 1
            while i < n:
                c = text[i]
                out.append(c)
                if c == "\\" and i + 1 < n:
                    out.append(text[i + 1])
                    i += 2
                    continue
                i += 1
                if c == quote:
                    break
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def _extract_doc_links(text: str) -> list[DocLinkRecord]:
    links: list[DocLinkRecord] = []
    seen: set[tuple[str, str]] = set()
    for line in text.splitlines()[:25]:
        for m in _DOC_CONTRACT_RE.finditer(line):
            target = m.group(1).strip()
            if target and ("CONTRACT", target) not in seen:
                seen.add(("CONTRACT", target))
                links.append(DocLinkRecord("CONTRACT", target))
        for m in _DOC_ADR_RE.finditer(line):
            for code in re.findall(r"\b(\d{4})\b", m.group(1)):
                if ("ADR", code) not in seen:
                    seen.add(("ADR", code))
                    links.append(DocLinkRecord("ADR", code))
    return links


def _extract_file_includes(
    text: str,
    src_file: str,
    disk_file_module: dict[str, str],
    disk_file_lower: dict[str, str],
    include_root_map: dict[str, tuple[str, str]],
) -> list[FileIncludeRecord]:
    cleaned = _strip_comments_keep_strings(text)
    src_dir = posixpath.dirname(src_file)
    records: list[FileIncludeRecord] = []
    for idx, line in enumerate(cleaned.splitlines(), 1):
        m = _INCLUDE_RE.match(line)
        if not m:
            continue
        raw_inc = m.group(1).strip().replace("\\", "/")
        dst_file: str | None = None
        dst_module: str | None = None

        # 1. Relative to source file's directory
        if src_dir:
            rel_cand = posixpath.normpath(posixpath.join(src_dir, raw_inc))
        else:
            rel_cand = posixpath.normpath(raw_inc)
        if rel_cand in disk_file_module:
            dst_file = rel_cand
            dst_module = disk_file_module[rel_cand]
        elif rel_cand.lower() in disk_file_lower:
            dst_file = disk_file_lower[rel_cand.lower()]
            dst_module = disk_file_module[dst_file]
        # 2. Match against PublicRoots / PrivateRoots map
        elif raw_inc.lower() in include_root_map:
            dst_file, dst_module = include_root_map[raw_inc.lower()]
        # 3. Direct repo-relative path
        elif raw_inc in disk_file_module:
            dst_file = raw_inc
            dst_module = disk_file_module[raw_inc]
        elif raw_inc.lower() in disk_file_lower:
            dst_file = disk_file_lower[raw_inc.lower()]
            dst_module = disk_file_module[dst_file]

        records.append(FileIncludeRecord(raw_inc, dst_file, dst_module, idx))
    return records


def _extract_symbols_fallback(src: bytes) -> tuple[list[SymbolRecord], list[SymbolEdgeRecord]]:
    text = src.decode("utf-8", errors="replace")
    raw_lines = text.splitlines()
    clean_lines = _strip_comments_preserve_lines(text).splitlines()
    if len(clean_lines) < len(raw_lines):
        clean_lines.extend([""] * (len(raw_lines) - len(clean_lines)))

    symbols: list[SymbolRecord] = []
    edges: list[SymbolEdgeRecord] = []
    seen_calls: set[tuple[str, str, int]] = set()
    brace_depth = 0
    # Stack of (close_depth, kind, scope_name)
    scope_stack: list[tuple[int, str, str]] = []
    func_end_depth: int | None = None
    current_func_qual: str | None = None

    for idx, line in enumerate(clean_lines):
        lineno = idx + 1
        stripped = line.strip()
        cur_scope = [name for _, _, name in scope_stack if name and name != "(anonymous)"]
        in_class = any(k in ("class", "struct") for _, k, _ in scope_stack)
        in_function = func_end_depth is not None

        if stripped and not stripped.startswith("#") and not in_function:
            m_ns = _FB_NAMESPACE_RE.match(line)
            m_type = _FB_TYPE_RE.match(line)
            m_enum = _FB_ENUM_RE.match(line)
            m_using = _FB_USING_RE.match(line)
            m_typedef = _FB_TYPEDEF_RE.match(line)

            if m_ns:
                ns_name = m_ns.group(1) or "(anonymous)"
                end_line = _find_matching_brace_line(clean_lines, idx)
                short, qualified = _short_and_qualified(ns_name, cur_scope)
                symbols.append(
                    SymbolRecord(short, qualified, "namespace", 1, lineno, end_line, f"namespace {ns_name}")
                )
                scope_stack.append((brace_depth, "namespace", ns_name))
            elif m_type and not stripped.endswith(";") and ("{" in line or (idx + 1 < len(clean_lines) and "{" in clean_lines[idx + 1])):
                kind, raw_name = m_type.group(1), m_type.group(2)
                end_line = _find_matching_brace_line(clean_lines, idx)
                short, qualified = _short_and_qualified(raw_name, cur_scope)
                symbols.append(
                    SymbolRecord(short, qualified, kind, 1, lineno, end_line, _clean_signature(raw_lines[idx]))
                )
                tail = line[m_type.end() :]
                if "{" not in tail and idx + 1 < len(clean_lines):
                    tail = tail + " " + clean_lines[idx + 1]
                for base_name in _extract_fallback_bases(tail):
                    edges.append(SymbolEdgeRecord(qualified, base_name, "INHERITS", lineno))
                scope_stack.append((brace_depth, kind, raw_name))
            elif m_enum:
                raw_name = m_enum.group(1)
                is_def = 1 if ("{" in line or (idx + 1 < len(clean_lines) and "{" in clean_lines[idx + 1])) else 0
                end_line = _find_matching_brace_line(clean_lines, idx) if is_def else lineno
                short, qualified = _short_and_qualified(raw_name, cur_scope)
                symbols.append(
                    SymbolRecord(short, qualified, "enum", is_def, lineno, end_line, _clean_signature(raw_lines[idx]))
                )
            elif m_using:
                raw_name = m_using.group(1)
                short, qualified = _short_and_qualified(raw_name, cur_scope)
                symbols.append(
                    SymbolRecord(short, qualified, "using", 1, lineno, lineno, _clean_signature(raw_lines[idx]))
                )
            elif m_typedef:
                raw_name = m_typedef.group(1)
                short, qualified = _short_and_qualified(raw_name, cur_scope)
                symbols.append(
                    SymbolRecord(short, qualified, "typedef", 1, lineno, lineno, _clean_signature(raw_lines[idx]))
                )
            else:
                # Try matching single-line or 2-line function signature
                probe = line
                probe_raw = raw_lines[idx]
                if "(" in line and ")" in line and "{" not in line and ";" not in line and idx + 1 < len(clean_lines):
                    nxt = clean_lines[idx + 1].strip()
                    if nxt.startswith("{") or nxt.startswith(":"):
                        probe = line + " " + nxt
                m_fn = _FB_FUNC_RE.match(probe)
                if m_fn:
                    raw_name = m_fn.group(1).strip()
                    short_check = raw_name.rsplit("::", 1)[-1]
                    if short_check not in _FB_CONTROL_KEYWORDS and not short_check.startswith("static_assert"):
                        trailer = m_fn.group(3).strip()
                        is_def = 1 if trailer != ";" else 0
                        end_line = _find_matching_brace_line(clean_lines, idx) if is_def else lineno
                        short, qualified = _short_and_qualified(raw_name, cur_scope)
                        kind = "method" if (in_class or "::" in raw_name) else "function"
                        symbols.append(
                            SymbolRecord(
                                short,
                                qualified,
                                kind,
                                is_def,
                                lineno,
                                end_line,
                                _clean_signature(probe_raw),
                            )
                        )
                        if is_def and end_line > lineno:
                            func_end_depth = brace_depth
                            current_func_qual = qualified
        elif in_function and current_func_qual and stripped and not stripped.startswith("#"):
            for m_call in _FB_CALL_RE.finditer(line):
                callee = m_call.group(1)
                if callee not in _CALL_IGNORE_NAMES and callee not in _FB_CONTROL_KEYWORDS:
                    key = (current_func_qual, callee, lineno)
                    if key not in seen_calls:
                        seen_calls.add(key)
                        edges.append(SymbolEdgeRecord(current_func_qual, callee, "CALLS", lineno))

        for ch in line:
            if ch == "{":
                brace_depth += 1
            elif ch == "}":
                brace_depth = max(0, brace_depth - 1)
                if func_end_depth is not None and brace_depth <= func_end_depth:
                    func_end_depth = None
                    current_func_qual = None
                while scope_stack and brace_depth <= scope_stack[-1][0]:
                    scope_stack.pop()

    return symbols, edges


class SymbolParser:
    def __init__(self, force_fallback: bool = False) -> None:
        global _FALLBACK_WARNED
        self.mode = "fallback"
        self._ts_parser: Any = None
        if not force_fallback and os.environ.get("JE_QUERY_FORCE_FALLBACK") != "1":
            try:
                import tree_sitter  # type: ignore
                import tree_sitter_cpp  # type: ignore

                lang = tree_sitter.Language(tree_sitter_cpp.language())
                self._ts_parser = tree_sitter.Parser(lang)
                self.mode = "tree-sitter"
            except Exception:
                self._ts_parser = None
                self.mode = "fallback"
        if self.mode == "fallback" and not _FALLBACK_WARNED:
            sys.stderr.write("[je-query] tree-sitter-cpp unavailable; using stdlib fallback\n")
            _FALLBACK_WARNED = True

    def parse_with_edges(self, src: bytes) -> tuple[list[SymbolRecord], list[SymbolEdgeRecord]]:
        if self._ts_parser is not None:
            return _extract_symbols_treesitter(src, self._ts_parser)
        return _extract_symbols_fallback(src)

    def parse(self, src: bytes) -> list[SymbolRecord]:
        return self.parse_with_edges(src)[0]


# ---------------------------------------------------------------------------
# Incremental SQLite Index
# ---------------------------------------------------------------------------

SCHEMA_SQL = """
PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS meta (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS files (
    path       TEXT PRIMARY KEY,
    module     TEXT NOT NULL,
    layer      TEXT NOT NULL,
    visibility TEXT NOT NULL,
    mtime_ns   INTEGER NOT NULL,
    size_bytes INTEGER NOT NULL,
    line_count INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS symbols (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    file_path  TEXT NOT NULL REFERENCES files(path) ON DELETE CASCADE,
    name       TEXT NOT NULL,
    qualified  TEXT NOT NULL,
    kind       TEXT NOT NULL,
    is_def     INTEGER NOT NULL,
    start_line INTEGER NOT NULL,
    end_line   INTEGER NOT NULL,
    signature  TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_symbols_name ON symbols(name COLLATE NOCASE);
CREATE INDEX IF NOT EXISTS idx_symbols_file ON symbols(file_path);

CREATE TABLE IF NOT EXISTS file_includes (
    src_file    TEXT NOT NULL REFERENCES files(path) ON DELETE CASCADE,
    raw_include TEXT NOT NULL,
    dst_file    TEXT,
    dst_module  TEXT,
    line        INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_file_includes_src ON file_includes(src_file);
CREATE INDEX IF NOT EXISTS idx_file_includes_dst ON file_includes(dst_file);

CREATE TABLE IF NOT EXISTS symbol_edges (
    src_file  TEXT NOT NULL REFERENCES files(path) ON DELETE CASCADE,
    src_qual  TEXT NOT NULL,
    dst_name  TEXT NOT NULL,
    edge_kind TEXT NOT NULL,
    line      INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_symbol_edges_src ON symbol_edges(src_qual);
CREATE INDEX IF NOT EXISTS idx_symbol_edges_dst ON symbol_edges(dst_name, edge_kind);

CREATE TABLE IF NOT EXISTS doc_links (
    file_path  TEXT NOT NULL REFERENCES files(path) ON DELETE CASCADE,
    link_kind  TEXT NOT NULL,
    target_doc TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_doc_links_file ON doc_links(file_path);

CREATE VIRTUAL TABLE IF NOT EXISTS symbols_fts USING fts5(
    name,
    qualified,
    signature,
    file_path,
    tokenize=unicode61
);
"""


def _classify_visibility(rel_posix: str, mod: ModuleInfo) -> str:
    for pub in mod.public_roots:
        if rel_posix == pub or rel_posix.startswith(pub + "/"):
            return "Public"
    for priv in mod.private_roots:
        if rel_posix == priv or rel_posix.startswith(priv + "/"):
            return "Private"
    if "/Tests/" in f"/{rel_posix}" or mod.name == "TestSupport":
        return "Tests"
    return "Tools"


def _discover_source_files(repo_root: Path, modules: list[ModuleInfo]) -> list[tuple[str, Path, ModuleInfo, str]]:
    """Discover all C/C++ files under active module roots."""
    modules_by_root = sorted((m for m in modules if m.root), key=lambda m: len(m.root), reverse=True)
    discovered: dict[str, tuple[Path, ModuleInfo, str]] = {}

    for mod in modules_by_root:
        root_dir = repo_root / mod.root
        if not root_dir.is_dir():
            continue
        for dirpath, dirnames, filenames in os.walk(root_dir):
            dirnames[:] = [d for d in dirnames if d not in SKIP_DIR_NAMES]
            for fname in filenames:
                ext = os.path.splitext(fname)[1].lower()
                if ext not in CPP_EXTENSIONS:
                    continue
                full_path = Path(dirpath) / fname
                rel_posix = full_path.relative_to(repo_root).as_posix()
                if rel_posix in discovered:
                    continue
                # Assign to most specific module root
                owner = mod
                for candidate in modules_by_root:
                    if rel_posix == candidate.root or rel_posix.startswith(candidate.root + "/"):
                        owner = candidate
                        break
                vis = _classify_visibility(rel_posix, owner)
                discovered[rel_posix] = (full_path, owner, vis)

    return [(k, v[0], v[1], v[2]) for k, v in sorted(discovered.items())]


def open_db(db_path: Path) -> sqlite3.Connection:
    db_path.parent.mkdir(parents=True, exist_ok=True)
    conn = sqlite3.connect(str(db_path))
    conn.row_factory = sqlite3.Row
    has_meta = conn.execute(
        "SELECT 1 FROM sqlite_master WHERE type='table' AND name='meta'"
    ).fetchone()
    if has_meta is not None:
        ver_row = conn.execute("SELECT value FROM meta WHERE key='schema_version'").fetchone()
        if ver_row is None or ver_row["value"] != SCHEMA_VERSION:
            conn.executescript(
                """
                PRAGMA foreign_keys = OFF;
                DROP TABLE IF EXISTS symbols_fts;
                DROP TABLE IF EXISTS doc_links;
                DROP TABLE IF EXISTS symbol_edges;
                DROP TABLE IF EXISTS file_includes;
                DROP TABLE IF EXISTS symbols;
                DROP TABLE IF EXISTS files;
                DROP TABLE IF EXISTS meta;
                PRAGMA foreign_keys = ON;
                """
            )
    conn.executescript(SCHEMA_SQL)
    return conn


def _build_include_resolution_maps(
    disk_files: list[tuple[str, Path, ModuleInfo, str]],
    modules: list[ModuleInfo],
) -> tuple[dict[str, str], dict[str, str], dict[str, tuple[str, str]]]:
    disk_file_module: dict[str, str] = {}
    disk_file_lower: dict[str, str] = {}
    include_root_map: dict[str, tuple[str, str]] = {}

    all_roots: list[tuple[str, str]] = []
    for mod in modules:
        for r in mod.public_roots:
            rn = r.strip("/").replace("\\", "/")
            if rn:
                all_roots.append((rn, mod.name))
        for r in mod.private_roots:
            rn = r.strip("/").replace("\\", "/")
            if rn:
                all_roots.append((rn, mod.name))
    # Sort longest root first so most specific root wins
    all_roots.sort(key=lambda x: len(x[0]), reverse=True)

    for rel, _, mod, _ in disk_files:
        disk_file_module[rel] = mod.name
        disk_file_lower[rel.lower()] = rel
        for root_prefix, _ in all_roots:
            if rel.startswith(root_prefix + "/"):
                sub = rel[len(root_prefix) + 1 :]
                sub_low = sub.lower()
                if sub_low not in include_root_map:
                    include_root_map[sub_low] = (rel, mod.name)
                break

    return disk_file_module, disk_file_lower, include_root_map


def sync_index(
    conn: sqlite3.Connection,
    repo_root: Path,
    modules: list[ModuleInfo],
    parser: SymbolParser,
) -> dict[str, int]:
    meta_rows = dict(conn.execute("SELECT key, value FROM meta").fetchall())
    force_rebuild = (
        meta_rows.get("schema_version") != SCHEMA_VERSION
        or meta_rows.get("parser_mode") != parser.mode
    )

    if force_rebuild:
        with conn:
            conn.execute("DELETE FROM symbols_fts")
            conn.execute("DELETE FROM doc_links")
            conn.execute("DELETE FROM symbol_edges")
            conn.execute("DELETE FROM file_includes")
            conn.execute("DELETE FROM symbols")
            conn.execute("DELETE FROM files")
            conn.execute("INSERT OR REPLACE INTO meta(key, value) VALUES('schema_version', ?)", (SCHEMA_VERSION,))
            conn.execute("INSERT OR REPLACE INTO meta(key, value) VALUES('parser_mode', ?)", (parser.mode,))

    existing: dict[str, tuple[int, int, str, str, str]] = {
        row["path"]: (row["mtime_ns"], row["size_bytes"], row["module"], row["layer"], row["visibility"])
        for row in conn.execute("SELECT path, mtime_ns, size_bytes, module, layer, visibility FROM files")
    }

    disk_files = _discover_source_files(repo_root, modules)
    disk_paths = {rel for rel, _, _, _ in disk_files}
    deleted_paths = [p for p in existing if p not in disk_paths]

    to_index: list[tuple[str, Path, ModuleInfo, str, int, int]] = []
    for rel, full_path, mod, vis in disk_files:
        try:
            st = full_path.stat()
        except OSError:
            continue
        prev = existing.get(rel)
        if prev is None or prev != (st.st_mtime_ns, st.st_size, mod.name, mod.layer, vis):
            to_index.append((rel, full_path, mod, vis, st.st_mtime_ns, st.st_size))

    if deleted_paths or to_index:
        disk_file_module, disk_file_lower, include_root_map = _build_include_resolution_maps(disk_files, modules)
        with conn:
            if deleted_paths:
                conn.executemany("DELETE FROM symbols_fts WHERE file_path = ?", [(p,) for p in deleted_paths])
                conn.executemany("DELETE FROM files WHERE path = ?", [(p,) for p in deleted_paths])
            for rel, full_path, mod, vis, mtime_ns, size_bytes in to_index:
                try:
                    raw = full_path.read_bytes()
                except OSError:
                    continue
                line_count = raw.count(b"\n") + (1 if raw and not raw.endswith(b"\n") else 0)
                text = raw.decode("utf-8", errors="replace")
                symbols, sym_edges = parser.parse_with_edges(raw)
                includes = _extract_file_includes(text, rel, disk_file_module, disk_file_lower, include_root_map)
                doc_links = _extract_doc_links(text)

                conn.execute("DELETE FROM symbols_fts WHERE file_path = ?", (rel,))
                conn.execute("DELETE FROM symbols WHERE file_path = ?", (rel,))
                conn.execute("DELETE FROM file_includes WHERE src_file = ?", (rel,))
                conn.execute("DELETE FROM symbol_edges WHERE src_file = ?", (rel,))
                conn.execute("DELETE FROM doc_links WHERE file_path = ?", (rel,))
                conn.execute(
                    """
                    INSERT OR REPLACE INTO files(path, module, layer, visibility, mtime_ns, size_bytes, line_count)
                    VALUES (?, ?, ?, ?, ?, ?, ?)
                    """,
                    (rel, mod.name, mod.layer, vis, mtime_ns, size_bytes, line_count),
                )
                if symbols:
                    conn.executemany(
                        """
                        INSERT INTO symbols(file_path, name, qualified, kind, is_def, start_line, end_line, signature)
                        VALUES (?, ?, ?, ?, ?, ?, ?, ?)
                        """,
                        [
                            (rel, s.name, s.qualified, s.kind, s.is_def, s.start_line, s.end_line, s.signature)
                            for s in symbols
                        ],
                    )
                    conn.executemany(
                        """
                        INSERT INTO symbols_fts(name, qualified, signature, file_path)
                        VALUES (?, ?, ?, ?)
                        """,
                        [(s.name, s.qualified, s.signature, rel) for s in symbols],
                    )
                if includes:
                    conn.executemany(
                        """
                        INSERT INTO file_includes(src_file, raw_include, dst_file, dst_module, line)
                        VALUES (?, ?, ?, ?, ?)
                        """,
                        [(rel, inc.raw_include, inc.dst_file, inc.dst_module, inc.line) for inc in includes],
                    )
                if sym_edges:
                    conn.executemany(
                        """
                        INSERT INTO symbol_edges(src_file, src_qual, dst_name, edge_kind, line)
                        VALUES (?, ?, ?, ?, ?)
                        """,
                        [(rel, e.src_qual, e.dst_name, e.edge_kind, e.line) for e in sym_edges],
                    )
                if doc_links:
                    conn.executemany(
                        """
                        INSERT INTO doc_links(file_path, link_kind, target_doc)
                        VALUES (?, ?, ?)
                        """,
                        [(rel, dl.link_kind, dl.target_doc) for dl in doc_links],
                    )

    return {"indexed": len(to_index), "deleted": len(deleted_paths), "total": len(disk_files)}


# ---------------------------------------------------------------------------
# Output cap helpers
# ---------------------------------------------------------------------------

def enforce_text_cap(lines: list[str], max_chars: int, omitted_by_limit: int = 0) -> str:
    body_lines: list[str] = []
    used = 0
    omitted_by_chars = 0
    # Reserve space for truncation footer when max_chars is reasonable
    reserve = 72 if max_chars >= 120 else 0
    budget = max(0, max_chars - reserve)

    for idx, line in enumerate(lines):
        sep = 1 if body_lines else 0
        if used + sep + len(line) > budget and body_lines:
            omitted_by_chars = len(lines) - idx
            break
        if not body_lines and len(line) > budget and budget > 0:
            body_lines.append(line[:budget])
            omitted_by_chars = len(lines) - idx - 1
            break
        body_lines.append(line)
        used += sep + len(line)

    total_omitted = omitted_by_limit + omitted_by_chars
    if total_omitted > 0:
        footer = f"... (+{total_omitted} more, refine query or raise --limit)"
        body_lines.append(footer)
    result = "\n".join(body_lines)
    if len(result) > max_chars and omitted_by_chars == 0 and omitted_by_limit == 0:
        footer = "\n... (+1 more, refine query or raise --limit)"
        cut = max(0, max_chars - len(footer))
        result = result[:cut] + footer
    return result


def emit_json(payload: dict[str, Any], max_chars: int) -> str:
    text = json.dumps(payload, separators=(",", ":"), ensure_ascii=False)
    if len(text) <= max_chars:
        return text
    # Trim list fields progressively to fit --max-chars while preserving valid JSON
    trimmed = dict(payload)
    trimmed["truncated"] = True
    for key in (
        "items",
        "matches",
        "symbols",
        "files",
        "sections",
        "adrs",
        "modules",
        "fan_out",
        "fan_in",
        "impls",
        "callers",
        "neighborhood",
        "doc_links",
        "edges",
    ):
        val = trimmed.get(key)
        if isinstance(val, list) and val:
            orig_len = len(val)
            lo, hi = 0, orig_len
            best = 0
            while lo <= hi:
                mid = (lo + hi) // 2
                trimmed[key] = val[:mid]
                trimmed["omitted"] = orig_len - mid
                cand = json.dumps(trimmed, separators=(",", ":"), ensure_ascii=False)
                if len(cand) <= max_chars:
                    best = mid
                    lo = mid + 1
                else:
                    hi = mid - 1
            trimmed[key] = val[:best]
            trimmed["omitted"] = orig_len - best
            text = json.dumps(trimmed, separators=(",", ":"), ensure_ascii=False)
            if len(text) <= max_chars:
                return text
    return text[:max_chars]


# ---------------------------------------------------------------------------
# Subcommand handlers
# ---------------------------------------------------------------------------

def cmd_map(conn: sqlite3.Connection, modules: list[ModuleInfo], args: argparse.Namespace) -> str:
    counts = {
        row["module"]: (row["file_count"], row["line_count"] or 0)
        for row in conn.execute(
            "SELECT module, COUNT(*) AS file_count, SUM(line_count) AS line_count FROM files GROUP BY module"
        )
    }
    by_layer: dict[str, list[ModuleInfo]] = {layer: [] for layer in LAYER_ORDER}
    for m in sorted(modules, key=lambda x: x.name):
        by_layer.setdefault(m.layer, []).append(m)

    if args.json:
        items = []
        for layer in LAYER_ORDER:
            for m in by_layer.get(layer, []):
                fc, lc = counts.get(m.name, (0, 0))
                items.append(
                    {
                        "layer": layer,
                        "name": m.name,
                        "root": m.root,
                        "files": fc,
                        "lines": lc,
                        "public_deps": m.public_deps,
                        "private_deps": m.private_deps,
                    }
                )
        return emit_json({"command": "map", "modules": items[: args.limit], "total": len(items)}, args.max_chars)

    lines: list[str] = ["JetEngine Module Map (from Scripts/Build/JetEngineModules.psd1)"]
    shown = 0
    total = sum(len(v) for v in by_layer.values())
    for layer in LAYER_ORDER:
        mods = by_layer.get(layer, [])
        if not mods:
            continue
        lines.append(f"[{layer}]")
        for m in mods:
            if shown >= args.limit:
                break
            fc, lc = counts.get(m.name, (0, 0))
            pub = ",".join(m.public_deps) if m.public_deps else "-"
            priv = ",".join(m.private_deps) if m.private_deps else "-"
            lines.append(f"  {m.name:<18} {fc:>3} files {lc:>6} lines | pub:[{pub}] priv:[{priv}]")
            shown += 1
        if shown >= args.limit:
            break
    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, total - shown))


def cmd_module(conn: sqlite3.Connection, modules: list[ModuleInfo], args: argparse.Namespace) -> str:
    query = args.name.lower()
    target = next((m for m in modules if m.name.lower() == query), None)
    if target is None:
        target = next((m for m in modules if query in m.name.lower()), None)
    if target is None:
        available = ", ".join(sorted(m.name for m in modules))
        raise SystemExit(f"[je-query] Module '{args.name}' not found. Available: {available}")

    reverse_deps = sorted(
        m.name for m in modules if target.name in m.public_deps or target.name in m.private_deps
    )
    rows = conn.execute(
        "SELECT path, visibility, line_count FROM files WHERE module = ? ORDER BY visibility, path",
        (target.name,),
    ).fetchall()

    if args.json:
        files_payload = [
            {"path": r["path"], "visibility": r["visibility"], "lines": r["line_count"]}
            for r in rows[: args.limit]
        ]
        return emit_json(
            {
                "command": "module",
                "name": target.name,
                "layer": target.layer,
                "root": target.root,
                "platforms": target.platforms,
                "public_deps": target.public_deps,
                "private_deps": target.private_deps,
                "reverse_deps": reverse_deps,
                "total_files": len(rows),
                "files": files_payload,
            },
            args.max_chars,
        )

    total_lines = sum(r["line_count"] for r in rows)
    lines = [
        f"Module: {target.name} ({target.layer})",
        f"Root: {target.root} | Platforms: {', '.join(target.platforms) or '-'}",
        f"PublicDeps:  {', '.join(target.public_deps) or '-'}",
        f"PrivateDeps: {', '.join(target.private_deps) or '-'}",
        f"ReverseDeps: {', '.join(reverse_deps) or '-'}",
        f"Files ({len(rows)} files, {total_lines} lines):",
    ]

    vis_order = ["Public", "Private", "Tests", "Tools"]
    grouped: dict[str, list[sqlite3.Row]] = {v: [] for v in vis_order}
    for r in rows:
        grouped.setdefault(r["visibility"], []).append(r)

    shown = 0
    for vis in vis_order:
        vrows = grouped.get(vis, [])
        if not vrows:
            continue
        lines.append(f"  [{vis}]")
        for r in vrows:
            if shown >= args.limit:
                break
            rel = r["path"]
            if rel.startswith(target.root + "/"):
                rel = rel[len(target.root) + 1 :]
            lines.append(f"    {rel} ({r['line_count']}L)")
            shown += 1
        if shown >= args.limit:
            break

    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, len(rows) - shown))


def cmd_cap(repo_root: Path, args: argparse.Namespace) -> str:
    keyword = args.keyword.strip().lower()
    tokens = [t for t in re.split(r"\s+", keyword) if t]

    def matches_text(text: str) -> bool:
        low = text.lower()
        return all(tok in low for tok in tokens)

    cap_path = repo_root / "Docs" / "Architecture" / "CAPABILITY-MAP.md"
    matched_sections: list[dict[str, str]] = []
    if cap_path.is_file():
        content = cap_path.read_text(encoding="utf-8-sig", errors="replace")
        raw_sections = re.split(r"(?m)^(?=## )", content)
        for sec in raw_sections:
            sec_stripped = sec.strip()
            if not sec_stripped.startswith("## "):
                continue
            if matches_text(sec_stripped):
                title = sec_stripped.splitlines()[0].lstrip("#").strip()
                matched_sections.append({"title": title, "body": sec_stripped})

    adr_path = repo_root / "Docs" / "Architecture" / "Decisions" / "README.md"
    matched_adrs: list[str] = []
    if adr_path.is_file():
        for line in adr_path.read_text(encoding="utf-8-sig", errors="replace").splitlines():
            s = line.strip()
            if s.startswith("|") and re.search(r"\[\d{4}\]\(", s):
                if matches_text(s):
                    matched_adrs.append(s)

    if args.json:
        return emit_json(
            {
                "command": "cap",
                "keyword": args.keyword,
                "sections": matched_sections[: args.limit],
                "adrs": matched_adrs[: args.limit],
            },
            args.max_chars,
        )

    lines: list[str] = []
    total_items = len(matched_sections) + len(matched_adrs)
    if total_items == 0:
        return f"No CAPABILITY-MAP sections or ADRs matched '{args.keyword}'."

    shown = 0
    if matched_sections:
        lines.append(f"=== CAPABILITY-MAP matches for '{args.keyword}' ===")
        for sec in matched_sections:
            if shown >= args.limit:
                break
            lines.extend(sec["body"].splitlines())
            lines.append("")
            shown += 1

    if matched_adrs and shown < args.limit:
        lines.append("=== Relevant ADRs (Docs/Architecture/Decisions/README.md) ===")
        for row in matched_adrs:
            if shown >= args.limit:
                break
            lines.append(row)
            shown += 1

    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, total_items - shown))


def _normalize_repo_rel(repo_root: Path, raw_path: str) -> tuple[str, Path]:
    p = Path(raw_path)
    if p.is_absolute():
        try:
            rel = p.resolve().relative_to(repo_root.resolve()).as_posix()
            return rel, p.resolve()
        except ValueError:
            return p.as_posix(), p
    rel = raw_path.replace("\\", "/").lstrip("./")
    return rel, (repo_root / rel)


def cmd_outline(
    conn: sqlite3.Connection,
    repo_root: Path,
    parser: SymbolParser,
    args: argparse.Namespace,
) -> str:
    rel, full_path = _normalize_repo_rel(repo_root, args.file)
    rows = conn.execute(
        """
        SELECT name, qualified, kind, is_def, start_line, end_line, signature
        FROM symbols
        WHERE file_path = ?
        ORDER BY start_line ASC, (end_line - start_line) DESC, id ASC
        """,
        (rel,),
    ).fetchall()

    symbols: list[SymbolRecord]
    if rows:
        symbols = [
            SymbolRecord(
                r["name"], r["qualified"], r["kind"], r["is_def"], r["start_line"], r["end_line"], r["signature"]
            )
            for r in rows
        ]
    elif full_path.is_file():
        symbols = parser.parse(full_path.read_bytes())
        symbols.sort(key=lambda s: (s.start_line, -(s.end_line - s.start_line)))
    else:
        raise SystemExit(f"[je-query] File not found: {rel}")

    # Compute nesting depth using enclosing [start_line, end_line] intervals
    stack: list[SymbolRecord] = []
    entries: list[tuple[int, SymbolRecord]] = []
    for sym in symbols:
        while stack and not (
            sym.start_line >= stack[-1].start_line
            and sym.end_line <= stack[-1].end_line
            and stack[-1].kind in ("namespace", "class", "struct")
            and (sym.start_line > stack[-1].start_line or sym.end_line < stack[-1].end_line)
        ):
            stack.pop()
        entries.append((len(stack), sym))
        if sym.kind in ("namespace", "class", "struct") and sym.is_def:
            stack.append(sym)

    if args.json:
        payload_syms = [
            {
                "depth": d,
                "kind": s.kind,
                "name": s.name,
                "qualified": s.qualified,
                "is_def": bool(s.is_def),
                "start_line": s.start_line,
                "end_line": s.end_line,
                "signature": s.signature,
            }
            for d, s in entries[: args.limit]
        ]
        return emit_json(
            {"command": "outline", "file": rel, "total": len(entries), "symbols": payload_syms},
            args.max_chars,
        )

    lines = [f"Outline: {rel} ({len(entries)} symbols)"]
    for depth, sym in entries[: args.limit]:
        indent = "  " * depth
        tag = "def" if sym.is_def else "decl"
        lines.append(f"{indent}[L{sym.start_line}-L{sym.end_line}] ({sym.kind}/{tag}) {sym.signature}")

    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, len(entries) - args.limit))


def cmd_sym(conn: sqlite3.Connection, args: argparse.Namespace) -> str:
    pattern = args.pattern.strip()
    has_wild = "*" in pattern or "?" in pattern
    like_pat = pattern.replace("*", "%").replace("?", "_") if has_wild else f"%{pattern}%"

    sql = """
    SELECT s.file_path, s.name, s.qualified, s.kind, s.is_def, s.start_line, s.end_line, s.signature, f.module
    FROM symbols s
    JOIN files f ON f.path = s.file_path
    WHERE (s.name LIKE ? COLLATE NOCASE OR s.qualified LIKE ? COLLATE NOCASE)
    """
    params: list[Any] = [like_pat, like_pat]
    if args.kind:
        sql += " AND LOWER(s.kind) = LOWER(?)"
        params.append(args.kind)
    if args.module:
        sql += " AND LOWER(f.module) = LOWER(?)"
        params.append(args.module)
    if args.defs_only:
        sql += " AND s.is_def = 1"

    rows = conn.execute(sql, params).fetchall()
    pat_low = pattern.lower()

    def rank_row(r: sqlite3.Row) -> tuple[int, int, int, str, int]:
        name_low = r["name"].lower()
        qual_low = r["qualified"].lower()
        if not has_wild:
            if name_low == pat_low:
                score = 0
            elif qual_low == pat_low:
                score = 1
            elif name_low.startswith(pat_low):
                score = 2
            elif pat_low in name_low:
                score = 3
            else:
                score = 4
        else:
            score = 0 if fnmatch.fnmatch(name_low, pat_low) else 1
        kind_prio = 0 if r["kind"] in ("class", "struct", "enum", "namespace", "using", "typedef") else 1
        return (score, -r["is_def"], kind_prio, r["file_path"], r["start_line"])

    ranked = sorted(rows, key=rank_row)

    if args.json:
        items = [
            {
                "file": r["file_path"],
                "module": r["module"],
                "name": r["name"],
                "qualified": r["qualified"],
                "kind": r["kind"],
                "is_def": bool(r["is_def"]),
                "start_line": r["start_line"],
                "end_line": r["end_line"],
                "signature": r["signature"],
            }
            for r in ranked[: args.limit]
        ]
        return emit_json(
            {"command": "sym", "pattern": pattern, "total": len(ranked), "symbols": items},
            args.max_chars,
        )

    if not ranked:
        return f"No symbols matched '{pattern}'."

    lines = []
    for r in ranked[: args.limit]:
        tag = "[def]" if r["is_def"] else "[decl]"
        lines.append(f"{tag} {r['file_path']}:{r['start_line']}-{r['end_line']}  {r['signature']}")

    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, len(ranked) - args.limit))


def _refs_python_fallback(
    repo_root: Path,
    targets: list[Path],
    pattern: str,
    fixed: bool,
    max_per_file: int = 5,
) -> list[tuple[str, int, int, str]]:
    regex = None if fixed else re.compile(pattern)
    matches: list[tuple[str, int, int, str]] = []
    for root in targets:
        files_iter: Iterable[Path]
        if root.is_file():
            files_iter = [root]
        else:
            files_iter = (
                Path(dp) / fn
                for dp, dns, fns in os.walk(root)
                for _ in [dns.__setitem__(slice(None), [d for d in dns if d not in SKIP_DIR_NAMES])]
                for fn in fns
            )
        for fp in files_iter:
            try:
                text = fp.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            rel = fp.resolve().relative_to(repo_root.resolve()).as_posix()
            count = 0
            for idx, line in enumerate(text.splitlines(), 1):
                if fixed:
                    col = line.find(pattern)
                    if col == -1:
                        continue
                    col += 1
                else:
                    assert regex is not None
                    m = regex.search(line)
                    if not m:
                        continue
                    col = m.start() + 1
                matches.append((rel, idx, col, line.strip()))
                count += 1
                if count >= max_per_file:
                    break
    return matches


def cmd_refs(repo_root: Path, modules: list[ModuleInfo], args: argparse.Namespace) -> str:
    search_targets: list[Path] = []
    if args.scope:
        mod = next((m for m in modules if m.name.lower() == args.scope.lower()), None)
        if mod is not None:
            search_targets = [repo_root / mod.root]
        else:
            _, p = _normalize_repo_rel(repo_root, args.scope)
            if not p.exists():
                raise SystemExit(f"[je-query] Scope not found: {args.scope}")
            search_targets = [p]
    else:
        for candidate in ("Engine/Source", "Engine/Tests", "Framework/Source", "Projects", "Tools", "Scripts", "Tests"):
            p = repo_root / candidate
            if p.exists():
                search_targets.append(p)
        if not search_targets:
            search_targets = [repo_root]

    rg_exe = shutil.which("rg")
    parsed_matches: list[tuple[str, int, int, str]] = []
    if rg_exe:
        cmd = [
            rg_exe,
            "--no-heading",
            "--line-number",
            "--column",
            "--max-count",
            "5",
            "--color",
            "never",
        ]
        if args.fixed:
            cmd.append("--fixed-strings")
        cmd.append("--")
        cmd.append(args.pattern)
        for t in search_targets:
            try:
                cmd.append(t.resolve().relative_to(repo_root.resolve()).as_posix())
            except ValueError:
                cmd.append(str(t))
        proc = subprocess.run(
            cmd,
            cwd=str(repo_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
        )
        if proc.returncode not in (0, 1):
            raise SystemExit(f"[je-query] rg failed ({proc.returncode}): {proc.stderr.strip()}")
        for raw_line in proc.stdout.splitlines():
            parts = raw_line.split(":", 3)
            if len(parts) < 4:
                continue
            fpath, lno, col, snippet = parts
            fpath_posix = fpath.replace("\\", "/")
            try:
                parsed_matches.append((fpath_posix, int(lno), int(col), snippet.strip()))
            except ValueError:
                continue
    else:
        parsed_matches = _refs_python_fallback(repo_root, search_targets, args.pattern, args.fixed)

    total_matches = len(parsed_matches)
    file_count = len({m[0] for m in parsed_matches})
    shown_matches = parsed_matches[: args.limit]

    if args.json:
        items = [
            {"file": f, "line": ln, "col": c, "text": txt[:120]}
            for f, ln, c, txt in shown_matches
        ]
        return emit_json(
            {
                "command": "refs",
                "pattern": args.pattern,
                "shown": len(shown_matches),
                "total": total_matches,
                "files": file_count,
                "matches": items,
            },
            args.max_chars,
        )

    lines = [f"Matches: {len(shown_matches)} shown / {total_matches} total across {file_count} files"]
    for fpath, lno, col, snippet in shown_matches:
        trimmed = snippet if len(snippet) <= 120 else snippet[:117].rstrip() + "..."
        lines.append(f"{fpath}:{lno}:{col}  {trimmed}")

    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, total_matches - len(shown_matches)))


def _resolve_file_in_db(conn: sqlite3.Connection, repo_root: Path, raw_target: str) -> str | None:
    rel, _ = _normalize_repo_rel(repo_root, raw_target)
    row = conn.execute("SELECT path FROM files WHERE LOWER(path) = LOWER(?)", (rel,)).fetchone()
    if row is not None:
        return row["path"]
    row = conn.execute(
        "SELECT path FROM files WHERE LOWER(path) LIKE LOWER(?) ORDER BY LENGTH(path) ASC LIMIT 1",
        (f"%/{rel}",),
    ).fetchone()
    if row is not None:
        return row["path"]
    return None


def cmd_deps(conn: sqlite3.Connection, repo_root: Path, modules: list[ModuleInfo], args: argparse.Namespace) -> str:
    target_raw = args.target.strip()
    mod = next((m for m in modules if m.name.lower() == target_raw.lower()), None)
    if mod is not None:
        fan_out_rows = conn.execute(
            """
            SELECT fi.dst_module AS module, COUNT(*) AS include_count, COUNT(DISTINCT fi.dst_file) AS file_count
            FROM file_includes fi
            JOIN files f ON f.path = fi.src_file
            WHERE f.module = ? AND fi.dst_module IS NOT NULL AND fi.dst_module != ?
            GROUP BY fi.dst_module
            ORDER BY include_count DESC, fi.dst_module ASC
            """,
            (mod.name, mod.name),
        ).fetchall()
        fan_in_rows = conn.execute(
            """
            SELECT f.module AS module, COUNT(*) AS include_count, COUNT(DISTINCT fi.src_file) AS file_count
            FROM file_includes fi
            JOIN files f ON f.path = fi.src_file
            WHERE fi.dst_module = ? AND f.module != ?
            GROUP BY f.module
            ORDER BY include_count DESC, f.module ASC
            """,
            (mod.name, mod.name),
        ).fetchall()

        fan_out = [
            {"module": r["module"], "includes": r["include_count"], "files": r["file_count"]}
            for r in fan_out_rows[: args.limit]
        ]
        fan_in = [
            {"module": r["module"], "includes": r["include_count"], "files": r["file_count"]}
            for r in fan_in_rows[: args.limit]
        ]
        if args.json:
            return emit_json(
                {
                    "command": "deps",
                    "kind": "module",
                    "target": mod.name,
                    "layer": mod.layer,
                    "declared_public_deps": mod.public_deps,
                    "declared_private_deps": mod.private_deps,
                    "fan_out": fan_out,
                    "fan_in": fan_in,
                },
                args.max_chars,
            )

        lines = [
            f"Dependencies for module {mod.name} ({mod.layer}):",
            f"  Declared PublicDeps:  {', '.join(mod.public_deps) or '-'}",
            f"  Declared PrivateDeps: {', '.join(mod.private_deps) or '-'}",
            f"Fan-out ({len(fan_out_rows)} modules included):",
        ]
        if not fan_out:
            lines.append("  (none)")
        for item in fan_out:
            lines.append(f"  -> {item['module']} ({item['includes']} includes, {item['files']} target files)")
        lines.append(f"Fan-in ({len(fan_in_rows)} modules including {mod.name}):")
        if not fan_in:
            lines.append("  (none)")
        for item in fan_in:
            lines.append(f"  <- {item['module']} ({item['includes']} includes, {item['files']} source files)")
        omitted = max(0, len(fan_out_rows) - len(fan_out)) + max(0, len(fan_in_rows) - len(fan_in))
        return enforce_text_cap(lines, args.max_chars, omitted_by_limit=omitted)

    file_path = _resolve_file_in_db(conn, repo_root, target_raw)
    if file_path is None:
        raise SystemExit(f"[je-query] Module or indexed file not found: {target_raw}")

    fan_out_rows = conn.execute(
        """
        SELECT raw_include, dst_file, dst_module, line
        FROM file_includes
        WHERE src_file = ?
        ORDER BY line ASC
        """,
        (file_path,),
    ).fetchall()
    fan_in_rows = conn.execute(
        """
        SELECT fi.src_file, f.module AS src_module, fi.line
        FROM file_includes fi
        JOIN files f ON f.path = fi.src_file
        WHERE fi.dst_file = ?
        ORDER BY fi.src_file ASC, fi.line ASC
        """,
        (file_path,),
    ).fetchall()

    fan_out = [
        {
            "raw_include": r["raw_include"],
            "dst_file": r["dst_file"],
            "dst_module": r["dst_module"],
            "line": r["line"],
        }
        for r in fan_out_rows[: args.limit]
    ]
    fan_in = [
        {"src_file": r["src_file"], "src_module": r["src_module"], "line": r["line"]}
        for r in fan_in_rows[: args.limit]
    ]
    if args.json:
        return emit_json(
            {
                "command": "deps",
                "kind": "file",
                "target": file_path,
                "fan_out": fan_out,
                "fan_in": fan_in,
            },
            args.max_chars,
        )

    lines = [f"Dependencies for file {file_path}:", f"Fan-out ({len(fan_out_rows)} includes):"]
    if not fan_out:
        lines.append("  (none)")
    for item in fan_out:
        resolved = item["dst_file"] or "(unresolved)"
        mod_tag = f" [{item['dst_module']}]" if item["dst_module"] else ""
        lines.append(f"  L{item['line']}: \"{item['raw_include']}\" -> {resolved}{mod_tag}")
    lines.append(f"Fan-in ({len(fan_in_rows)} includers):")
    if not fan_in:
        lines.append("  (none)")
    for item in fan_in:
        lines.append(f"  <- {item['src_file']}:{item['line']} [{item['src_module']}]")
    omitted = max(0, len(fan_out_rows) - len(fan_out)) + max(0, len(fan_in_rows) - len(fan_in))
    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=omitted)


def cmd_impls(conn: sqlite3.Connection, args: argparse.Namespace) -> str:
    raw_base = args.base_name.strip()
    short_base = raw_base.rsplit("::", 1)[-1]
    rows = conn.execute(
        """
        SELECT se.src_file, se.src_qual, se.line, f.module,
               s.start_line, s.end_line, s.signature, s.kind
        FROM symbol_edges se
        JOIN files f ON f.path = se.src_file
        LEFT JOIN symbols s
          ON s.file_path = se.src_file
         AND s.qualified = se.src_qual
         AND s.kind IN ('class', 'struct')
        WHERE se.edge_kind = 'INHERITS'
          AND LOWER(se.dst_name) = LOWER(?)
        ORDER BY se.src_file ASC, COALESCE(s.start_line, se.line) ASC
        """,
        (short_base,),
    ).fetchall()

    deduped: list[dict[str, Any]] = []
    seen: set[tuple[str, str]] = set()
    for r in rows:
        key = (r["src_file"], r["src_qual"])
        if key in seen:
            continue
        seen.add(key)
        start_l = r["start_line"] if r["start_line"] is not None else r["line"]
        end_l = r["end_line"] if r["end_line"] is not None else r["line"]
        sig = r["signature"] or r["src_qual"]
        deduped.append(
            {
                "file": r["src_file"],
                "module": r["module"],
                "qualified": r["src_qual"],
                "kind": r["kind"] or "class",
                "start_line": start_l,
                "end_line": end_l,
                "signature": sig,
            }
        )

    shown = deduped[: args.limit]
    if args.json:
        return emit_json(
            {"command": "impls", "base": short_base, "total": len(deduped), "impls": shown},
            args.max_chars,
        )

    if not deduped:
        return f"No implementations found inheriting from '{raw_base}'."

    lines = [f"Implementations of {short_base} ({len(deduped)} total):"]
    for item in shown:
        lines.append(
            f"  {item['file']}:{item['start_line']}-{item['end_line']} [{item['module']}] {item['signature']}"
        )
    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, len(deduped) - len(shown)))


def cmd_callers(conn: sqlite3.Connection, args: argparse.Namespace) -> str:
    raw_sym = args.symbol_name.strip()
    short_sym = raw_sym.rsplit("::", 1)[-1]
    rows = conn.execute(
        """
        SELECT se.src_file, se.src_qual, se.line, f.module
        FROM symbol_edges se
        JOIN files f ON f.path = se.src_file
        WHERE se.edge_kind = 'CALLS'
          AND LOWER(se.dst_name) = LOWER(?)
        ORDER BY se.src_file ASC, se.line ASC
        """,
        (short_sym,),
    ).fetchall()

    items = [
        {
            "file": r["src_file"],
            "module": r["module"],
            "caller": r["src_qual"],
            "line": r["line"],
        }
        for r in rows[: args.limit]
    ]
    if args.json:
        return emit_json(
            {"command": "callers", "symbol": short_sym, "total": len(rows), "callers": items},
            args.max_chars,
        )

    if not rows:
        return f"No callers found for '{raw_sym}'."

    lines = [f"Callers of {short_sym} ({len(rows)} total):"]
    for item in items:
        lines.append(f"  {item['file']}:{item['line']} [{item['module']}] {item['caller']}")
    return enforce_text_cap(lines, args.max_chars, omitted_by_limit=max(0, len(rows) - len(items)))


def _build_fts_query(query: str) -> str:
    tokens = re.findall(r"[A-Za-z0-9_:]+", query)
    if not tokens:
        return ""
    return " AND ".join(f'"{t}"' for t in tokens)


def cmd_pack(conn: sqlite3.Connection, modules: list[ModuleInfo], args: argparse.Namespace) -> str:
    query = args.query.strip()
    hops = max(0, min(args.hops, 4))
    budget = min(args.budget, args.max_chars) if args.max_chars != 4000 else args.budget
    mod_by_name = {m.name: m for m in modules}

    # Step A: Find top matching symbols (exact/substring + FTS5)
    like_pat = f"%{query}%"
    direct_rows = conn.execute(
        """
        SELECT s.file_path, s.name, s.qualified, s.kind, s.is_def, s.start_line, s.end_line, s.signature, f.module
        FROM symbols s
        JOIN files f ON f.path = s.file_path
        WHERE s.name LIKE ? COLLATE NOCASE OR s.qualified LIKE ? COLLATE NOCASE
        """,
        (like_pat, like_pat),
    ).fetchall()

    fts_rows: list[sqlite3.Row] = []
    fts_q = _build_fts_query(query)
    if fts_q:
        try:
            fts_rows = conn.execute(
                """
                SELECT s.file_path, s.name, s.qualified, s.kind, s.is_def, s.start_line, s.end_line, s.signature, f.module
                FROM symbols_fts fts
                JOIN symbols s ON s.file_path = fts.file_path AND s.qualified = fts.qualified AND s.name = fts.name
                JOIN files f ON f.path = s.file_path
                WHERE symbols_fts MATCH ?
                LIMIT 40
                """,
                (fts_q,),
            ).fetchall()
        except sqlite3.OperationalError:
            fts_rows = []

    q_low = query.lower()
    merged: dict[tuple[str, str, int], sqlite3.Row] = {}
    for r in (*direct_rows, *fts_rows):
        key = (r["file_path"], r["qualified"], r["start_line"])
        if key not in merged:
            merged[key] = r

    def _rank_pack_sym(r: sqlite3.Row) -> tuple[int, int, int, str, int]:
        nlow = r["name"].lower()
        qulow = r["qualified"].lower()
        if nlow == q_low:
            sc = 0
        elif qulow == q_low:
            sc = 1
        elif nlow.startswith(q_low):
            sc = 2
        elif q_low in nlow:
            sc = 3
        elif q_low in qulow:
            sc = 4
        else:
            sc = 5
        kind_prio = 0 if r["kind"] in ("class", "struct", "enum") else 1
        return (sc, -r["is_def"], kind_prio, r["file_path"], r["start_line"])

    primary_limit = min(args.limit, 10)
    primary_rows = sorted(merged.values(), key=_rank_pack_sym)[:primary_limit]
    primary_files = sorted({r["file_path"] for r in primary_rows})
    primary_modules = sorted({r["module"] for r in primary_rows})

    # Step B: Collect Module metadata + doc_links
    doc_links: list[dict[str, str]] = []
    seen_links: set[tuple[str, str]] = set()
    if primary_files:
        placeholders = ",".join("?" for _ in primary_files)
        for dl in conn.execute(
            f"SELECT file_path, link_kind, target_doc FROM doc_links WHERE file_path IN ({placeholders}) ORDER BY link_kind, target_doc",
            primary_files,
        ):
            k = (dl["link_kind"], dl["target_doc"])
            if k not in seen_links:
                seen_links.add(k)
                doc_links.append({"file": dl["file_path"], "kind": dl["link_kind"], "target": dl["target_doc"]})
    # Also include doc_links from matching stem headers or module Public headers if not already present
    if primary_modules:
        placeholders = ",".join("?" for _ in primary_modules)
        for dl in conn.execute(
            f"""
            SELECT d.file_path, d.link_kind, d.target_doc
            FROM doc_links d
            JOIN files f ON f.path = d.file_path
            WHERE f.module IN ({placeholders})
            ORDER BY d.link_kind, d.target_doc
            """,
            primary_modules,
        ):
            k = (dl["link_kind"], dl["target_doc"])
            if k not in seen_links:
                seen_links.add(k)
                doc_links.append({"file": dl["file_path"], "kind": dl["link_kind"], "target": dl["target_doc"]})

    # Step C: Expand 1..hops through symbol_edges and 1-hop file_includes
    inherits_edges: list[dict[str, Any]] = []
    calls_edges: list[dict[str, Any]] = []
    seen_edges: set[tuple[str, str, str, str, int]] = set()

    frontier_short = {r["name"] for r in primary_rows}
    frontier_qual = {r["qualified"] for r in primary_rows}
    visited_names: set[str] = set()

    for hop in range(1, hops + 1):
        new_short: set[str] = set()
        new_qual: set[str] = set()
        active_short = sorted(frontier_short - visited_names)
        active_qual = sorted(frontier_qual - visited_names)
        visited_names.update(active_short)
        visited_names.update(active_qual)

        if active_short:
            ph = ",".join("?" for _ in active_short)
            for e in conn.execute(
                f"""
                SELECT src_file, src_qual, dst_name, edge_kind, line
                FROM symbol_edges
                WHERE LOWER(dst_name) IN ({ph})
                ORDER BY edge_kind, src_file, line
                LIMIT 30
                """,
                [s.lower() for s in active_short],
            ):
                ek = (e["edge_kind"], e["src_file"], e["src_qual"], e["dst_name"], e["line"])
                if ek in seen_edges:
                    continue
                seen_edges.add(ek)
                entry = {
                    "hop": hop,
                    "kind": e["edge_kind"],
                    "src_file": e["src_file"],
                    "src_qual": e["src_qual"],
                    "dst_name": e["dst_name"],
                    "line": e["line"],
                }
                if e["edge_kind"] == "INHERITS":
                    inherits_edges.append(entry)
                else:
                    calls_edges.append(entry)
                new_qual.add(e["src_qual"])
                new_short.add(e["src_qual"].rsplit("::", 1)[-1])

        if active_qual:
            ph = ",".join("?" for _ in active_qual)
            for e in conn.execute(
                f"""
                SELECT src_file, src_qual, dst_name, edge_kind, line
                FROM symbol_edges
                WHERE src_qual IN ({ph})
                ORDER BY edge_kind, src_file, line
                LIMIT 30
                """,
                active_qual,
            ):
                ek = (e["edge_kind"], e["src_file"], e["src_qual"], e["dst_name"], e["line"])
                if ek in seen_edges:
                    continue
                seen_edges.add(ek)
                entry = {
                    "hop": hop,
                    "kind": e["edge_kind"],
                    "src_file": e["src_file"],
                    "src_qual": e["src_qual"],
                    "dst_name": e["dst_name"],
                    "line": e["line"],
                }
                if e["edge_kind"] == "INHERITS":
                    inherits_edges.append(entry)
                else:
                    calls_edges.append(entry)
                new_short.add(e["dst_name"])

        frontier_short = new_short
        frontier_qual = new_qual
        if not frontier_short and not frontier_qual:
            break

    include_edges: list[dict[str, Any]] = []
    if primary_files and hops >= 1:
        ph = ",".join("?" for _ in primary_files)
        for r in conn.execute(
            f"""
            SELECT src_file, dst_file, dst_module, line
            FROM file_includes
            WHERE src_file IN ({ph}) AND dst_file IS NOT NULL
            ORDER BY src_file, line
            LIMIT 20
            """,
            primary_files,
        ):
            include_edges.append(
                {"dir": "out", "src": r["src_file"], "dst": r["dst_file"], "module": r["dst_module"], "line": r["line"]}
            )
        for r in conn.execute(
            f"""
            SELECT fi.src_file, fi.dst_file, f.module AS src_module, fi.line
            FROM file_includes fi
            JOIN files f ON f.path = fi.src_file
            WHERE fi.dst_file IN ({ph})
            ORDER BY fi.src_file, fi.line
            LIMIT 20
            """,
            primary_files,
        ):
            include_edges.append(
                {"dir": "in", "src": r["src_file"], "dst": r["dst_file"], "module": r["src_module"], "line": r["line"]}
            )

    if args.json:
        mod_payload = []
        for mname in primary_modules:
            m = mod_by_name.get(mname)
            mod_payload.append(
                {
                    "name": mname,
                    "layer": m.layer if m else "Unknown",
                    "public_deps": m.public_deps if m else [],
                    "private_deps": m.private_deps if m else [],
                }
            )
        sym_payload = [
            {
                "file": r["file_path"],
                "module": r["module"],
                "name": r["name"],
                "qualified": r["qualified"],
                "kind": r["kind"],
                "is_def": bool(r["is_def"]),
                "start_line": r["start_line"],
                "end_line": r["end_line"],
                "signature": r["signature"],
            }
            for r in primary_rows
        ]
        return emit_json(
            {
                "command": "pack",
                "query": query,
                "hops": hops,
                "modules": mod_payload,
                "doc_links": doc_links,
                "symbols": sym_payload,
                "neighborhood": {
                    "inherits": inherits_edges[: args.limit],
                    "calls": calls_edges[: args.limit],
                    "includes": include_edges[: args.limit],
                },
            },
            budget,
        )

    if not primary_rows:
        return f"No symbols matched '{query}' for context pack."

    lines: list[str] = [f"Context Pack: '{query}' (hops={hops})"]
    lines.append("[Modules & Governance]")
    for mname in primary_modules:
        m = mod_by_name.get(mname)
        if m:
            pub = ",".join(m.public_deps) or "-"
            priv = ",".join(m.private_deps) or "-"
            lines.append(f"  Module: {m.name} ({m.layer}) | pub:[{pub}] priv:[{priv}]")
        else:
            lines.append(f"  Module: {mname}")
    contracts = [d["target"] for d in doc_links if d["kind"] == "CONTRACT"]
    adrs = [d["target"] for d in doc_links if d["kind"] == "ADR"]
    if contracts:
        lines.append(f"  Contracts: {', '.join(contracts)}")
    if adrs:
        lines.append(f"  ADRs: {', '.join(adrs)}")

    lines.append("[Primary Symbols]")
    for r in primary_rows:
        tag = "def" if r["is_def"] else "decl"
        lines.append(
            f"  [{r['kind']}/{tag}] {r['file_path']}:{r['start_line']}-{r['end_line']}  {r['signature']}"
        )

    lines.append("[Graph Neighborhood]")
    if inherits_edges:
        lines.append("  Inheritance:")
        for e in inherits_edges[: args.limit]:
            lines.append(f"    (h{e['hop']}) {e['src_qual']} -> {e['dst_name']} ({e['src_file']}:{e['line']})")
    if calls_edges:
        lines.append("  Calls:")
        for e in calls_edges[: args.limit]:
            lines.append(f"    (h{e['hop']}) {e['src_qual']} -> {e['dst_name']} ({e['src_file']}:{e['line']})")
    if include_edges:
        lines.append("  Includes:")
        for inc in include_edges[: args.limit]:
            arrow = "->" if inc["dir"] == "out" else "<-"
            other = inc["dst"] if inc["dir"] == "out" else inc["src"]
            lines.append(f"    {arrow} {other} [{inc['module'] or '-'}]")
    if not inherits_edges and not calls_edges and not include_edges:
        lines.append("  (no graph edges)")

    return enforce_text_cap(lines, budget)


def _transitive_include_roots(mod: ModuleInfo, mod_by_name: dict[str, ModuleInfo]) -> list[str]:
    roots: list[str] = []
    seen_roots: set[str] = set()

    def add_roots(items: list[str]) -> None:
        for r in items:
            rn = r.strip("/").replace("\\", "/")
            if rn and rn not in seen_roots:
                seen_roots.add(rn)
                roots.append(rn)

    add_roots(mod.public_roots)
    add_roots(mod.private_roots)

    visited: set[str] = {mod.name}
    queue: list[str] = list(mod.public_deps) + list(mod.private_deps)
    while queue:
        dep_name = queue.pop(0)
        if dep_name in visited:
            continue
        visited.add(dep_name)
        dep = mod_by_name.get(dep_name)
        if dep is None:
            continue
        add_roots(dep.public_roots)
        for next_dep in dep.public_deps:
            if next_dep not in visited:
                queue.append(next_dep)
    return roots


def cmd_emit_compdb(repo_root: Path, modules: list[ModuleInfo], args: argparse.Namespace) -> str:
    out_raw = args.out or "DerivedData/AgentIndex/compile_commands.json"
    out_path = Path(out_raw)
    if not out_path.is_absolute():
        out_path = (repo_root / out_path).resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)

    mod_by_name = {m.name: m for m in modules}
    disk_files = _discover_source_files(repo_root, modules)
    tu_exts = {".cpp", ".cc", ".cxx", ".c"}
    repo_posix = repo_root.resolve().as_posix()

    include_cache: dict[str, list[str]] = {}
    entries: list[dict[str, Any]] = []
    for rel, full_path, mod, _ in disk_files:
        if full_path.suffix.lower() not in tu_exts:
            continue
        if mod.name not in include_cache:
            inc_roots = _transitive_include_roots(mod, mod_by_name)
            include_cache[mod.name] = [f"-I{(repo_root / r).resolve().as_posix()}" for r in inc_roots]
        file_posix = full_path.resolve().as_posix()
        arguments = ["clang++", "-std=c++17", *include_cache[mod.name], "-c", file_posix]
        entries.append({"directory": repo_posix, "file": file_posix, "arguments": arguments})

    out_path.write_text(json.dumps(entries, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    try:
        out_display = out_path.relative_to(repo_root.resolve()).as_posix()
    except ValueError:
        out_display = out_path.as_posix()

    if args.json:
        return emit_json(
            {"command": "emit-compdb", "out": out_display, "entries": len(entries)},
            args.max_chars,
        )
    return f"Wrote {len(entries)} compile_commands entries to {out_display}"


# ---------------------------------------------------------------------------
# CLI entrypoint
# ---------------------------------------------------------------------------

def _add_common_flags(p: argparse.ArgumentParser, suppress_defaults: bool) -> None:
    d = argparse.SUPPRESS
    p.add_argument("--limit", type=int, default=d if suppress_defaults else 20, help="Max result items (default: 20)")
    p.add_argument("--max-chars", type=int, default=d if suppress_defaults else 4000, help="Hard character cap (default: 4000)")
    p.add_argument("--json", action="store_true", default=d if suppress_defaults else False, help="Emit compact JSON output")
    p.add_argument("--no-sync", action="store_true", default=d if suppress_defaults else False, help="Skip incremental index refresh")
    p.add_argument("--db", type=str, default=d if suppress_defaults else None, help="Override SQLite index path")
    p.add_argument("--repo", type=str, default=d if suppress_defaults else None, help="Override repository root path")
    p.add_argument("--force-fallback", action="store_true", default=d if suppress_defaults else False, help="Force stdlib fallback parser")


def build_parser() -> argparse.ArgumentParser:
    sub_common = argparse.ArgumentParser(add_help=False)
    _add_common_flags(sub_common, suppress_defaults=True)

    parser = argparse.ArgumentParser(
        prog="je-query.py",
        description="JetEngine token-optimized C++ & architecture query CLI",
    )
    _add_common_flags(parser, suppress_defaults=False)
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("map", parents=[sub_common], help="List modules grouped by layer L1-L7")

    p_mod = sub.add_parser("module", parents=[sub_common], help="Inspect a module's deps and files")
    p_mod.add_argument("name", help="Module name (e.g. FilamentBackend)")

    p_cap = sub.add_parser("cap", parents=[sub_common], help="Search CAPABILITY-MAP and ADR index")
    p_cap.add_argument("keyword", help="Capability topic keyword")

    p_out = sub.add_parser("outline", parents=[sub_common], help="Print symbol outline with line ranges")
    p_out.add_argument("file", help="Repo-relative C/C++ file path")

    p_sym = sub.add_parser("sym", parents=[sub_common], help="Lookup symbol definitions and declarations")
    p_sym.add_argument("pattern", help="Substring or wildcard (*, ?) symbol pattern")
    p_sym.add_argument("--kind", type=str, default=None, help="Filter by kind (class|struct|function|method|enum|namespace|using|typedef)")
    p_sym.add_argument("--module", type=str, default=None, help="Filter by owning module")
    p_sym.add_argument("--defs-only", action="store_true", help="Return only definitions")

    p_ref = sub.add_parser("refs", parents=[sub_common], help="Search code references via ripgrep")
    p_ref.add_argument("pattern", help="Regex or fixed pattern")
    p_ref.add_argument("--scope", type=str, default=None, help="Module name or repo-relative path")
    p_ref.add_argument("--fixed", action="store_true", help="Treat pattern as literal fixed string")

    p_deps = sub.add_parser("deps", parents=[sub_common], help="Show include fan-out and fan-in for a module or file")
    p_deps.add_argument("target", help="Module name or repo-relative file path")

    p_impls = sub.add_parser("impls", parents=[sub_common], help="List classes/structs inheriting from a base type")
    p_impls.add_argument("base_name", help="Base class or interface name")

    p_callers = sub.add_parser("callers", parents=[sub_common], help="List functions/methods calling a symbol")
    p_callers.add_argument("symbol_name", help="Target function or method name")

    p_pack = sub.add_parser("pack", parents=[sub_common], help="Build a 1-shot token-budgeted context pack for a query")
    p_pack.add_argument("query", help="Symbol or topic query")
    p_pack.add_argument("--hops", type=int, default=2, help="Graph expansion hops (default: 2)")
    p_pack.add_argument("--budget", type=int, default=4000, help="Character budget for pack output (default: 4000)")

    p_compdb = sub.add_parser("emit-compdb", parents=[sub_common], help="Generate compile_commands.json from module metadata")
    p_compdb.add_argument(
        "--out",
        type=str,
        default="DerivedData/AgentIndex/compile_commands.json",
        help="Output path (default: DerivedData/AgentIndex/compile_commands.json)",
    )

    return parser


def main(argv: list[str] | None = None) -> int:
    # Support global flags placed either before or after the subcommand
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.limit < 1:
        raise SystemExit("[je-query] --limit must be >= 1")
    if args.max_chars < 64:
        raise SystemExit("[je-query] --max-chars must be >= 64")

    repo_root = Path(args.repo).resolve() if args.repo else Path(__file__).resolve().parents[2]
    db_path = Path(args.db).resolve() if args.db else (repo_root / "DerivedData" / "AgentIndex" / "index.sqlite")
    modules = load_modules(repo_root)

    if args.command == "cap":
        output = cmd_cap(repo_root, args)
        print(output)
        return 0

    if args.command == "refs":
        output = cmd_refs(repo_root, modules, args)
        print(output)
        return 0

    if args.command == "emit-compdb":
        output = cmd_emit_compdb(repo_root, modules, args)
        print(output)
        return 0

    sym_parser = SymbolParser(force_fallback=args.force_fallback)
    conn = open_db(db_path)
    try:
        if not args.no_sync:
            sync_index(conn, repo_root, modules, sym_parser)

        if args.command == "map":
            output = cmd_map(conn, modules, args)
        elif args.command == "module":
            output = cmd_module(conn, modules, args)
        elif args.command == "outline":
            output = cmd_outline(conn, repo_root, sym_parser, args)
        elif args.command == "sym":
            output = cmd_sym(conn, args)
        elif args.command == "deps":
            output = cmd_deps(conn, repo_root, modules, args)
        elif args.command == "impls":
            output = cmd_impls(conn, args)
        elif args.command == "callers":
            output = cmd_callers(conn, args)
        elif args.command == "pack":
            output = cmd_pack(conn, modules, args)
        else:
            raise SystemExit(f"[je-query] Unknown command: {args.command}")
    finally:
        conn.close()

    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
