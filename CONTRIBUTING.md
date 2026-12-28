# Contributing to diva3ds

Thanks for your interest in improving diva3ds! This guide explains how to
prepare commits and pull requests so changes are easy to review and safe to
distribute.

## Ground rules (read first)

1. **Never commit game files or game-derived assets.** No ISO images, CPK
   archives, `EBOOT`/`diva.elf`, extracted textures/audio/models, save files,
   translation packs or logs/dumps containing game content. Your `.gitignore`
   already blocks most of these, but check `git status` before committing.
2. **Do not commit builds** (`*.3dsx`, `*.cia`, `*.elf`, `build/`, `dist/`).
3. **One logical change per pull request.** Keep unrelated cleanups, formatting
   or refactors in separate PRs.
4. **Keep the build clean.** There are no warnings allowed: the project compiles
   with `-Wall -Wextra -Werror`.
5. By contributing you agree that your code is published under the repository's
   MIT license (see [`LICENSE`](LICENSE)).

## Commit messages

The project uses [Conventional Commits](https://www.conventionalcommits.org/):

```text
<type>(<optional scope>): <summary>

<optional body: what changed and why>

<optional footer: Refs #123 / Fixes #123>
```

- **Types:** `feat`, `fix`, `perf`, `refactor`, `docs`, `test`, `build`, `chore`.
- **Scopes** (optional, use the area you touched): `render`, `audio`, `ui`,
  `platform`, `formats`, `game`, `tools`, `installer`, `docs`, `o3ds`, `pc`.
- **Summary:** imperative mood, lowercase, no trailing period, up to ~72
  characters — e.g. `fix(render): keep HUD cleared after pause`.
- **Body:** explain *what* and *why* (not just "fix bug"); wrap at ~72 columns.
  Mention measurable effects when relevant (FPS, memory, repro steps).
- **Footer:** reference issues with `Fixes #N` / `Refs #N`.
- **Do not** mix unrelated changes or reformat untouched files in the same
  commit. If a change needs explanation, add it in the body or in the PR.

Examples:

```text
feat(audio): add NDSP channel for result voice

fix(ui): correct difficulty button spacing on Old 3DS

perf(render): cache static HUD tiles between frames

docs: document --skip-cpk and xdelta translation flow
```

Optionally make Git remind you of the format:

```bash
git config commit.template .gitmessage   # not enabled by default
```

## Branches and pull requests

1. Create a topic branch from `main`:
   - `feat/<short-name>` for new features,
   - `fix/<short-name>` for bug fixes,
   - `docs/<short-name>` for documentation.
   Avoid working directly on `main`.
2. Make focused commits (see above) and keep the branch up to date with `main`.
3. Open a pull request using the template (`.github/pull_request_template.md`).
   Fill in:
   - **Summary / motivation** — what problem it solves;
   - **What changed** — files/areas (and screenshots for visible UI changes);
   - **How tested** — tick the checks you ran;
   - **Legal checklist** — confirm no game files/assets/builds are included.
4. PR title follows the same convention as a commit, e.g.
   `fix(platform): guard zero-length flushes on Old 3DS`.

### Checks before requesting review

- [ ] `make pc` passes (CPK/ADX/mixer/game logic/headless tests; needs `AFS`).
- [ ] `make smoke` passes.
- [ ] `make 3ds` and `make 3ds-o3ds` build without warnings.
- [ ] If you touched rendering/input/audio, tested on a real console or in
      Azahar (state which: Old 3DS / New 3DS / Azahar version).
- [ ] `git diff --cached --stat` contains no game data, builds or unrelated
      files.
- [ ] GitHub Actions CI (`.github/workflows/ci.yml`: `lint` and `pc-build`)
      passes on the pull request.
- [ ] Docs (`README.md`, `README_3DS.txt`, `input/README.txt`) updated if
      behaviour, flags or SD layout changed. `README.md` keeps **English first**,
      Russian below.

## Code style

- C11 (`gnu11` on 3DS), 2-space indentation, match the style of the surrounding
  file; avoid unrelated reformatting.
- Keep functions small and focused; state clear ownership of allocated memory
  (`malloc`/`free`, `linearAlloc`/`linearFree` on 3DS).
- Validate input and guard array bounds; no new compiler warnings, no debug
  `printf` left in code paths that run on hardware.
- Prefer existing helpers (`art.c`/`ui.c` drawing primitives, CPK/IGB/DSC
  parsers, `audio_engine`) over new dependencies.
- Python tools: standard library unless a tool already documents its
  requirements (e.g. `tools/banner_gltf.py` uses `numpy`/`Pillow`).
- Do not add new external libraries or binary blobs without discussing it in
  an issue first.

## Reporting bugs

Open an issue with the console model (Old/New 3DS, 2DS), whether it was tested
on hardware or in Azahar (version), steps to reproduce and the tail of
`<SD>:/diva3ds/m10.log`. Do **not** attach copyrighted game files; logs are
usually enough.

---

## Русский (кратко)

- **Не коммитьте файлы игры**: ISO, CPK, `EBOOT`/`diva.elf`, извлечённые
  текстуры/звук/модели, сохранения, переводы, сборки (`*.3dsx`, `*.cia`,
  `*.elf`, `build/`, `dist/`).
- **Коммиты** — по [Conventional Commits](https://www.conventionalcommits.org/):
  `type(scope): краткое описание` (`feat`, `fix`, `perf`, `refactor`, `docs`,
  `test`, `build`, `chore`), тело — что и зачем, ссылки `Fixes #N`.
- **PR**: одна логическая правка на PR, ветка от `main` (`feat/...`, `fix/...`,
  `docs/...`), заполните шаблон `.github/pull_request_template.md`, приложите
  скриншоты для изменений интерфейса.
- **Перед ревью**: `make pc`, `make smoke`, `make 3ds`, `make 3ds-o3ds` без
  предупреждений; проверка на консоли или в Azahar для изменений рендера,
  ввода и звука.
- Документация: `README.md` — сначала английский, русский ниже.
