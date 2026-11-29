# SPDX-License-Identifier: GPL-3.0-only
"""Repeatable MB3 drop-in trial. Never change the original checkout."""
import argparse
import difflib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

DROP_ID = "example.mb3_drop_in"
DROP_NAME = "MB3 Scratch Gain"
FOLDER = "mb3_drop_in"
ROOT = Path(__file__).resolve().parents[2]

def run(args, cwd, capture=False):
    args = [str(a) for a in args]
    print("+", shlex.join(args), flush=True)
    return subprocess.run(args, cwd=cwd, check=True, text=True,
                          stdout=subprocess.PIPE if capture else None,
                          env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"}).stdout

def index(document):
    rows = {}
    for row in document["modules"]:
        if row["id"] in rows:
            raise ValueError("duplicate descriptor: " + row["id"])
        rows[row["id"]] = row
    return rows

def verify_discovery(document):
    rows = index(document)
    if DROP_ID not in rows:
        raise ValueError("template not discovered: " + DROP_ID)
    row = rows[DROP_ID]
    expected = {"name": DROP_NAME, "abi_version": 2, "version": 1,
                "inputs": {"audio": "signal"}, "outputs": {"audio": "signal"},
                "parameters": {"gain": 0}}
    for key, value in expected.items():
        if row.get(key) != value:
            raise ValueError("incorrect template " + key)
    details = row["parameter_details"]
    if len(details) != 1 or any(details[0].get(k) != v for k, v in
                              {"id": "gain", "minimum": 0, "maximum": 2, "default": 1}.items()):
        raise ValueError("incorrect gain range/default")
    return row

def folder_ids(root):
    """The id of each modules/<folder>/presentation.json, read as gen_ui_catalogue.py reads them (sorted glob)."""
    return [json.loads(path.read_text(encoding="utf-8"))["id"]
            for path in sorted((root / "modules").glob("*/presentation.json"))]

def verify_folder_order(ids, stock_ids, tree_ids):
    """Stock entries first, then the folder section: exactly the tree's folder IDs, sorted as a whole (A123, A140)."""
    stock_count = sum(1 for i in ids if i in stock_ids)
    if any(i not in stock_ids for i in ids[:stock_count]):
        raise ValueError("a stock entry follows a folder entry")
    folder = list(ids[stock_count:])
    duplicates = sorted({i for i in folder if folder.count(i) > 1})
    if duplicates:
        raise ValueError("duplicate folder ID: " + ", ".join(duplicates))
    if folder != sorted(folder):
        raise ValueError("folder entries are not sorted by ID: " + ", ".join(folder))
    if DROP_ID not in folder:
        raise ValueError("folder presentation not in the folder section after the stock entries")
    expected = sorted(tree_ids)
    if folder != expected:
        raise ValueError("folder section differs from the tree's folder IDs: expected "
                         + ", ".join(expected) + "; got " + ", ".join(folder))

def status(root):
    return run(["git", "status", "--porcelain=v1", "--untracked-files=all", "--ignored=matching"], root, True)

def require_clean(root, message):
    changes = status(root)
    if changes:
        raise ValueError(message + ":\n" + changes)


def remove_empty_configure_reports(source):
    # engine/CMakeLists.txt creates this ignored directory at configure time,
    # even when no benchmark is run. Remove only empty directories; rmdir
    # refuses to remove any generated file or unexpected nested directory.
    for path in (source / "build_reports/abi2", source / "build_reports"):
        if path.exists():
            print("Removing empty configure directory:", path, flush=True)
            path.rmdir()


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8")

def configure(source, build):
    run(["cmake", "-S", source / "native", "-B", build, "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_POSITION_INDEPENDENT_CODE=ON"], source)

def describe(source, build):
    run(["cmake", "--build", build, "--target", "wire-describe"], source)
    return json.loads(run([build / "wire-describe"], source, True))

GENERATED = ("apps/studio/public/wirescape_modules.json", "tools/foundation/fixtures/known_module_ids.txt",
             "tools/mb1/descriptor_inventory.json")

def catalogue(source, build, module, report):
    # A123 (supersedes A122's overlay): presentation lives in the module folder. The unmodified
    # generator refuses the new ID without modules/<folder>/presentation.json and lists it with one.
    def generate():
        return subprocess.run([sys.executable, "-B", source / "tools/gen_ui_catalogue.py",
                               "--describe", build / "wire-describe"], cwd=source, text=True,
                              capture_output=True, env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})
    refused = generate()
    print(refused.stdout + refused.stderr, end="")
    if refused.returncode == 0 or "no presentation for ['" + DROP_ID + "']" not in refused.stderr:
        raise ValueError("generator without presentation.json did not refuse the new ID")
    remove_empty_configure_reports(source)
    if status(source).splitlines() != ["?? modules/" + FOLDER + "/" + name
                                       for name in sorted(p.relative_to(module).as_posix() for p in module.rglob("*") if p.is_file())]:
        raise ValueError("refused generator run changed files")
    print("Expected negative: no presentation for the new ID")
    presentation = (source / "sdk/template/presentation.json").read_text(encoding="utf-8")
    identity = '"id": "example.gain2",\n "name": "Example Gain",'
    if presentation.count(identity) != 1:
        raise ValueError("SDK template presentation identity drift; review scratch rename")
    (module / "presentation.json").write_text(presentation.replace(
        identity, '"id": "' + DROP_ID + '",\n "name": "' + DROP_NAME + '",'), encoding="utf-8")
    listed = generate()
    print(listed.stdout + listed.stderr, end="")
    if listed.returncode:
        raise ValueError("generator refused the template with its presentation.json")
    result = json.loads((source / GENERATED[0]).read_text(encoding="utf-8"))
    row = index(result).get(DROP_ID)
    if row is None or row.get("legacy_parameters") != {"gain": 0} or row.get("name") != DROP_NAME:
        raise ValueError("template not discovered in generated Studio catalogue")
    stock = json.loads((source / "apps/studio/public/catalogue-presentation.json").read_text(encoding="utf-8"))
    verify_folder_order([m["id"] for m in result["modules"]], {m["id"] for m in stock["modules"]},
                        folder_ids(source))
    write_json(report / "studio-catalogue.json", result)
    print("Generated Studio catalogue lists the template from modules/" + FOLDER + "/presentation.json")

