# raf-run

A Claude Code mod: a Run button right of the message box in the desktop app's Code tab. It builds `RafEditor` for the session's checkout (its worktree, or the main checkout) and opens the Unreal editor on that checkout's `Raf.uproject`. Mac only.

## Files

- `hooks/register.tsx`: state, the build and launch, the `/raf-run` command, and the cell beside the message box.
- `hooks/button.tsx`: draws the button and posts a click to `register.tsx`.
- `types/index.d.ts`: the state contract.
- `hooks/run.test.tsx`: tests.

## How it works

- Every session runs its own copy, so the button launches that session's checkout.
- Click (or `/raf-run`): builds with `Build.sh RafEditor Mac Development -NoHotReloadFromIDE`, then `open -n -a UnrealEditor.app --args <checkout>/Raf.uproject`. Without `-NoHotReloadFromIDE` the build hot-reloads into any open editor of this engine.
- The engine is `/Users/Shared/Epic Games/UE_<EngineAssociation>`, from `Raf.uproject`.
- Every 3 s it follows the session's directory and reads `ps` for editors (not `-game` runs). An editor whose command line names this checkout's `Raf.uproject` is this checkout's.
- Labels: `▶ Run`, `Building m:ss`, `● Running` (click does nothing), `✕ Build failed` (errors go to the transcript; click retries).
- Red while an editor of another checkout is open. Clicking still builds and launches.

## Testing

From this folder, with the desktop app's Claude Code build (the `claude` on PATH may be older):

```bash
claude plugin validate .
```

```bash
claude plugin test .
```

By hand: in a worktree session click Run. It builds, then opens an editor whose title names the worktree; another open editor is left alone. Click again: nothing new opens. With the main checkout's editor open, the button is red.

## Not done yet

- An editor opened without `Raf.uproject` on its command line counts as another checkout's. If it is this checkout's, a click rebuilds the binaries it has loaded.
- Only one editor holds the Unreal MCP server's port, so MCP stays with the editor that opened first.
- A mod reload during a build stops the build.
