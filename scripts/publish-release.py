#!/usr/bin/env python3
"""Publish a release of MGFX to the public repository.

    scripts/publish-release.py 0.1.0 --dry-run    # check everything, push nothing
    scripts/publish-release.py 0.1.0
    scripts/publish-release.py 0.1.0 --finish     # only the steps after the pushes, again

The public repository gets one commit per release, tagged v<version>, whose
parent is the previous release. It holds the committed files of this
repository, except those in scripts/public-exclude.txt, so neither the private
history nor untracked files can reach it.

The script checks the files for things that must not be published, clones the
result without credentials as a user would, builds it and runs its tests. It
then shows what changed and asks before it pushes anything:

 1. the new version number in CMakeLists.txt and CHANGELOG.md, to main of the
    private repository
 2. the release commit, then its tag, to the public repository
 3. the tag published/v<version> on the private commit it was made from

The changes go under "## Unreleased" in CHANGELOG.md as they are made. A release
gives that section its version and date, and there is no release without one.

After the pushes, the script:

 1. makes the GitHub release, with that section as its notes
 2. checks that the tag started the workflows that build the binaries and the
    XCFramework for the release, and starts them if not
 3. waits for the CLI for macOS, and points the Homebrew formula at it

If one of these fails, or you stop the script while it waits, --finish does them
again for a version that is already published. It is safe to repeat.

A dry run works from any branch, reports every problem instead of stopping at
the first, and exits with status 1 if there are any.
"""

import argparse
import json
import os
import platform
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from datetime import date
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parent.parent
EXCLUDE = ROOT / "scripts/public-exclude.txt"
PUBLIC = "git@github.com:olilarkin/mgfx.git"
SOURCE = "origin"
CI_REPO = "olilarkin/mgfx-dev"
CI_WORKFLOWS = ("Native build", "Native regression tests")
RELEASE_WORKFLOWS = ("native-build.yml", "xcframework.yml")  # their release jobs run for v* tags only
TAP = "git@github.com:olilarkin/homebrew-tap.git"
FORMULA = "Formula/mgfx.rb"
MAC_CLI = "mgfx-cli-mac-ARM64.tar.gz"  # the file the formula installs
CHANGELOG = "CHANGELOG.md"
MAX_FILE = 5 * 1024 * 1024

VERSION_LINE = re.compile(r"^(project\(\S+ VERSION )(\d+\.\d+\.\d+)", re.M)
FORMULA_URL = re.compile(rf"(/releases/download/v)(\d+\.\d+\.\d+)(/{re.escape(MAC_CLI)}\")")
FORMULA_SHA = re.compile(r'^(\s*sha256 ")[0-9a-f]{64}"', re.M)
FORBIDDEN = {
    "private key": re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY"),
    "access token": re.compile(r"\b(ghp_\w{30}|github_pat_\w{30}|AKIA[0-9A-Z]{16}|sk-ant-[\w-]{20}|xox[abpr]-[\w-]{10})"),
    "path on someone's computer": re.compile(r"/Users/(?!Shared\b)[a-z]\w*/|[A-Z]:\\Users\\\w+\\"),
    "link to the private repository": re.compile(r"github\.com[:/](olilarkin|iPlug3)/mgfx-dev\b", re.I),
}

dry_run = False
problems = []


def problem(text):
    """Stops a release. A dry run collects these and goes on."""
    if not dry_run:
        sys.exit(f"error: {text}")
    problems.append(text)
    print(f"  PROBLEM: {text}")


def step(text):
    print(f"\n==> {text}", flush=True)


def git(*args, env=None, stdin=None, cwd=ROOT, check=True):
    r = subprocess.run(["git", *args], cwd=cwd, input=stdin, capture_output=True, text=True,
                       env={**os.environ, **(env or {})})
    if check and r.returncode:
        sys.exit(f"error: git {' '.join(args)}\n{r.stderr.strip()}")
    return r.stdout.strip() if check else r


def number(version):
    return tuple(map(int, version.split(".")))


def check_source(commit):
    step("Checking the private repository")
    if git("branch", "--show-current") != "main":
        problem("not on main")
    if git("status", "--porcelain", "--untracked-files=no", "--ignore-submodules=untracked"):
        problem("there are uncommitted changes, which would not be published")
    git("fetch", "--quiet", "--no-tags", SOURCE, "main")
    if commit != git("rev-parse", "FETCH_HEAD"):
        problem(f"this commit is not the head of {SOURCE}/main")


