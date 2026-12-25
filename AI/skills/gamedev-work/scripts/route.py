"""Read-only AINPC staffing lookup. No network or third-party dependencies."""
import argparse
import json
from pathlib import Path
import re
import sys


def rows(path):
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        if line.startswith("| DS"):
            yield [item.strip() for item in line.strip("|").split("|")]


def experience(root):
    """Only the supervisor-approved, short public lesson is available for dispatch."""
    index = root / "AI/英灵殿/荣耀榜.md"
    for line in index.read_text(encoding="utf-8-sig").splitlines():
        if line.startswith("| EXP-"):
            code, state, author, roles, reqs, _, note = (s.strip() for s in line.strip("|").split("|"))
            if state == "有效":
                yield code, author, roles.split(), reqs.split(), note


def matches(file, rule):
    rule = rule.split(":", 1)[-1]
    if rule.endswith("/"):
        return rule[:-1] in file.parts[:-1]
    if "/" in rule:
        return file.as_posix() == rule
    return file.stem == rule


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    opts = parser.add_mutually_exclusive_group(required=True)
    opts.add_argument("--check", action="store_true")
    opts.add_argument("query", nargs="?", help="R17, DS06 or a source path")
    args = parser.parse_args()
    cwd = Path.cwd().resolve()
    root = next((p for p in (cwd, *cwd.parents) if (p / "AINPC.uproject").is_file()), None)
    if not root:
        parser.error("Run inside the AINPC project.")
    staff = root / "AI" / "agents"
    profiles = list(rows(staff / "ORGANIZATION.md"))
    owners = list(rows(staff / "OWNERSHIP.md"))
    expected = [f"DS{i:02}" for i in range(1, 21)]
    for table, count in [(profiles, 5), (owners, 4)]:
        if sorted(row[0] for row in table) != expected or any(len(row) != count for row in table):
            parser.error("Check DS01-DS20 and column counts in both staffing tables.")
    roles = {row[0]: row[1:] for row in profiles}
    rules = {person: (reqs.split(), patterns.split(), note) for person, reqs, patterns, note in owners}
    src = root / "Source"
    files = sorted(p.relative_to(src) for p in src.rglob("*")
                   if p.is_file() and p.suffix in {".cpp", ".h", ".cs"})
    index = {file: [person for person, (_, patterns, _) in rules.items()
                    if any(matches(file, item) for item in patterns if item != "-")] for file in files}
    if args.check:
        engine = json.loads((root / "AINPC.uproject").read_text(encoding="utf-8-sig"))["EngineAssociation"]
        errors = [f"{file}: {people}" for file, people in index.items() if len(people) != 1]
        reqs = {r for row in rules.values() for r in row[0] if r != "-"}
        wanted = set(re.findall(r"^\| (R\d+) \|", (root / "AI" / "需求文档.md").read_text(encoding="utf-8"), re.M))
        if not wanted or reqs != wanted:
            errors.append(f"Requirement mismatch: {sorted(wanted ^ reqs)}")
        for person, (_, patterns, _) in rules.items():
            for item in patterns:
                if ":" in item and item.split(":", 1)[0] != engine:
                    continue
                if item != "-" and not any(matches(f, item) for f in files):
                    errors.append(f"{person}: unused rule {item}")
        seen = set()
        for code, author, targets, related, note in experience(root):
            if (not re.fullmatch(r"EXP-\d{3,}", code) or code in seen or author not in roles
                    or not set(targets) <= set(roles) or not set(related) <= wanted | {"-"}
                    or not note or not (root / "AI/英灵殿" / (code + ".md")).is_file()):
                errors.append(f"Invalid case: {code}")
            seen.add(code)
        if errors or not files:
            parser.error("\n".join(errors) or "Empty Source directory")
        print(f"OK: {len(set(p[0] for p in roles.values()))} departments, {len(roles)} roles, "
              f"{len(reqs)} requirements, {len(files)} uniquely assigned source files, {len(seen)} cases.")
        return

    query = args.query.replace("\\", "/")
    key = query.upper()
    people = [person for person, (reqs, _, _) in rules.items() if key == person or key in reqs and key != "-"]
    if not people:
        query = query.removeprefix("./").removeprefix("Source/")
        hits = [f for f in files if query.casefold() in (f.as_posix().casefold(), f.name.casefold())]
        if len(hits) != 1 or len(index[hits[0]]) != 1:
            parser.error("Unknown or ambiguous query. Use DS number, R number, or a unique Source path.")
        people = index[hits[0]]
    for person in people:
        print(person, *roles[person], rules[person][2], sep=" | ")
        if key == person:
            for file, team in index.items():
                if person in team:
                    print("  Source/" + file.as_posix())
    for code, author, targets, related, note in experience(root):
        if (key in related if re.fullmatch(r"R\d+", key) else set(people).intersection(targets)):
            print("  " + code, author, note)


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    main()