def trial(source, build, report):
    require_clean(source, "scratch worktree is not clean")
    module = source / "modules" / FOLDER
    if module.exists():
        raise ValueError("scratch folder collides with tracked module")
    configure(source, build)
    before = describe(source, build)
    write_json(report / "before-descriptors.json", before)
    if DROP_ID in index(before):
        raise ValueError("scratch ID already registered")
    try:
        verify_discovery(before)
    except ValueError as error:
        if str(error) != "template not discovered: " + DROP_ID:
            raise
        print("Expected negative (actual compiled registry):", error)
    else:
        raise ValueError("negative discovery check did not fail")
    registry = build / "engine2/wirescape_app_engine_module_registry.cpp"
    registry_before = registry.read_text(encoding="utf-8")
    remove_empty_configure_reports(source)
    require_clean(source, "baseline build changed scratch source")
    # MB2 uses the descriptor only; the standalone SDK still ships a legacy
    # manifest. Do not stage that manifest as part of the native drop-in.
    # The negative stages the template without presentation.json; catalogue() adds it.
    shutil.copytree(source / "sdk/template", module,
                    ignore=shutil.ignore_patterns("module.json", "presentation.json"))
    cpp = module / "module.cpp"
    original = cpp.read_text(encoding="utf-8")
    identity = '"example.gain2","Example Gain"'
    if original.count(identity) != 1:
        raise ValueError("SDK template identity drift; review scratch rename")
    cpp.write_text(original.replace(identity, '"' + DROP_ID + '","' + DROP_NAME + '"'), encoding="utf-8")
    configure(source, build)
    after = describe(source, build)
    write_json(report / "after-descriptors.json", after)
    verify_discovery(after)
    existing = index(after)
    del existing[DROP_ID]
    if existing != index(before):
        raise ValueError("existing descriptor set or values changed")
    delta = "".join(difflib.unified_diff(registry_before.splitlines(True),
                   registry.read_text(encoding="utf-8").splitlines(True),
                   fromfile="registry-before", tofile="registry-after"))
    (report / "registry.diff").write_text(delta, encoding="utf-8")
    print(delta, end="")
    if "ws_module_entry_" + FOLDER not in delta:
        raise ValueError("generated registry did not add template symbol")
    run(["cmake", "--build", build, "--target", "ws2_" + FOLDER,
         "abi2_" + FOLDER + "_tests"], source)
    run(["ctest", "--test-dir", build, "--output-on-failure", "--no-tests=error", "-R",
         "^abi2_" + FOLDER + "_tests$"], source)
    catalogue(source, build, module, report)
    remove_empty_configure_reports(source)
    changes = status(source)
    (report / "scratch-source-status.txt").write_text(changes, encoding="utf-8")
    print(changes, end="")
    allowed = tuple(" M " + name for name in GENERATED)
    if not changes or any(not (line.startswith("?? modules/" + FOLDER + "/") or line in allowed)
                          for line in changes.splitlines()):
        raise ValueError("source changes outside the template folder and the generated files")
    if not any(line.startswith("?? modules/" + FOLDER + "/presentation.json") for line in changes.splitlines()):
        raise ValueError("presentation.json not staged in the template folder")
    shutil.rmtree(module)
    run(["git", "checkout", "--", *GENERATED], source)
    require_clean(source, "scratch source not clean after cleanup")
    print("PASS: native discovery and generated catalogue from the module folder; existing descriptors "
          "unchanged; no change outside modules/" + FOLDER + "/ and the generated files; scratch cleaned")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report-dir", type=Path, required=True)
    args = parser.parse_args()
    report = args.report_dir.resolve()
    if report == ROOT or ROOT in report.parents:
        parser.error("report directory must be outside checkout")
    report.mkdir(parents=True, exist_ok=True)
    initial = status(ROOT)
    with tempfile.TemporaryDirectory(prefix="mb3-") as temp:
        temp = Path(temp)
        source = temp / "source"
        run(["git", "worktree", "add", "--detach", source, "HEAD"], ROOT)
        try:
            trial(source, temp / "build", report)
        finally:
            run(["git", "worktree", "remove", "--force", source], ROOT)
            if status(ROOT) != initial:
                raise ValueError("original checkout changed")
    print("Original checkout unchanged; temporary worktree removed")

if __name__ == "__main__":
    main()