def check_ci(commit):
    # The workflows ignore changes to documentation, so a commit that only edits
    # the changelog has no results of its own.
    while git("diff", "--name-only", f"{commit}^1", commit, check=False).stdout.split() == [CHANGELOG]:
        commit = git("rev-parse", f"{commit}^1")
        print(f"  only the changelog changed since {commit[:10]}: using its results")
    r = subprocess.run(["gh", "run", "list", "-R", CI_REPO, "--commit", commit, "--limit", "50",
                        "--json", "workflowName,status,conclusion"], capture_output=True, text=True)
    if r.returncode:
        return problem(f"could not read the CI results: {r.stderr.strip()}")
    latest = {}
    for run in json.loads(r.stdout):  # newest first
        latest.setdefault(run["workflowName"], run["conclusion"] or run["status"])
    for name in CI_WORKFLOWS:
        result = latest.get(name, "not run")
        print(f"  {name}: {result}")
        if result != "success":
            problem(f"CI for this commit: {name}: {result} ({CI_REPO})")


def newest_version(refs, before=None):
    """The newest x.y.z that has a tag in `refs`, optionally older than `before`."""
    versions = [t for ref in refs if (t := ref.removeprefix("refs/tags/v")) != ref
                and re.fullmatch(r"\d+\.\d+\.\d+", t)]
    return max((v for v in versions if not before or number(v) < number(before)), key=number, default=None)


def remote_refs(url):
    return dict(reversed(line.split("\t")) for line in git("ls-remote", url).splitlines())


def previous_release(url, version):
    """The head of the public main, or None for the first release."""
    step(f"Reading {url}")
    refs = remote_refs(url)
    newest = newest_version(refs)
    print(f"  newest release: {newest or 'none'}")
    if newest and number(version) <= number(newest):
        problem(f"{version} is not newer than {newest}")
    head = refs.get("refs/heads/main")
    if refs and not head:
        problem("the public repository has no main branch")
    if head:
        # By hash into FETCH_HEAD only: public tags stay out of this repository.
        git("fetch", "--quiet", "--no-tags", url, "refs/heads/main")
    return head


