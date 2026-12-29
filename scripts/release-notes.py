#!/usr/bin/env python3
"""Check a release tag against the checkout and print its release notes.

    python3 -I scripts/release-notes.py TAG

TAG is `v<version>`, and `<version>` must be the version in project.toml. The
notes are the changelog section headed `## <version>` (anything after the
version on that line, such as a date, is allowed), which the release commit
makes by renaming `## Unreleased`.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: release-notes.py TAG")
    tag = sys.argv[1]
    match = re.fullmatch(r"v(\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?)", tag)
    if not match:
        sys.exit(f"tag {tag!r} is not v<major>.<minor>.<patch>[-prerelease]")
    version = match.group(1)
    with open(os.path.join(ROOT, "project.toml"), encoding="utf-8") as file:
        # The project's own version is above the first table.
        found = re.search(r'\A[^\[]*?^version = "([^"]+)"', file.read(), re.MULTILINE)
    if not found:
        sys.exit("project.toml has no version")
    if found.group(1) != version:
        sys.exit(f"tag {tag} does not match the project version {found.group(1)}")

    with open(os.path.join(ROOT, "changelog.md"), encoding="utf-8") as file:
        text = file.read()
    heading = re.search(rf"^## {re.escape(version)}(?=[ \t]|$).*$", text, re.MULTILINE)
    if not heading:
        sys.exit(f"changelog.md has no `## {version}` section; rename `## Unreleased` for the release")
    following = re.search(r"^## ", text[heading.end():], re.MULTILINE)
    end = heading.end() + following.start() if following else len(text)
    notes = text[heading.end():end].strip()
    if not notes:
        sys.exit(f"changelog.md has nothing under `## {version}`")
    print(notes)


if __name__ == "__main__":
    main()
