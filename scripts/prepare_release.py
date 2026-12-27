"""Prepare a reviewed release on dev or validate a promotion on master."""
import argparse
import re
import subprocess
from pathlib import Path

from release import CONFIG, check_versions, git, parse, version


def next_tag(current, bump, custom=''):
    numbers = list(parse(current)[:3])
    if bump == 'custom':
        tag = custom if custom.startswith('v') else 'v' + custom
    else:
        if custom:
            raise ValueError('Only custom accepts a version')
        index = ('major', 'minor', 'patch').index(bump)
        numbers[index] += 1
        numbers[index + 1:] = [0] * (2 - index)
        tag = 'v' + '.'.join(map(str, numbers))
    if parse(tag) <= parse(current):
        raise ValueError('Version must increase from ' + current)
    return tag


def prepare(bump, custom):
    path = Path(CONFIG)
    text = path.read_bytes().decode()
    current = version(text)
    tag = next_tag(current, bump, custom)
    if git('tag', '--list', tag):
        raise ValueError('Tag already exists: ' + tag)
    for part, number in zip(('MAJOR', 'MINOR', 'PATCH'), parse(tag)[:3]):
        text = re.sub(r'(#define ZEROERR_VERSION_' + part + r' )[0-9]+',
                      lambda m: m[1] + str(number), text)
    suffix = tag.removeprefix(tag.split('-')[0])
    text = re.sub(r'#define ZEROERR_VERSION_SUFFIX "[^"]*"',
                  '#define ZEROERR_VERSION_SUFFIX "' + suffix + '"', text)
    if version(text) != tag:
        raise ValueError('Cannot update version macros')
    path.write_bytes(text.encode())
    subprocess.run(['cmake', '-P', 'scripts/gen-single-file.cmake'], check=True)
    if version(Path('zeroerr.hpp').read_text()) != tag:
        raise ValueError('Generated header has wrong version')

    # master merge commits may not be ancestors of dev.
    changes = git('log', '--no-merges', '--format=- %s (%h)', 'origin/master..HEAD')
    changelog = Path('CHANGELOG.md')
    previous = changelog.read_text() if changelog.exists() else ''
    changelog.write_text('## ' + tag + '\n\n' + (changes or '- Version update') +
                         '\n' + ('\n' + previous if previous else ''), encoding='utf-8')
    Path('RELEASE_VERSION').write_text(tag + '\n')
    return tag


def promotion():
    tag = Path('RELEASE_VERSION').read_text().strip()
    check_versions(tag, 'HEAD')
    if git('rev-parse', 'HEAD') != git('rev-parse', 'origin/master'):
        raise ValueError('Promotion is no longer the tip of master')
    if git('tag', '--list', tag):
        raise ValueError('Tag already exists: ' + tag)
    return tag


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['major', 'minor', 'patch', 'custom', 'promotion'])
    parser.add_argument('--custom', default='')
    parser.add_argument('--github-output', type=Path)
    args = parser.parse_args()
    tag = promotion() if args.action == 'promotion' else prepare(args.action, args.custom)
    if args.github_output:
        with args.github_output.open('a') as output:
            print('tag=' + tag, file=output)
    print(tag)