def changelog_section(text, name):
    """The text under the heading `## name`, or `## name (date)`."""
    m = re.search(rf"^## {re.escape(name)}(?: \(.*\))?[ \t]*\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    return m[1].strip() if m else ""


def changelog_at(commit):
    r = git("show", f"{commit}:{CHANGELOG}", check=False)
    return "" if r.returncode else r.stdout


def set_version(commit, version, index):
    """`commit`, or an unpublished child of it with the new version number, and the release notes."""
    step("Setting the version")
    text = git("show", f"{commit}:CMakeLists.txt") + "\n"
    new, count = VERSION_LINE.subn(rf"\g<1>{version}", text)
    if count != 1:
        sys.exit("error: no project(... VERSION x.y.z) in CMakeLists.txt")

    log = new_log = changelog_at(commit)
    # A release that is being repeated has its section already.
    if not (notes := changelog_section(log, version)):
        if notes := changelog_section(log, "Unreleased"):
            new_log = re.sub(r"^## Unreleased[ \t]*$", f"## Unreleased\n\n## {version} ({date.today()})", log, count=1, flags=re.M)
        else:
            last = git("describe", "--tags", "--abbrev=0", "--match", "published/v*", commit, check=False).stdout.strip()
            print(f"  commits since {last or 'the start'}:")
            print("    " + git("log", "--no-merges", "--format=%s", f"{last}..{commit}" if last else commit).replace("\n", "\n    "))
            problem(f"{CHANGELOG} says nothing under '## Unreleased'")
    print(notes)

    if new == text and new_log == log:
        return commit, notes
    git("read-tree", commit, env=index)
    replace("CMakeLists.txt", new, index)
    if new_log != log:
        replace(CHANGELOG, new_log, index)
    return git("commit-tree", git("write-tree", env=index), "-p", commit, "-m", f"Version {version}"), notes


def replace(path, text, index):
    blob = git("hash-object", "-w", "--stdin", stdin=text)
    git("update-index", "--add", "--cacheinfo", f"100644,{blob},{path}", env=index)


def public_tree(commit, index):
    step("Making the public tree")
    git("read-tree", commit, env=index)
    for line in EXCLUDE.read_text().splitlines():
        if not (pattern := line.split("#")[0].strip()):
            continue
        # --literal-pathspecs is off so that patterns can use wildcards.
        if git("rm", "-r", "--cached", "--quiet", "--", pattern, env=index, check=False).returncode:
            problem(f"{EXCLUDE.name}: nothing matches {pattern}")

    entries = [line.split(None, 3) for line in git("ls-files", "--stage", env=index).splitlines()]
    links = {path for mode, _, _, path in entries if mode == "160000"}

    # Keep only the published submodules, with URLs that need no SSH key.
    listing = git("config", "--blob", f"{commit}:.gitmodules", "--list")
    modules = {}
    for line in listing.splitlines():
        key, value = line.split("=", 1)
        name, field = key.removeprefix("submodule.").rsplit(".", 1)
        modules.setdefault(name, {})[field] = value
    text = ""
    for name, fields in modules.items():
        if fields["path"] in links:
            fields["url"] = re.sub(r"^git@github\.com:", "https://github.com/", fields["url"])
            text += f'[submodule "{name}"]\n' + "".join(f"\t{k} = {v}\n" for k, v in fields.items())
    if missing := links - {f["path"] for f in modules.values()}:
        problem(f"submodules without an entry in .gitmodules: {', '.join(sorted(missing))}")
    replace(".gitmodules", text, index)

    tree = git("write-tree", env=index)
    print(f"  {len(entries) - len(links)} files, {len(links)} submodules")
    return tree


def check_files(tree):
    step("Checking the files")
    files = {}
    for line in git("ls-tree", "-r", "-l", tree).splitlines():
        meta, path = line.split("\t", 1)
        mode, _, blob, size = meta.split()
        files[path] = (mode, blob, size)
    if "LICENSE" not in files:
        problem("there is no LICENSE file")

    folders = {str(p) for path in files for p in PurePosixPath(path).parents}
    excluded = [line.strip() for line in EXCLUDE.read_text().splitlines()
                if line.strip() and "/" not in line and not line.startswith("#")]
    stale = re.compile(rf"(?<![\w/])({'|'.join(map(re.escape, excluded))})/\w")
    mentions = {}

    for path, (mode, blob, size) in files.items():
        if mode == "160000":
            continue
        if int(size) > MAX_FILE:
            problem(f"{path}: {int(size) >> 20} MB")
        data = subprocess.run(["git", "cat-file", "blob", blob], cwd=ROOT, capture_output=True, check=True).stdout
        if b"\0" in data[:8000]:
            continue
        text = data.decode("utf-8", "replace")
        for what, pattern in FORBIDDEN.items():
            for m in pattern.finditer(text):
                problem(f"{path}:{text.count(chr(10), 0, m.start()) + 1}: {what}: {m[0]}")
        if path.endswith(".md"):
            # Links in the prose; code samples have lambdas that look like links.
            prose = re.sub(r"^```.*?^```|`[^`\n]*`(?!\])", lambda m: re.sub(r"[^\n]", " ", m[0]), text, flags=re.M | re.S)
            for m in re.finditer(r"\]\(([^)\s#]+)(?:#[^)\s]*)?\)", prose):
                if re.match(r"[a-z]+:", m[1]):
                    continue
                target = os.path.normpath(os.path.join(os.path.dirname(path), m[1]))
                if target not in files and target not in folders:
                    problem(f"{path}:{text.count(chr(10), 0, m.start()) + 1}: broken link: {m[1]}")
            if n := len(stale.findall(text)):
                mentions[path] = n
    for path, n in mentions.items():
        print(f"  note: {path} mentions excluded folders {n} times")


def run(command, cwd, log, env=None):
    with open(log, "a") as out:
        return subprocess.run(command, cwd=cwd, stdout=out, stderr=subprocess.STDOUT,
                              env={**os.environ, **(env or {})}).returncode == 0


def check_build(commit, work, version):
    step("Cloning without credentials")
    source, log = work / "mgfx", work / "log.txt"
    print(f"  log: {log}")
    git("init", "--quiet", str(source))
    (source / ".git/objects/info/alternates").write_text(git("rev-parse", "--path-format=absolute", "--git-path", "objects") + "\n")
    git("checkout", "--quiet", "--detach", commit, cwd=source)
    # No SSH, no credential helpers and no URL rewriting from the user's configuration
    anonymous = {"GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_SYSTEM": os.devnull,
                 "GIT_TERMINAL_PROMPT": "0", "GIT_SSH_COMMAND": "false"}
    update = ["git", "submodule", "update", "--init", "--recursive", "--depth", "1", "--jobs", "8"]
    if not run(update, source, log, anonymous):
        problem("the submodules cannot be cloned without an SSH key or credentials (see the log)")
        https = {**anonymous, "GIT_CONFIG_COUNT": "1", "GIT_CONFIG_KEY_0": "url.https://github.com/.insteadOf",
                 "GIT_CONFIG_VALUE_0": "git@github.com:"}
        if not run(update, source, log, https):
            return problem("the submodules cannot be cloned over HTTPS either")

    step("Building it and running its tests")
    cache = {"Darwin": "mac", "Windows": "win"}.get(platform.system(), "linux")
    options = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
               f"-DFETCHCONTENT_BASE_DIR={ROOT.parent / 'mgfx-cache' / cache}"]
    if subprocess.run("command -v ccache", shell=True, capture_output=True).returncode == 0:
        options += ["-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"]
    if not run(["cmake", "-S", source, "-B", work / "default", *options], work, log):
        problem("it does not configure with the default options (see the log)")
    build = work / "build"
    if not (run(["cmake", "-S", source, "-B", build, *options, "-DMGFX_BUILD_CLI=ON", "-DMGFX_STATIC=ON",
                 "-DMGFX_BUILD_TESTS=ON", "-DJSENGINE_BUILD_TESTS=OFF"], work, log)
            and run(["cmake", "--build", build], work, log)):
        return problem("it does not build (see the log)")
    # The CLI's tests use folders of their own. The others share the desktop, so they run in turn.
    with ThreadPoolExecutor() as pool:
        ctest = ["ctest", "--test-dir", build, "--output-on-failure", "--no-tests=error"]
        results = list(pool.map(lambda a: run([*ctest, *a[0]], work, work / a[1]),
                                [(["-R", "^mgfx_cli", "-j", "3"], "cli-tests.txt"), (["-E", "^mgfx_cli"], "tests.txt")]))
    for ok, name in zip(results, ("cli-tests.txt", "tests.txt")):
        text = (work / name).read_text()
        print("  " + (re.findall(r".*tests passed.*", text) or ["no result"])[-1])
        if not ok:
            problem(f"tests failed: {work / name}")
    cli = next((p for p in (build / "mgfx", build / "mgfx.exe") if p.is_file()), None)
    shown = subprocess.run([cli, "--version"], capture_output=True, text=True).stdout.strip() if cli else "no CLI"
    print(f"  {shown}")
    if shown != f"mgfx {version}":
        problem(f"the CLI reports '{shown}', not version {version}")


