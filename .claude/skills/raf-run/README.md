# raf-run

A Claude Code mod: a Run button right of the message box in the desktop app's Code tab. It builds `RafEditor` for the session's checkout (its worktree, or the main checkout) and opens the Unreal editor on that checkout's `Raf.uproject`. Mac only.

## Files

- `hooks/register.tsx`: state, the build and launch, the `/raf-run` command, and the cell beside the message box.
- `hooks/button.tsx`: draws the button and posts a click to `register.tsx`.
- `types/index.d.ts`: the state contract.
- `hooks/run.test.tsx`: tests.

## How it works

- Every session runs its own copy, so the button launches that session's checkout.
- Click (or `/raf-run`): takes the editor lock (`Scripts/editor-lock.sh take`, see AGENTS.md), builds with `Build.sh RafEditor Mac Development -NoHotReloadFromIDE`, takes the lock again (a long build can outlast it), then `open -n -a UnrealEditor.app --args <checkout>/Raf.uproject`. Without `-NoHotReloadFromIDE` the build hot-reloads into any open editor of this engine.
- The engine is `/Users/Shared/Epic Games/UE_<EngineAssociation>`, from `Raf.uproject`.
- Every 3 s it follows the session's directory and reads `ps` for editors (not `-game` runs or commandlets). An editor whose command line names this checkout's `Raf.uproject` is this checkout's.
- Labels: `▶ Run`, `Building m:ss`, `● Running` (click does nothing), `✕ Build failed` (errors go to the transcript; click retries).
- Red while an editor of another checkout is open. A click then refuses, as it does while another checkout holds the lock, and a toast says why.

## Testing

From this folder, with the desktop app's Claude Code build (the `claude` on PATH may be older):

```bash
claude plugin validate .
```

```bash
claude plugin test .
```

By hand: with no editor open, click Run in a worktree session. It builds, then opens an editor whose title names the worktree. Click again: nothing new opens. In another worktree's session the button is red, and a click refuses with a toast.

## Not done yet

- A mod reload during a build stops the build.
