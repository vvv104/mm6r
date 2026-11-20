"""Tells CI whether a push to main was already verified by its pull request.

A commit pushed to main by merging a pull request needs no second build when
its file tree equals the tree of the pull request's head and the CI workflow
succeeded on that head: the pull request run tested exactly these files
(the head merged into main, identical when main had not moved). Otherwise
main is built in full.

Prints "verified=true" or "verified=false" and appends the same line to
$GITHUB_OUTPUT when it is set. Any error means "false": when in doubt, build.

Environment: GITHUB_REPOSITORY (owner/name), GITHUB_SHA (the pushed commit),
GH_TOKEN for the gh CLI. Usage: python scripts/ci_main_verified.py
"""

import json
import os
import subprocess
import sys

WORKFLOW = "ci.yml"


def run(*args: str) -> str:
    return subprocess.run(args, check=True, capture_output=True, text=True).stdout.strip()


def gh_api(path: str):
    return json.loads(run("gh", "api", path))


def tree(commit: str) -> str:
    return run("git", "rev-parse", f"{commit}^{{tree}}")


def verified(repo: str, sha: str) -> tuple[bool, str]:
    pulls = [p for p in gh_api(f"repos/{repo}/commits/{sha}/pulls") if p.get("merged_at")]
    if not pulls:
        return False, "not merged from a pull request"
    number = pulls[0]["number"]
    head = gh_api(f"repos/{repo}/pulls/{number}")["head"]["sha"]
    run("git", "fetch", "--quiet", "origin", f"pull/{number}/head")
    if tree(head) != tree(sha):
        return False, f"files differ from the head of #{number} ({head[:7]})"
    runs = gh_api(
        f"repos/{repo}/actions/workflows/{WORKFLOW}/runs"
        f"?head_sha={head}&event=pull_request&status=success&per_page=1"
    )
    if runs.get("total_count", 0) == 0:
        return False, f"no successful CI run for the head of #{number} ({head[:7]})"
    return True, f"same files as the head of #{number} ({head[:7]}), which passed CI"


def main() -> int:
    try:
        ok, reason = verified(os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_SHA"])
    except (KeyError, subprocess.CalledProcessError, json.JSONDecodeError, TypeError) as error:
        ok, reason = False, f"check failed: {error}"
    line = f"verified={'true' if ok else 'false'}"
    print(f"{line}: {reason}")
    output = os.environ.get("GITHUB_OUTPUT")
    if output:
        with open(output, "a", encoding="utf-8") as stream:
            stream.write(line + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
