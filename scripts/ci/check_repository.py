"""Check Unreal project metadata and tracked text files without installing Unreal."""

import json
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
TEXT_SUFFIXES = {
    ".cpp", ".h", ".hpp", ".cs", ".ini", ".json", ".uproject", ".uplugin",
    ".vsconfig", ".md", ".py", ".ps1", ".sh", ".yml", ".yaml", ".txt",
}
JSON_SUFFIXES = {".json", ".uproject", ".uplugin"}
CONFLICT_MARKER = re.compile(r"^(?:<{7,} |>{7,} |\|{7,} |={7,}\s*$)", re.MULTILINE)


def check_repository(root, tracked_files):
    errors = []
    descriptors = {}
    for name in sorted(tracked_files):
        path = root / name
        is_json = path.suffix in JSON_SUFFIXES or path.name == ".vsconfig"
        if not is_json and path.suffix not in TEXT_SUFFIXES and path.name not in {
            ".gitignore", ".gitattributes",
        }:
            continue
        try:
            raw = path.read_bytes()
            if is_json:
                # json.loads detects Unreal's UTF-16 JSON as well as UTF-8.
                data = json.loads(raw)
                if path.suffix in {".uproject", ".uplugin"}:
                    descriptors[name] = data
                text = raw.decode(json.detect_encoding(raw))
            else:
                encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
                text = raw.decode(encoding)
            for match in CONFLICT_MARKER.finditer(text):
                line = text.count("\n", 0, match.start()) + 1
                errors.append(f"{name}:{line}: unresolved merge-conflict marker")
        except (OSError, ValueError) as error:
            errors.append(f"{name}: {error}")

    project_name = "ChaosCarnival"
    for name in (
        f"{project_name}.uproject",
        f"Source/{project_name}.Target.cs",
        f"Source/{project_name}Editor.Target.cs",
    ):
        if name not in tracked_files:
            errors.append(f"{name}: required project file is not tracked")

    for name, descriptor in descriptors.items():
        if not isinstance(descriptor, dict) or not isinstance(descriptor.get("FileVersion"), int):
            errors.append(f"{name}: descriptor must be an object with an integer FileVersion")
            continue
        modules = descriptor.get("Modules", [])
        if not isinstance(modules, list):
            errors.append(f"{name}: Modules must be an array")
            continue
        for module in modules:
            module_name = module.get("Name") if isinstance(module, dict) else None
            if not isinstance(module_name, str) or not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", module_name):
                errors.append(f"{name}: module must have a valid Name")
                continue
            build_file = (Path(name).parent / "Source" / module_name / f"{module_name}.Build.cs").as_posix()
            if build_file not in tracked_files:
                errors.append(f"{name}: missing tracked module rules {build_file}")

    project = descriptors.get(f"{project_name}.uproject", {})
    if isinstance(project, dict) and isinstance(project.get("Modules"), list):
        if not any(isinstance(module, dict) and module.get("Name") == project_name for module in project["Modules"]):
            errors.append(f"{project_name}.uproject: missing {project_name} module")
    elif isinstance(project, dict):
        errors.append(f"{project_name}.uproject: missing Modules array")
    return errors


def main():
    result = subprocess.run(
        ["git", "ls-files", "-z"], cwd=ROOT, check=True, capture_output=True,
    )
    tracked_files = set(result.stdout.decode("utf-8").rstrip("\0").split("\0"))
    errors = check_repository(ROOT, tracked_files)
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    print(f"Repository checks passed ({len(tracked_files)} tracked files).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
