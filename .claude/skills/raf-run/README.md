# raf-run

A Claude Code mod: a Run button right of the message box in the desktop app's Code tab. It builds `RafEditor` for the session's checkout (its worktree, or the main checkout) and opens the Unreal editor on that checkout's `Raf.uproject`. Mac and Windows.

## Files

- `hooks/register.tsx`: state, the build and launch, the `/raf-run` command, and the cell beside the message box.
- `hooks/button.tsx`: draws the button and posts a click to `register.tsx`.
- `types/index.d.ts`: the state contract.
- `hooks/run.test.tsx`: tests.

## How it works

- Every session runs its own copy, so the button launches that session's checkout.
- Click (or `/raf-run`): builds `RafEditor` with `-NoHotReloadFromIDE`, then opens the editor detached, so it outlives the session. Without `-NoHotReloadFromIDE` the build hot-reloads into any open editor of this engine.
  - Mac: `Build.sh RafEditor Mac Development`, then `open -n -a UnrealEditor.app --args <checkout>/Raf.uproject`.
  - Windows: `Build.bat RafEditor Win64 Development` through `cmd`, then `UnrealEditor.exe` through WMI (`Win32_Process.Create`), since a child of the session closes with it. Quoted paths reach `cmd` and PowerShell in environment variables: `cmd` misreads the quotes a spawn adds.
- The engine is the one `Raf.uproject`'s `EngineAssociation` names: `/Users/Shared/Epic Games/UE_<version>` on a Mac; on Windows the launcher's `InstalledDirectory` under `HKLM\SOFTWARE\EpicGames\Unreal Engine\<version>`.
- Every 3 s it follows the session's directory (one outside any Raf checkout keeps the last checkout) and lists editors (not `-game` runs or commandlets): `ps` on a Mac; on Windows `tasklist`, then PowerShell for their command lines only while one runs. An editor whose command line names this checkout's `Raf.uproject` is this checkout's (on Windows in either slash and any case).
- Labels: `▶ Run`, `Building m:ss`, `● Running` (click does nothing), `✕ Build failed` (errors go to the transcript; click retries).
- Red while an editor of another checkout is open (AGENTS.md, Your editor). A click then refuses with a toast, and so does the launch if one opened during the build.

## Testing

From this folder, with the desktop app's Claude Code build (the `claude` on PATH may be older):

```bash
claude plugin validate .
```

```bash
claude plugin test .
```

By hand, on each OS: with no editor open, click Run in a worktree session. It builds, then opens an editor whose title names the worktree. Click again: nothing new opens. In another worktree's session the button is red, and a click refuses with a toast.

## Not done yet

- A mod reload during a build stops the build.
