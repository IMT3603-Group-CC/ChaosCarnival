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
