# Setting up a development machine

What every computer Raf is developed on needs besides the engine. Everyday work doesn't need this file: read it when setting up a computer, or when one of these turns out to be missing.

- **Clone with submodules:** `git clone --recurse-submodules`, with Git LFS installed. `Content/` and `SourceArt/` are private repos (`raf-content`, `raf-sourceart`), so the account needs access to them. Then run `git config core.hooksPath .githooks`, which turns on the guard against pushing assets to this public repo and fills new worktrees' submodules, and `git config push.recurseSubmodules check`.
- **Stop on Shift+Esc.** In the editor, Esc is PIE's Stop shortcut, which the editor checks before the game sees the key, so the in-game menu never opens. Rebind Stop to Shift+Esc in Editor Preferences > General > Keyboard Shortcuts > Play World. It's a per-user setting: a project `[ProjectDefinedChords]` entry in `DefaultEditorSettings.ini` had no effect in 5.8.
- **Unreal MCP starts with the editor:** Auto Start Server is on in Editor Preferences > Model Context Protocol. It's a per-user setting.
- **`gh reviewer`,** which posts Claude's reviews as `raf-code-reviewer[bot]` (the independent-review skill uses it), is set up on each computer, in `~/.config/gh-apps`.
- **A file in this folder,** named after the computer's OS, with the same entries as the others: engine path, editor build, how to tell the editor is open, launching and closing it, the editor lock, editor log, Live Coding, and headless terrain checks.
