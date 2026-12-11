# Windows PC

The Windows PC Raf is developed on. AGENTS.md's build rules ("Which build") use these paths and limits. Sessions running on Windows read this file and not the others in this folder.

- **Engine:** `D:\Programs\IDEs\Unreal\UE_5.8` (source under `Engine\Source`).
- **Editor build,** from PowerShell:
  `& "D:\Programs\IDEs\Unreal\UE_5.8\Engine\Build\BatchFiles\Build.bat" RafEditor Win64 Development "-Project=D:\Projects\UnrealEngine5\Raf\Raf.uproject" -WaitMutex`
  The compile check is the same command with `Raf` in place of `RafEditor`.
- **Is the editor open?** It is if `Get-Process UnrealEditor -ErrorAction SilentlyContinue` returns anything.
- **Launching and closing your editor, and the editor lock:** not set up here. `Scripts/editor-lock.sh` works only on the Mac and its Unreal MCP hook lets calls through here, so check by hand that no other checkout's editor is open.
- **Editor log:** `Saved/Logs/Raf.log` in the project.
- **Live Coding** is available. While the editor runs with it on, it blocks the editor build.
- **Headless terrain checks:** `UnrealEditor.exe` in `Engine\Binaries\Win64` takes the arguments in `Source/Raf/World/Generation.md`'s "Without opening the editor".