def github_repo(url):
    """owner/name, or None for a local repository, for trying this script out."""
    m = re.search(r"github\.com[:/]([^/]+/[^/]+?)(?:\.git)?/?$", url)
    return m and m[1]


def gh(repo, *args, stdin=None):
    return subprocess.run(["gh", *args, "-R", repo], input=stdin, capture_output=True, text=True)


def publish_notes(url, version, notes):
    """Makes the GitHub release, or updates its notes if a workflow made it first."""
    repo, tag = github_repo(url), f"v{version}"
    step(f"Release notes for {tag}")
    if not notes:
        print(f"  PROBLEM: {CHANGELOG} has no section for {version}")
        return False
    if previous := newest_version(remote_refs(url), before=version):
        notes += f"\n\n**Full Changelog**: https://github.com/{repo}/compare/v{previous}...{tag}"
    if dry_run:
        print(notes)
        return True
    edit = ("release", "edit", tag, "--notes-file", "-")
    r = gh(repo, *edit, stdin=notes)
    if r.returncode:
        r = gh(repo, "release", "create", tag, "--verify-tag", "--title", tag, "--notes-file", "-", stdin=notes)
    if r.returncode:  # a workflow can have made it in between
        r = gh(repo, *edit, stdin=notes)
    print(f"  PROBLEM: {r.stderr.strip()}" if r.returncode else f"  {r.stdout.strip()}")
    return not r.returncode


