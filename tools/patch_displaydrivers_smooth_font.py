"""Apply the project-owned M5GFX fixed-cell AA patch, without changing gitlinks.

PlatformIO: add pre:tools/patch_displaydrivers_smooth_font.py to extra_scripts.
Standalone: python -B tools/patch_displaydrivers_smooth_font.py [--check]
The patch is pinned to the public DisplayDrivers revision already in this repo.
Unknown/partially modified backends fail closed instead of being overwritten.
"""
from pathlib import Path
import argparse
import subprocess

PINNED_REVISION = '79d2dc757d0684a3f63ab027920edd152972f93f'
try:
    ROOT = Path(__file__).resolve().parents[1]
except NameError:
    # PlatformIO/SCons executes extra scripts without a module __file__.
    Import('env')
    ROOT = Path(env.subst('$PROJECT_DIR')).resolve()
PATCH = ROOT / 'tools/patches/displaydrivers-smooth-font.patch'


def git(directory, *args):
    return subprocess.run(['git', '-C', str(directory), *args], capture_output=True, text=True)


def apply_diff(directory, patch=PATCH, check_only=False):
    forward = git(directory, 'apply', '--check', str(patch))
    if forward.returncode:
        reverse = git(directory, 'apply', '--reverse', '--check', str(patch))
        if not reverse.returncode:
            return 'already applied'
        raise RuntimeError('DisplayDrivers AA patch conflicts with local changes; refusing overwrite.\n' + forward.stderr)
    if check_only:
        return 'ready to apply'
    applied = git(directory, 'apply', str(patch))
    if applied.returncode:
        raise RuntimeError(applied.stderr)
    return 'applied'


def apply(root=ROOT, check_only=False):
    directory = Path(root) / 'lib/DisplayDrivers'
    head = git(directory, 'rev-parse', 'HEAD')
    if head.returncode or head.stdout.strip() != PINNED_REVISION:
        raise RuntimeError('DisplayDrivers revision changed or submodule missing; review AA patch before building.')
    result = apply_diff(directory, Path(root) / 'tools/patches/displaydrivers-smooth-font.patch', check_only)
    print('DisplayDrivers fixed-cell AA:', result)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Validate without modifying the submodule')
    args = parser.parse_args()
    apply(check_only=args.check)
else:
    # SCons may supply Import as either a global or a builtin. Ordinary test
    # imports do not have it and must remain side-effect free.
    try:
        Import('env')
    except NameError:
        pass
    else:
        apply(Path(env.subst('$PROJECT_DIR')))
