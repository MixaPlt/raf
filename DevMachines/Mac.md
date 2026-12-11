# Mac

The Mac Raf is developed on, a laptop. AGENTS.md's build rules ("Which build") use these paths and limits. Sessions running on macOS read this file and not the others in this folder.

- **Engine:** `/Users/Shared/Epic Games/UE_5.8` (source under `Engine/Source`).
- **Editor build,** from the repo root:
  `"/Users/Shared/Epic Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh" RafEditor Mac Development -Project="$PWD/Raf.uproject" -WaitMutex`
  The compile check is the same command with `Raf` in place of `RafEditor`. One changed file takes about 20 s, and the compile check about 35 s.
  In a worktree, add `-NoHotReloadFromIDE`: without it the build hot-reloads into any running editor of this engine, another checkout's included, and comes out as `libUnrealEditor-Raf-0001.dylib` (rebuild with the flag and delete that file).
- **Is your checkout's editor open?** It is if `pgrep -fl UnrealEditor` shows an `UnrealEditor` process whose command line names your checkout's `Raf.uproject` (ignore `-game` runs, `-run=` commandlets, `UnrealEditorServices` and build tools); `Scripts/editor-lock.sh status` lists them.
- **Launching your editor:** build `RafEditor` (above), then take the editor lock and, from the checkout's root, `open -n "/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor.app" --args "$PWD/Raf.uproject"`. It boots in about a minute and serves Unreal MCP on port 8000. A worktree's `Saved/` is its own, so its editor starts with default editor preferences.
- **Closing your editor:** save, then `kill -TERM <pid>`; it quits in about 5 s without a save dialog, dropping unsaved changes. While its editor is closed, a lock lasts 10 minutes from its last `take`, so `take` again before closing to rebuild.
- **Editor log:** `~/Library/Logs/Unreal Engine/RafEditor/Raf.log`, in UTC, whichever checkout the editor opened; older runs are `Raf-backup-<date>.log` beside it. The project's `Saved/Logs` doesn't exist here.
- **No Live Coding:** Unreal Build Tool enables it only on 64-bit Windows, so a C++ change reaches the editor, and so PIE, only through the editor build. Building `RafEditor` while an editor of this engine runs hot-reloads into it, which isn't safe, so the editor must be closed first.
- **Headless terrain checks:** `Source/Raf/World/Generation.md`'s "Without opening the editor" has the command.
- **Log noise:** `LogAudioMixerAudioUnit: Warning: Error querying Sample Rate` at every PIE start comes from CoreAudio, not Raf.
- **It's a laptop.** It sleeps when the lid closes, which kills builds, workflows and subagents mid-run, so keep long runs short and ask the user to keep the lid open. Its Low Power energy mode slows PIE's terrain building 5-15x and makes timings noisy, so check `pmset -g custom` before comparing performance (`powermode` 1 under AC Power is Low Power) and say which mode the numbers came from. The setting is the user's.