def wait_for_cli(repo, tag, wait=90 * 60):
    """The SHA-256 of the CLI for macOS in the GitHub release, once its workflow has finished."""
    workflow = RELEASE_WORKFLOWS[0]
    step(f"Waiting for {workflow} to add {MAC_CLI} to {tag}")
    deadline = time.monotonic() + wait
    error = "it took too long"
    while time.monotonic() < deadline:
        r = gh(repo, "run", "list", "--workflow", workflow, "--branch", tag, "--limit", "1", "--json", "status,conclusion,url")
        runs = json.loads(r.stdout) if not r.returncode else []
        if runs and runs[0]["status"] == "completed":
            if runs[0]["conclusion"] != "success":
                error = f"{runs[0]['conclusion']}: {runs[0]['url']}"
                break
            r = gh(repo, "release", "view", tag, "--json", "assets")
            if not r.returncode:
                digest = next((a["digest"] for a in json.loads(r.stdout)["assets"] if a["name"] == MAC_CLI), None) or ""
                if re.fullmatch(r"sha256:[0-9a-f]{64}", digest):
                    print(f"  {digest}")
                    return digest.removeprefix("sha256:")
                error = f"the release has no {MAC_CLI} with a SHA-256"
                break
        if r.returncode:  # perhaps only the network: try again
            print(f"  {r.stderr.strip()}")
        time.sleep(20)
    print(f"  PROBLEM: {error}")
    return None


def update_tap(tap, version, sha, work, check_only=False):
    """Points the Homebrew formula at `version`. With check_only, checks that this would work."""
    step(f"Checking {tap}" if check_only else f"Updating the Homebrew formula in {tap}")
    clone = work / ("tap-check" if check_only else "tap")
    r = git("clone", "--quiet", "--depth", "1", tap, str(clone), check=False)
    if r.returncode:
        return f"cannot clone the Homebrew tap: {r.stderr.strip()}"
    formula = clone / FORMULA
    text = formula.read_text() if formula.is_file() else ""
    if len(FORMULA_URL.findall(text)) != 1 or len(FORMULA_SHA.findall(text)) != 1:
        return f"{FORMULA} in the Homebrew tap does not have one URL and one sha256 to update"
    current = FORMULA_URL.search(text)[2]
    print(f"  the formula has {current}")
    if number(current) > number(version):
        return f"the Homebrew formula has {current}, which is newer than {version}"
    if check_only:
        r = git("push", "--dry-run", "--quiet", "origin", "HEAD", cwd=clone, check=False)
        return f"cannot push to the Homebrew tap: {r.stderr.strip()}" if r.returncode else None
    new = FORMULA_SHA.sub(rf'\g<1>{sha}"', FORMULA_URL.sub(rf"\g<1>{version}\g<3>", text))
    if new == text:
        print("  it is up to date")
        return None
    formula.write_text(new)
    print(git("diff", "--unified=0", cwd=clone))
    if dry_run:
        return None
    git("commit", "--quiet", "-m", f"mgfx {version}", "--", FORMULA, cwd=clone)
    r = git("push", "--quiet", "origin", "HEAD", cwd=clone, check=False)
    if r.returncode:
        return f"cannot push to the Homebrew tap: {r.stderr.strip()}"
    print(f"  pushed mgfx {version}")
    return None


def finish(url, tap, version, release, notes, work):
    """Everything after the pushes. True if it all worked."""
    tag, repo = f"v{version}", github_repo(url)
    if not repo:
        print(f"  {url} is not on GitHub: no release notes, binaries or Homebrew formula")
        return True
    again = f"scripts/publish-release.py {version} --finish"
    print(f"If this stops before the end, run: {again}")
    # Before the workflows get to it: they only make a release if there is none.
    results = [publish_notes(url, version, notes)]
    if dry_run:
        started = True
    else:
        started = [start_release(url, tag, release, workflow) for workflow in RELEASE_WORKFLOWS]
        results += started
        started = started[0]
    sha = wait_for_cli(repo, tag) if started else None
    results.append(bool(sha))
    if sha and (error := update_tap(tap, version, sha, work)):
        print(f"  PROBLEM: {error}")
        results.append(False)
    if not all(results):
        print(f"\n{tag} is published, but not everything after that worked. To try again:\n    {again}")
        return False
    return True


def start_release(url, tag, commit, workflow, wait=60):
    """Makes sure that `workflow` is running for `tag` in the public repository."""
    repo = github_repo(url)
    step(f"Waiting for {workflow} to start for {tag}")
    deadline = time.monotonic() + wait
    while True:
        r = gh(repo, "run", "list", "--workflow", workflow, "--branch", tag, "--commit", commit, "--json", "url")
        if r.returncode:
            break
        if runs := json.loads(r.stdout):
            print(f"  {runs[0]['url']}")
            return True
        if time.monotonic() >= deadline:
            print("  the tag did not start it: starting it by hand")
            r = gh(repo, "workflow", "run", workflow, "--ref", tag)
            if r.returncode:
                break
            print(f"  started: https://github.com/{repo}/actions/workflows/{workflow}")
            return True
        time.sleep(5)
    print(f"  PROBLEM: {r.stderr.strip()}\n  {tag} is published, but its GitHub release may be incomplete. If no run shows up, start one:\n"
          f"    gh workflow run {workflow} -R {repo} --ref {tag}")
    return False


