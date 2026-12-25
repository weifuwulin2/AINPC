"""Load an explicit batch, take a text snapshot and validate proposed edits in memory."""
import difflib
import json
from pathlib import Path, PureWindowsPath
import re

from flash import Refused, SECRET
from route import experience, rows

MODES = {"review", "develop", "docs", "test", "maintenance"}
TEXT = {".h", ".cpp", ".cs", ".md", ".py", ".json", ".txt", ".ps1", ".cmd", ".yaml"}
FIELDS = {"id", "owner", "goal", "acceptance", "constraints", "mode", "requirements", "read",
          "write_files", "editor", "verify_by", "role", "depends_on", "experience"}


def require(value, reason):
    if not value:
        raise Refused(reason)


def roster(root):
    folder = root / "AI/agents"
    staff = {r[0]: r[1:] for r in rows(folder / "ORGANIZATION.md")}
    notes = {r[0]: r[-1] for r in rows(folder / "OWNERSHIP.md")}
    require(set(staff) == set(notes) == {f"DS{i:02}" for i in range(1, 21)}, "invalid_roster")
    return {k: " / ".join(v + [notes[k]]) for k, v in staff.items()}


def safe_path(root, name):
    require(isinstance(name, str) and re.fullmatch(r"[\w./+-]+", name), "invalid_filename")
    parts = name.split("/")
    require(len(parts) >= 2 and parts[0] in {"AI", "Source", "Emberwatch", "docs"}
            and all(not p.startswith(".") and p and not p.endswith(".") and
                    not PureWindowsPath(p).is_reserved() for p in parts)
            and Path(name).suffix.lower() in TEXT, "path_not_allowed")
    require(not re.search(r"(?i)(?:credential|secret|password|settings\.local|api[_-]?key)", name),
            "sensitive_filename")
    path = root / name
    require(path.resolve() == path and path.resolve().is_relative_to(root), "redirected_path")
    return path


def snapshot(root, name):
    path = safe_path(root, name)
    require(path.is_file() and path.stat().st_size <= 300000, "missing_or_large_file")
    text = path.read_text(encoding="utf-8-sig")
    require("\x00" not in text, "binary_file")
    return text


def prepare(root, tasks, staff):
    require(isinstance(tasks, list) and 1 <= len(tasks) <= 20, "batch_size_1_to_20")
    owners, ids, writers, orders = set(), set(), set(), []
    for task in tasks:
        require(isinstance(task, dict) and set(task) <= FIELDS, "unknown_fields")
        who, ident, mode = (task.get(k) for k in ("owner", "id", "mode"))
        require(who in staff and who not in owners, "unknown_or_duplicate_owner")
        require(isinstance(ident, str) and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,63}", ident)
                and ident.lower() not in ids, "invalid_or_duplicate_id")
        owners.add(who)
        ids.add(ident.lower())
        require(mode in MODES and task.get("editor", "none") == "none"
                and not task.get("depends_on"), "split_dependencies_or_editor_work")
        require(isinstance(task.get("goal"), str) and task["goal"].strip() and task.get("acceptance"),
                "missing_goal_or_acceptance")
        for k in ("acceptance", "requirements", "constraints", "read", "write_files", "experience"):
            values = task.get(k, [])
            require(isinstance(values, list) and all(isinstance(v, str) and v.strip() for v in values),
                    "expected_list_of_strings")
        require(len(json.dumps(task, ensure_ascii=False)) <= 9000, "task_too_large")
        writes = task.get("write_files", [])
        require(mode != "review" or not writes, "review_is_read_only")
        require(mode != "develop" or writes, "develop_requires_targets")
        require(len(writes) <= 8 and len(task.get("read", [])) <= 16, "too_many_files")
        sources, base = {}, {}
        for spec in task.get("read", []):
            name, sep, lines = spec.partition("#")
            content = snapshot(root, name)
            if sep:
                m = re.fullmatch(r"L(\d+)-L(\d+)", lines)
                require(m, "invalid_line_range")
                start, end = map(int, m.groups())
                rows_ = content.splitlines(keepends=True)
                require(1 <= start <= end <= len(rows_), "range_out_of_bounds")
                content = "".join(rows_[start - 1:end])
            sources[spec] = content
        for name in writes:
            path = safe_path(root, name)
            require(name.casefold() not in writers, "overlapping_writes")
            writers.add(name.casefold())
            if path.exists():
                require(any(s.partition("#")[0] == name for s in sources), "target_requires_explicit_read")
                base[name] = snapshot(root, name)
            else:
                base[name] = None
        order = dict(task=task, profile=staff[who], sources=sources)
        if ids_requested := task.get("experience"):
            notes = {code: f"{author} / {note}" for code, author, _, _, note in experience(root)}
            require(len(ids_requested) <= 3 and set(ids_requested) <= set(notes), "unknown_or_inactive_case")
            order["lessons"] = {code: notes[code] for code in ids_requested}
        text = json.dumps(order, ensure_ascii=False)
        require(len(text.encode()) <= 100000 and not SECRET.search(text), "sensitive_or_large_material")
        orders.append((order, base))
    return orders


def proposals(base, sources, edits):
    """No model-selected disk paths. Return review-only diffs and changed files."""
    require(isinstance(edits, list) and len(edits) <= 50, "invalid_edits")
    changed = {}
    for edit in edits:
        require(isinstance(edit, dict) and set(edit) == {"path", "old", "new"}
                and all(isinstance(v, str) for v in edit.values()), "invalid_edit_schema")
        name = edit["path"]
        require(name in base, "write_out_of_scope")
        old, new = (edit[k].replace("\r\n", "\n") for k in ("old", "new"))
        require(old != new and "\x00" not in new and not SECRET.search(new), "invalid_replacement")
        if base[name] is None:
            require(name not in changed and not old and new.strip(), "invalid_creation")
            changed[name] = new
        else:
            original = changed.get(name, base[name])
            require(old and original.count(old) == 1 and base[name].count(old) == 1 and
                    any(old in data and s.partition("#")[0] == name for s, data in sources.items()),
                    "ambiguous_or_unseen_anchor")
            changed[name] = original.replace(old, new, 1)
    patch = []
    for name, new in changed.items():
        before = base[name] or ""
        require(new.strip() and new != before, "empty_or_unchanged_file")
        for line in difflib.unified_diff(before.splitlines(True), new.splitlines(True),
                                         "a/" + name if base[name] is not None else "/dev/null", "b/" + name):
            patch.append(line if line.endswith("\n") else line + "\n\\ No newline at end of file\n")
    return changed, "".join(patch)
