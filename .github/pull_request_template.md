## Summary

<!-- What problem does this PR solve and why? Link related issues: Fixes #... -->

## What changed

<!-- Bullet list of the main changes and affected areas (render / audio / ui / platform / formats / game / tools / installer / docs). -->

-

## How it was tested

<!-- Tick what applies and add details (console model, Azahar version, log lines). -->

- [ ] `make pc` passes (needs `AFS`)
- [ ] `make smoke` passes
- [ ] `make 3ds` builds without warnings
- [ ] `make 3ds-o3ds` builds without warnings
- [ ] Checked on hardware (Old 3DS / New 3DS / 2DS) or in Azahar (version: )
- [ ] Docs updated if behaviour/flags/SD layout changed

## Screenshots (for visible UI changes)

<!-- Attach before/after screenshots if the change affects menus, rendering or HUD. -->

## Checklist

- [ ] One logical change; branch based on `main`; commits follow Conventional Commits (`type(scope): summary`)
- [ ] No game files or game-derived assets in the diff (ISO, CPK, EBOOT/ELF, textures, audio, models, saves, translations)
- [ ] No build outputs committed (`*.3dsx`, `*.cia`, `*.elf`, `build/`, `dist/`)
- [ ] No unrelated reformatting or changes
- [ ] New code is covered by tests where possible (`tests/`)