def main():
    global dry_run, SOURCE, CI_REPO
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", help="the new version, x.y.z")
    parser.add_argument("--dry-run", action="store_true", help="run every check and push nothing")
    parser.add_argument("--commit", default="HEAD", help="commit to check instead of HEAD (dry runs only)")
    parser.add_argument("--public", default=PUBLIC, metavar="URL", help="public repository (default: %(default)s)")
    parser.add_argument("--source", default=SOURCE, metavar="REMOTE", help="remote of the private repository (default: %(default)s)")
    parser.add_argument("--ci-repo", default=CI_REPO, help="repository whose CI must have passed (default: %(default)s)")
    parser.add_argument("--tap", default=TAP, metavar="URL", help="Homebrew tap (default: %(default)s)")
    parser.add_argument("--finish", action="store_true",
                        help="for a version that is already published: its release notes, binaries and Homebrew formula")
    parser.add_argument("--skip-build", action="store_true", help="leave out the clone and build (dry runs only)")
    args = parser.parse_args()
    dry_run, SOURCE, CI_REPO = args.dry_run, args.source, args.ci_repo
    if not re.fullmatch(r"(0|[1-9]\d*)(\.(0|[1-9]\d*)){2}", args.version):
        parser.error("the version must look like 1.2.3")
    if not dry_run and (args.skip_build or args.commit != "HEAD"):
        parser.error("--skip-build and --commit are for dry runs")

    tag = f"v{args.version}"
    if args.finish:
        release = remote_refs(args.public).get(f"refs/tags/{tag}")
        if not release:
            sys.exit(f"error: {tag} is not published")
        git("fetch", "--quiet", "--no-tags", SOURCE, f"refs/tags/published/{tag}")
        notes = changelog_section(changelog_at("FETCH_HEAD"), args.version)
        work = Path(tempfile.mkdtemp(prefix=f"mgfx-{tag}-")).resolve()
        return 0 if finish(args.public, args.tap, args.version, release, notes, work) else 1

    head = git("rev-parse", f"{args.commit}^{{commit}}")
    check_source(head)
    check_ci(head)
    if git("ls-remote", SOURCE, f"refs/tags/published/{tag}"):
        problem(f"{SOURCE} already has the tag published/{tag}")
    parent = previous_release(args.public, args.version)

    # Kept, for the logs. It has no private files, only the public tree and its build.
    work = Path(tempfile.mkdtemp(prefix=f"mgfx-{tag}-")).resolve()
    index = {"GIT_INDEX_FILE": str(work / "index")}
    if github_repo(args.public) and (error := update_tap(args.tap, args.version, None, work, check_only=True)):
        problem(error)
    private, notes = set_version(head, args.version, index)
    tree = public_tree(private, index)
    check_files(tree)
    release = git("commit-tree", tree, *(["-p", parent] if parent else []), "-m", f"MGFX {args.version}")
    if not args.skip_build:
        check_build(release, work, args.version)

    step(f"Changes since the last release" if parent else "Contents of the first release")
    if parent:
        print(git("diff", "--stat=100", parent, release) or "  nothing changed")
    else:
        print(git("ls-tree", "--name-only", release))

    if dry_run:
        step(f"Dry run: nothing was pushed. Problems: {len(problems)}")
        for text in problems:
            print(f"  - {text}")
        return 1 if problems else 0

    step(f"Ready to publish {tag} to {args.public}")
    if input(f"Type {args.version} to publish: ").strip() != args.version:
        sys.exit("Nothing was pushed.")
    # A run that stops after the first push can be repeated: the version is then already set.
    if private != head:
        git("push", "--quiet", SOURCE, f"{private}:refs/heads/main")
        git("merge", "--quiet", "--ff-only", private)
    # Apart: v0.0.1 went out in one push with main, and GitHub started no workflow for the tag.
    git("push", "--quiet", args.public, f"{release}:refs/heads/main")
    git("push", "--quiet", args.public, f"{release}:refs/tags/{tag}")
    git("push", "--quiet", SOURCE, f"{private}:refs/tags/published/{tag}")
    print(f"Published {tag} ({release[:10]}) from {private[:10]}.")
    return 0 if finish(args.public, args.tap, args.version, release, notes, work) else 1


if __name__ == "__main__":
    sys.exit(main())
