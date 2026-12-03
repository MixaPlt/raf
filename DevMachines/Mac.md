# Mac

The Mac Raf is developed on, a laptop. AGENTS.md's build rules ("Which build") use these paths and limits. Sessions running on macOS read this file and not the others in this folder.

- **Engine:** `/Users/Shared/Epic Games/UE_5.8` (source under `Engine/Source`).
- **Editor build,** from the repo root:
  `"/Users/Shared/Epic Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh" RafEditor Mac Development -Project="$PWD/Raf.uproject" -WaitMutex`
  The compile check is the same command with `Raf` in place of `RafEditor`.
- **Is the editor open?** It is if `pgrep -fl UnrealEditor` shows an `UnrealEditor` process without `-game` in its command line (ignore `UnrealEditorServices` and build tools).
- **Editor log:** `~/Library/Logs/Unreal Engine/RafEditor/Raf.log`. The project's `Saved/Logs` doesn't exist here.
- **No Live Coding:** Unreal Build Tool enables it only on 64-bit Windows, so a C++ change reaches the editor, and so PIE, only through the editor build. Building `RafEditor` while an editor of this engine runs hot-reloads into it, which isn't safe, so the editor must be closed first.
- **Run button:** the `raf-run` mod (`.claude/skills/raf-run/`) builds `RafEditor` with `-NoHotReloadFromIDE` and opens the editor with `open -n`, from the engine at `/Users/Shared/Epic Games/UE_<EngineAssociation>`.
- **Headless terrain checks:** the World README's "Without opening the editor" has the command.
- **Log noise:** `LogAudioMixerAudioUnit: Warning: Error querying Sample Rate` at every PIE start comes from CoreAudio, not Raf.
- **It's a laptop.** It sleeps when the lid closes, which kills builds, workflows and subagents mid-run, so keep long runs short and ask the user to keep the lid open. Its Low Power energy mode slows PIE's terrain building 5-15x and makes timings noisy, so check `pmset -g custom` before comparing performance.
