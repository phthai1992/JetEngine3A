#!/usr/bin/env python3
"""Unit tests for Tools/Agent/je-query.py."""

from __future__ import annotations

import importlib.util
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT_PATH = REPO_ROOT / "Tools" / "Agent" / "je-query.py"


def load_query_module():
    spec = importlib.util.spec_from_file_location("je_query_mod", str(SCRIPT_PATH))
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


def run_cli(*args: str, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    merged_env = os.environ.copy()
    if env:
        merged_env.update(env)
    return subprocess.run(
        [sys.executable, str(SCRIPT_PATH), *args],
        cwd=str(REPO_ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        env=merged_env,
        check=False,
    )


class TestJeQueryIsolatedIncremental(unittest.TestCase):
    def setUp(self) -> None:
        self.mod = load_query_module()
        self.tmpdir = tempfile.TemporaryDirectory()
        self.root = Path(self.tmpdir.name)
        self.db_path = self.root / "index.sqlite"

        # Create minimal JetEngineModules.psd1
        psd1 = self.root / "Scripts" / "Build" / "JetEngineModules.psd1"
        psd1.parent.mkdir(parents=True, exist_ok=True)
        psd1.write_text(
            """@{
    'Modules' = @(
        @{
            Name='Core'; Root='Engine/Source/Runtime/Core'; Platforms=@('Windows','Android')
            PublicRoots=@('Engine/Source/Runtime/Core/Public')
            PrivateRoots=@('Engine/Source/Runtime/Core/Private')
            PublicDependencies=@(); PrivateDependencies=@()
        }
        @{
            Name='FilamentBackend'; Root='Engine/Source/Runtime/FilamentBackend'; Platforms=@('Windows')
            PublicRoots=@('Engine/Source/Runtime/FilamentBackend/Public')
            PrivateRoots=@('Engine/Source/Runtime/FilamentBackend/Private')
            PublicDependencies=@('Core'); PrivateDependencies=@()
        }
    )
}
""",
            encoding="utf-8",
        )

        # Create sample C++ files
        core_h = self.root / "Engine" / "Source" / "Runtime" / "Core" / "Public" / "Math.h"
        core_h.parent.mkdir(parents=True, exist_ok=True)
        core_h.write_text(
            """#pragma once
// @je-contract: Docs/Architecture/Contracts/core.md
// @je-adr: 0008-handle-based-entity-core.md
namespace JetEngine::Math {
struct Vec3 {
    float x;
    float y;
    float z;
};
struct DerivedVec3 : public Vec3 {
    float w;
};
using Scalar = float;
inline float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
}
""",
            encoding="utf-8",
        )

        fb_cpp = self.root / "Engine" / "Source" / "Runtime" / "FilamentBackend" / "Private" / "Sample.cpp"
        fb_cpp.parent.mkdir(parents=True, exist_ok=True)
        fb_cpp.write_text(
            """#include "Math.h"
namespace JetEngine::FilamentBackend {
class SampleDevice {
public:
    bool Init();
    void Shutdown();
};

bool SampleDevice::Init() {
    JetEngine::Math::Vec3 a{1, 2, 3};
    JetEngine::Math::Vec3 b{4, 5, 6};
    float d = JetEngine::Math::Dot(a, b);
    return d > 0;
}

void SampleDevice::Shutdown() {
}
}
""",
            encoding="utf-8",
        )

        # Minimal CAPABILITY-MAP.md and Decisions/README.md
        cap = self.root / "Docs" / "Architecture" / "CAPABILITY-MAP.md"
        cap.parent.mkdir(parents=True, exist_ok=True)
        cap.write_text(
            """# Capability Map

## Rendering & Filament Backend
Status: [Implemented]
Entry: `FilamentRenderBackend.h`

## World & Entities
Status: [Implemented]
""",
            encoding="utf-8",
        )
        adr = self.root / "Docs" / "Architecture" / "Decisions" / "README.md"
        adr.parent.mkdir(parents=True, exist_ok=True)
        adr.write_text(
            """# Decisions
| ADR | Status | Subject |
| --- | --- | --- |
| [0031](0031-scene-resource-render-backend-and-filament.md) | Accepted | Rendering backend and Filament |
""",
            encoding="utf-8",
        )

    def tearDown(self) -> None:
        self.tmpdir.cleanup()

    def test_incremental_index_modify_and_delete(self) -> None:
        modules = self.mod.load_modules(self.root)
        self.assertEqual(len(modules), 2)
        parser = self.mod.SymbolParser(force_fallback=False)
        conn = self.mod.open_db(self.db_path)
        try:
            # Cold index
            s1 = self.mod.sync_index(conn, self.root, modules, parser)
            self.assertEqual(s1["indexed"], 2)
            self.assertEqual(s1["deleted"], 0)

            # Warm no-op sync
            s2 = self.mod.sync_index(conn, self.root, modules, parser)
            self.assertEqual(s2["indexed"], 0)
            self.assertEqual(s2["deleted"], 0)

            # Modify 1 file
            fb_cpp = self.root / "Engine" / "Source" / "Runtime" / "FilamentBackend" / "Private" / "Sample.cpp"
            time.sleep(0.02)
            fb_cpp.write_text(
                fb_cpp.read_text(encoding="utf-8") + "\nvoid ExtraHelper() {}\n",
                encoding="utf-8",
            )
            s3 = self.mod.sync_index(conn, self.root, modules, parser)
            self.assertEqual(s3["indexed"], 1)
            self.assertEqual(s3["deleted"], 0)
            row = conn.execute("SELECT name FROM symbols WHERE name = 'ExtraHelper'").fetchone()
            self.assertIsNotNone(row)

            # Delete file -> cascades out of files and symbols
            fb_cpp.unlink()
            s4 = self.mod.sync_index(conn, self.root, modules, parser)
            self.assertEqual(s4["indexed"], 0)
            self.assertEqual(s4["deleted"], 1)
            row2 = conn.execute("SELECT name FROM symbols WHERE name = 'ExtraHelper'").fetchone()
            self.assertIsNone(row2)
        finally:
            conn.close()

    def test_stdlib_fallback_parser(self) -> None:
        proc = run_cli(
            "--repo",
            str(self.root),
            "--db",
            str(self.db_path),
            "--force-fallback",
            "sym",
            "SampleDevice",
        )
        self.assertEqual(proc.returncode, 0, msg=proc.stderr)
        self.assertIn("tree-sitter-cpp unavailable; using stdlib fallback", proc.stderr)
        self.assertIn("SampleDevice", proc.stdout)
        self.assertIn("Sample.cpp:3-7", proc.stdout)

    def test_cap_search_in_isolated_repo(self) -> None:
        proc = run_cli("--repo", str(self.root), "--db", str(self.db_path), "cap", "rendering")
        self.assertEqual(proc.returncode, 0, msg=proc.stderr)
        self.assertIn("Rendering & Filament Backend", proc.stdout)
        self.assertIn("0031", proc.stdout)
        self.assertNotIn("World & Entities", proc.stdout)

    def test_hard_limit_and_max_chars_caps(self) -> None:
        # Test --limit before and after subcommand
        proc_lim = run_cli("--repo", str(self.root), "--db", str(self.db_path), "--limit", "1", "sym", "Sample")
        self.assertEqual(proc_lim.returncode, 0, msg=proc_lim.stderr)
        self.assertIn("... (+", proc_lim.stdout)

        # Test hard --max-chars
        proc_chars = run_cli(
            "--repo", str(self.root), "--db", str(self.db_path), "outline",
            "Engine/Source/Runtime/FilamentBackend/Private/Sample.cpp", "--max-chars", "160",
        )
        self.assertEqual(proc_chars.returncode, 0, msg=proc_chars.stderr)
        self.assertLessEqual(len(proc_chars.stdout.strip()), 240)
        self.assertIn("... (+", proc_chars.stdout)

        # Test --json mode respects --max-chars and returns valid JSON
        proc_json = run_cli(
            "--repo", str(self.root), "--db", str(self.db_path), "sym", "Sample", "--json", "--max-chars", "350"
        )
        self.assertEqual(proc_json.returncode, 0, msg=proc_json.stderr)
        parsed = json.loads(proc_json.stdout)
        self.assertEqual(parsed["command"], "sym")
        self.assertLessEqual(len(proc_json.stdout.strip()), 350)

    def test_schema_v2_and_v1_migration(self) -> None:
        modules = self.mod.load_modules(self.root)
        parser = self.mod.SymbolParser(force_fallback=False)
        conn = self.mod.open_db(self.db_path)
        try:
            self.mod.sync_index(conn, self.root, modules, parser)
            ver = conn.execute("SELECT value FROM meta WHERE key='schema_version'").fetchone()
            self.assertEqual(ver["value"], "2")
            for tbl in ["file_includes", "symbol_edges", "doc_links", "symbols_fts"]:
                row = conn.execute(
                    "SELECT name FROM sqlite_master WHERE type='table' AND name=?", (tbl,)
                ).fetchone()
                self.assertIsNotNone(row, msg=f"Table {tbl} missing in v2 schema")
        finally:
            conn.close()

        # Upgrading from v1 schema database
        conn_v1 = sqlite3.connect(str(self.db_path))
        conn_v1.execute("DELETE FROM meta WHERE key='schema_version'")
        conn_v1.execute("INSERT INTO meta(key, value) VALUES('schema_version', '1')")
        conn_v1.commit()
        conn_v1.close()

        conn_reopen = self.mod.open_db(self.db_path)
        try:
            self.mod.sync_index(conn_reopen, self.root, modules, parser)
            ver_after = conn_reopen.execute("SELECT value FROM meta WHERE key='schema_version'").fetchone()
            self.assertEqual(ver_after["value"], "2")
            for tbl in ["file_includes", "symbol_edges", "doc_links", "symbols_fts"]:
                row = conn_reopen.execute(
                    "SELECT name FROM sqlite_master WHERE type='table' AND name=?", (tbl,)
                ).fetchone()
                self.assertIsNotNone(row, msg=f"Table {tbl} missing after v1 migration to v2")
        finally:
            conn_reopen.close()

    def test_deps_subcommand_module_and_file(self) -> None:
        p_mod = run_cli("--repo", str(self.root), "--db", str(self.db_path), "deps", "Core")
        self.assertEqual(p_mod.returncode, 0, msg=p_mod.stderr)
        self.assertIn("Dependencies for module Core", p_mod.stdout)

        p_mod_json = run_cli("--repo", str(self.root), "--db", str(self.db_path), "deps", "Core", "--json")
        self.assertEqual(p_mod_json.returncode, 0, msg=p_mod_json.stderr)
        d_mod = json.loads(p_mod_json.stdout)
        self.assertEqual(d_mod["command"], "deps")
        self.assertEqual(d_mod["target"], "Core")

        file_target = "Engine/Source/Runtime/Core/Public/Math.h"
        p_file = run_cli("--repo", str(self.root), "--db", str(self.db_path), "deps", file_target)
        self.assertEqual(p_file.returncode, 0, msg=p_file.stderr)
        self.assertIn(file_target, p_file.stdout)

        p_file_json = run_cli("--repo", str(self.root), "--db", str(self.db_path), "deps", file_target, "--json")
        self.assertEqual(p_file_json.returncode, 0, msg=p_file_json.stderr)
        d_file = json.loads(p_file_json.stdout)
        self.assertEqual(d_file["command"], "deps")
        self.assertEqual(d_file["kind"], "file")

    def test_impls_subcommand_inheritance(self) -> None:
        for force_flag in [["--force-fallback"], []]:
            p = run_cli("--repo", str(self.root), "--db", str(self.db_path), *force_flag, "impls", "Vec3")
            self.assertEqual(p.returncode, 0, msg=p.stderr)
            self.assertIn("DerivedVec3", p.stdout)

            p_json = run_cli("--repo", str(self.root), "--db", str(self.db_path), *force_flag, "impls", "Vec3", "--json")
            self.assertEqual(p_json.returncode, 0, msg=p_json.stderr)
            data = json.loads(p_json.stdout)
            self.assertEqual(data["command"], "impls")
            self.assertEqual(data["base"], "Vec3")
            impl_names = [i["qualified"] for i in data["impls"]]
            self.assertTrue(any("DerivedVec3" in n for n in impl_names))

    def test_callers_subcommand_calls(self) -> None:
        for force_flag in [["--force-fallback"], []]:
            p = run_cli("--repo", str(self.root), "--db", str(self.db_path), *force_flag, "callers", "Dot")
            self.assertEqual(p.returncode, 0, msg=p.stderr)
            self.assertIn("Init", p.stdout)

            p_json = run_cli("--repo", str(self.root), "--db", str(self.db_path), *force_flag, "callers", "Dot", "--json")
            self.assertEqual(p_json.returncode, 0, msg=p_json.stderr)
            data = json.loads(p_json.stdout)
            self.assertEqual(data["command"], "callers")
            self.assertEqual(data["symbol"], "Dot")
            self.assertGreater(len(data["callers"]), 0)

    def test_pack_subcommand_budget_and_json(self) -> None:
        p = run_cli("--repo", str(self.root), "--db", str(self.db_path), "pack", "Vec3", "--hops", "2", "--budget", "1500")
        self.assertEqual(p.returncode, 0, msg=p.stderr)
        self.assertIn("[Modules & Governance]", p.stdout)
        self.assertIn("[Primary Symbols]", p.stdout)
        self.assertIn("[Graph Neighborhood]", p.stdout)
        self.assertIn("core.md", p.stdout)
        self.assertIn("0008", p.stdout)
        self.assertLessEqual(len(p.stdout.strip()), 1500)

        p_json = run_cli("--repo", str(self.root), "--db", str(self.db_path), "pack", "Vec3", "--hops", "2", "--budget", "1500", "--json")
        self.assertEqual(p_json.returncode, 0, msg=p_json.stderr)
        data = json.loads(p_json.stdout)
        self.assertEqual(data["command"], "pack")
        self.assertIn("modules", data)
        self.assertIn("doc_links", data)
        self.assertIn("symbols", data)
        self.assertIn("neighborhood", data)

    def test_emit_compdb_subcommand(self) -> None:
        compdb_out = self.root / "DerivedData" / "AgentIndex" / "compile_commands.json"
        p = run_cli("--repo", str(self.root), "--db", str(self.db_path), "emit-compdb", "--out", str(compdb_out))
        self.assertEqual(p.returncode, 0, msg=p.stderr)
        self.assertTrue(compdb_out.is_file())

        content = json.loads(compdb_out.read_text(encoding="utf-8"))
        self.assertIsInstance(content, list)
        self.assertGreater(len(content), 0)
        entry = content[0]
        self.assertIn("arguments", entry)
        self.assertIn("-std=c++17", entry["arguments"])
        self.assertTrue(any(arg.startswith("-I") for arg in entry["arguments"]))

        p_json = run_cli("--repo", str(self.root), "--db", str(self.db_path), "emit-compdb", "--out", str(compdb_out), "--json")
        self.assertEqual(p_json.returncode, 0, msg=p_json.stderr)
        data = json.loads(p_json.stdout)
        self.assertEqual(data["command"], "emit-compdb")
        self.assertGreater(data["entries"], 0)


class TestJeQueryRealRepo(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tmpdir = tempfile.TemporaryDirectory()
        cls.db_path = Path(cls.tmpdir.name) / "repo_test.sqlite"
        # Prime the isolated DB once against real repo
        proc = run_cli("--db", str(cls.db_path), "map")
        assert proc.returncode == 0, proc.stderr

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmpdir.cleanup()

    def test_map_and_module(self) -> None:
        proc_map = run_cli("--db", str(self.db_path), "--no-sync", "map")
        self.assertEqual(proc_map.returncode, 0, msg=proc_map.stderr)
        self.assertIn("[L1]", proc_map.stdout)
        self.assertIn("[L3]", proc_map.stdout)
        self.assertIn("FilamentBackend", proc_map.stdout)

        proc_mod = run_cli("--db", str(self.db_path), "--no-sync", "module", "FilamentBackend")
        self.assertEqual(proc_mod.returncode, 0, msg=proc_mod.stderr)
        self.assertIn("Module: FilamentBackend (L3)", proc_mod.stdout)
        self.assertIn("PublicDeps:  Core, RenderBackend", proc_mod.stdout)
        self.assertIn("FilamentResourceManager.cpp", proc_mod.stdout)

    def test_real_repo_sym_and_outline_line_ranges(self) -> None:
        # Verify Math.h accurate line range for Mat4 via both sym and outline
        proc_mat4 = run_cli(
            "--db", str(self.db_path), "--no-sync", "sym", "Mat4", "--kind", "struct", "--module", "Core", "--json"
        )
        self.assertEqual(proc_mat4.returncode, 0, msg=proc_mat4.stderr)
        mat4_data = json.loads(proc_mat4.stdout)
        self.assertGreater(len(mat4_data["symbols"]), 0)
        mat4_sym = mat4_data["symbols"][0]
        self.assertEqual(mat4_sym["name"], "Mat4")
        math_lines = (REPO_ROOT / "Engine/Source/Runtime/Core/Public/Math.h").read_text(encoding="utf-8").splitlines()
        self.assertIn("struct", math_lines[mat4_sym["start_line"] - 1])
        self.assertIn("Mat4", math_lines[mat4_sym["start_line"] - 1])
        self.assertGreater(mat4_sym["end_line"], mat4_sym["start_line"])

        # Verify outline returns accurate Vec2 line range on Math.h
        proc_math = run_cli(
            "--db", str(self.db_path), "--no-sync", "outline", "Engine/Source/Runtime/Core/Public/Math.h", "--json"
        )
        self.assertEqual(proc_math.returncode, 0, msg=proc_math.stderr)
        data = json.loads(proc_math.stdout)
        structs = {s["name"]: s for s in data["symbols"] if s["kind"] == "struct"}
        self.assertIn("Vec2", structs)
        self.assertIn("struct Vec2", math_lines[structs["Vec2"]["start_line"] - 1])

        # Verify FilamentResourceManager.cpp symbol lookup
        proc_sym = run_cli(
            "--db", str(self.db_path), "--no-sync", "sym", "FilamentResourceManager", "--module", "FilamentBackend", "--json"
        )
        self.assertEqual(proc_sym.returncode, 0, msg=proc_sym.stderr)
        sym_data = json.loads(proc_sym.stdout)
        self.assertGreater(len(sym_data["symbols"]), 0)
        first = sym_data["symbols"][0]
        self.assertEqual(first["name"], "FilamentResourceManager")
        self.assertEqual(first["kind"], "class")
        self.assertTrue(first["is_def"])

    def test_refs_scope_filtering(self) -> None:
        proc = run_cli("refs", "RequestScreenshot", "--scope", "FilamentBackend")
        self.assertEqual(proc.returncode, 0, msg=proc.stderr)
        self.assertIn("Matches:", proc.stdout)
        self.assertIn("FilamentDiagnostics.cpp", proc.stdout)
        for line in proc.stdout.splitlines()[1:]:
            if not line.startswith("..."):
                self.assertTrue(line.startswith("Engine/Source/Runtime/FilamentBackend/"), msg=line)

    def test_cap_real_repo_when_present(self) -> None:
        cap_file = REPO_ROOT / "Docs" / "Architecture" / "CAPABILITY-MAP.md"
        if not cap_file.is_file():
            self.skipTest("CAPABILITY-MAP.md not yet created")
        proc = run_cli("cap", "rendering")
        self.assertEqual(proc.returncode, 0, msg=proc.stderr)
        self.assertIn("FilamentBackend", proc.stdout)
        self.assertIn("0031", proc.stdout)


if __name__ == "__main__":
    unittest.main()
