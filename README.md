# Chaos-Carnival

## Git setup

Install [Git LFS](https://git-lfs.com/) before cloning, then run these commands
from the repository to enable LFS and download binary assets:

```sh
git lfs install --local
git lfs pull
```

Unreal assets, maps, and common source art/media formats use LFS through
`.gitattributes`. Commit and push them normally.

Keep `Content`, `SourceArt`, `Config`, `Source`, project/plugin descriptors,
and platform resources in `Build` under version control. Generated engine
directories and IDE project files are ignored; regenerate project files from
`ChaosCarnival.uproject` after cloning.

## Continuous integration

The [CI workflow](.github/workflows/ci.yml) runs on GitHub-hosted Ubuntu runners
for pull requests, pushes to `main`, and manual runs from the Actions tab.
No Unreal installation, self-hosted runner, or repository secrets are required.

It checks:

- JSON syntax, including Unreal project/plugin descriptors and UTF-16 config files.
- Required game/editor target files and module build rules are tracked.
- Unresolved merge-conflict markers in tracked source, configuration, and documentation.
- Committed Git LFS pointers with `git lfs fsck --pointers HEAD`.
- GitHub Actions workflow syntax with actionlint 1.7.12.

Binary LFS assets are not downloaded. These checks do not verify that LFS objects
have been uploaded, compile C++, validate Blueprints, or run/package the game.
Unreal Engine 5.8 is required to add those checks later.

Run the repository checks locally with Python 3 and Git LFS installed:

```sh
python scripts/ci/check_repository.py
git lfs fsck --pointers HEAD
```

The Python check reads tracked files from your working tree; the LFS check
examines the committed `HEAD`. New files must be staged to be included in the
Python check. Once the workflow is pushed and has run, `Repository checks` can
be required in the branch protection rule for `main`.
