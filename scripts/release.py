#!/usr/bin/env python3
"""Validate an immutable release tag and assemble source/header release assets."""
import argparse
import hashlib
import re
import shutil
import subprocess
from pathlib import Path


def git(*args):
    return subprocess.check_output(['git', *args], text=True).strip()


NUMBER = r'(0|[1-9][0-9]*)'
TAG = re.compile(r'v' + r'\.'.join([NUMBER] * 3) + r'(?:-(alpha|beta|rc)\.' + NUMBER + r')?')
CONFIG = 'include/zeroerr/internal/config.h'


def parse(tag):
    match = TAG.fullmatch(tag)
    if not match:
        raise ValueError('Expected vX.Y.Z or vX.Y.Z-{alpha,beta,rc}.N')
    major, minor, patch, stage, serial = match.groups()
    return (int(major), int(minor), int(patch),
            ('alpha', 'beta', 'rc', None).index(stage), int(serial or 0))


def version(text):
    numbers = []
    for part in ('MAJOR', 'MINOR', 'PATCH'):
        match = re.search(r'^#define ZEROERR_VERSION_' + part + r'\s+(\d+)\s*$', text, re.M)
        if not match:
            raise ValueError('Missing version macro: ' + part)
        numbers.append(str(int(match.group(1))))
    suffix = re.search(r'^#define ZEROERR_VERSION_SUFFIX "([^"]*)"', text, re.M)
    return 'v' + '.'.join(numbers) + (suffix[1] if suffix else '')


def check_versions(tag, sha):
    parse(tag)
    for path in (CONFIG, 'zeroerr.hpp'):
        if version(git('show', sha + ':' + path)) != tag:
            raise ValueError('Tag does not match version in ' + path)


def validate(tag, expected_sha=None):
    parse(tag)
    sha = git('rev-parse', '--verify', 'refs/tags/' + tag + '^{commit}')
    if expected_sha and sha != expected_sha:
        raise ValueError('Release tag moved after validation')
    if subprocess.call(['git', 'merge-base', '--is-ancestor', sha, 'refs/remotes/origin/master']):
        raise ValueError('Release commit must already be merged into master')
    check_versions(tag, sha)
    return sha


def package(tag, sha, output):
    # Refuse dirty/different checkouts and existing directories; never overwrite assets.
    if git('rev-parse', 'HEAD') != sha or git('status', '--porcelain', '--untracked-files=no'):
        raise ValueError('Packaging requires a clean checkout of the validated commit')
    output.mkdir(parents=True, exist_ok=False)
    shutil.copyfile('zeroerr.hpp', output / 'zeroerr.hpp')
    for fmt, suffix in [('tar.gz', 'tar.gz'), ('zip', 'zip')]:
        subprocess.run(['git', 'archive', '--format=' + fmt, '--prefix=zeroerr-' + tag[1:] + '/',
                        '--output=' + str(output / ('zeroerr-' + tag[1:] + '.' + suffix)), sha], check=True)
    checksums = [hashlib.sha256(p.read_bytes()).hexdigest() + '  ' + p.name
                 for p in sorted(output.iterdir())]
    (output / 'SHA256SUMS').write_text('\n'.join(checksums) + '\n', encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tag')
    parser.add_argument('--expected-sha')
    parser.add_argument('--github-output', type=Path)
    parser.add_argument('--package', type=Path)
    args = parser.parse_args()
    sha = validate(args.tag, args.expected_sha)
    if args.github_output:
        with args.github_output.open('a', encoding='utf-8') as stream:
            stream.write('sha=' + sha + '\ntag=' + args.tag + '\n')
    if args.package:
        package(args.tag, sha, args.package)
    print(args.tag + ': ' + sha)


if __name__ == '__main__':
    main()
