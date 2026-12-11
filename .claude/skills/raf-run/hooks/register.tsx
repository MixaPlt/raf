import { atom, read, update } from 'claude-code'
import type { EngineInterface, Register, Timer } from 'claude-code'

import type { ButtonProps, RunPhase, RunState } from '../types'

const IDLE: RunState = { cwd: '', root: null, phase: 'idle', startedAt: 0, elapsed: 0, isOtherOpen: false }
const run = atom({ plugin: 'raf-run', key: 'run' } as const, IDLE, { shape: 'run-2' })

const EDITOR_BINARY = '/UnrealEditor.app/Contents/MacOS/UnrealEditor'

function project(root: string) {
  return `${root}/Raf.uproject`
}

/** The engine folder from Raf.uproject's EngineAssociation; null when the file isn't there. */
async function enginePath($: EngineInterface, root: string): Promise<string | null> {
  try {
    const uproject = JSON.parse(await $.fs.read(project(root)))
    return `/Users/Shared/Epic Games/UE_${uproject.EngineAssociation}`
  } catch {
    return null
  }
}

/** The checkout root of a Raf checkout on a Mac; null otherwise. */
async function findRoot($: EngineInterface, cwd: string): Promise<string | null> {
  if ((await $.session.machine()).sysname !== 'Darwin') {
    return null
  }
  const git = await $.process.run(['git', 'rev-parse', '--show-toplevel'], { cwd })
  const root = git.stdout.trim()
  if (git.exitCode !== 0 || root === '' || (await enginePath($, root)) === null) {
    return null
  }
  return root
}

/** Open editors (not -game runs or commandlets), by command line: one opened on this checkout names its Raf.uproject. */
async function editors($: EngineInterface, root: string) {
  const { stdout } = await $.process.run(['ps', '-axww', '-o', 'command'])
  const lines = stdout
    .split('\n')
    .filter(line => line.includes(EDITOR_BINARY) && !line.includes(' -game') && !line.includes(' -run='))
  const isMine = (line: string) => line.includes(project(root))

  return { isMineOpen: lines.some(isMine), isOtherOpen: lines.some(line => !isMine(line)) }
}

/** Follows the session's directory, then reads which editors are open and how long the build has run. */
async function refresh($: EngineInterface) {
  const cwd = await $.session.cwd()
  if (cwd !== (await read($, run)).cwd) {
    const root = await findRoot($, cwd)
    await update($, run, (s): RunState => ({ ...s, cwd, root }))
  }
  const { root } = await read($, run)
  if (root === null) {
    return
  }
  const { isMineOpen, isOtherOpen } = await editors($, root)
  const now = await $.clock.now()
  // From the state as it is now: a build may have started or ended during `ps`.
  await update($, run, (s): RunState => {
    const phase: RunPhase =
      s.phase === 'building' ? 'building'
      : isMineOpen ? 'running'
      : s.phase === 'running' ? 'idle'
      : s.phase
    const elapsed = phase === 'building' ? Math.floor((now - s.startedAt) / 1000) : s.elapsed
    return phase === s.phase && isOtherOpen === s.isOtherOpen && elapsed === s.elapsed
      ? s
      : { ...s, phase, isOtherOpen, elapsed }
  })
}

async function build($: EngineInterface, root: string, engine: string, startedAt: number) {
  let output = ''
  let code: number | null = null
  try {
    // -NoHotReloadFromIDE: without it the build hot-reloads into any open editor of this engine.
    const child = $.process.spawn({
      argv: [
        `${engine}/Engine/Build/BatchFiles/Mac/Build.sh`,
        'RafEditor', 'Mac', 'Development',
        `-Project=${project(root)}`, '-WaitMutex', '-NoHotReloadFromIDE',
      ],
      cwd: root,
    })
    for await (const { text } of child) {
      output = (output + text).slice(-20000)
      const elapsed = Math.floor(((await $.clock.now()) - startedAt) / 1000)
      await update($, run, (s): RunState => (s.elapsed === elapsed ? s : { ...s, elapsed }))
    }
    code = (await child.result).code
  } catch (error) {
    output += `\n${String(error)}`
  }

  if (code !== 0) {
    const lines = output.trim().split('\n')
    const errors = lines.filter(line => /error/i.test(line))
    $.ui.log(`raf-run: RafEditor build failed in ${root}\n${(errors.length ? errors : lines).slice(-10).join('\n')}`)
    $.ui.toast('RafEditor build failed')
    await update($, run, (s): RunState => ({ ...s, phase: 'failed' }))
    return
  }

  if ((await editors($, root)).isMineOpen) {
    await update($, run, (s): RunState => ({ ...s, phase: 'idle' }))
    await refresh($)
    return
  }
  // Again: while no editor runs, the lock lapses 10 minutes after a take, and a build can run longer.
  const lockRefusal = await takeLock($, root)
  if (lockRefusal !== null) {
    await update($, run, (s): RunState => ({ ...s, phase: 'idle' }))
    await refresh($)
    $.ui.toast(lockRefusal)
    return
  }
  // `open` detaches the editor, so it outlives the session.
  const opened = await $.process.run([
    'open', '-n', '-a', `${engine}/Engine/Binaries/Mac/UnrealEditor.app`, '--args', project(root),
  ])
  if (opened.exitCode !== 0) {
    $.ui.log(`raf-run: could not open the editor: ${opened.stderr.trim()}`)
    $.ui.toast('Could not open the editor')
    await update($, run, (s): RunState => ({ ...s, phase: 'failed' }))
    return
  }
  await update($, run, (s): RunState => ({ ...s, phase: 'idle' }))
  await refresh($)
}

/** Takes the editor lock for this checkout (Scripts/editor-lock.sh); the refusal, or null once it's taken. */
async function takeLock($: EngineInterface, root: string): Promise<string | null> {
  const taken = await $.process.run(['sh', `${root}/Scripts/editor-lock.sh`, 'take', 'Run button'], { cwd: root })
  // 127: a checkout from before the lock, which launches without it.
  if (taken.exitCode === 0 || taken.exitCode === 127) {
    return null
  }
  return taken.stderr.trim() || 'The editor lock is taken.'
}

/** Starts a build and launch unless one runs, this checkout's editor is open or the editor lock is another's; says what it did. */
async function startRun($: EngineInterface): Promise<string> {
  const now = await $.clock.now()
  // Claimed in one update, with no await between the check and the write, so a second click sees 'building'.
  let before: RunState = IDLE
  await update($, run, (s): RunState => {
    before = s
    return s.root === null || s.phase === 'building' ? s : { ...s, phase: 'building', startedAt: now, elapsed: 0 }
  })
  const root = before.root
  if (root === null) {
    return 'Not a Raf checkout.'
  }
  if (before.phase === 'building') {
    return 'Already building.'
  }
  const engine = await enginePath($, root)
  if (engine === null || (await editors($, root)).isMineOpen) {
    const refusal = engine === null ? 'Not a Raf checkout.' : "This checkout's editor is already open."
    await update($, run, (s): RunState => ({ ...s, phase: before.phase }))
    await refresh($)
    $.ui.toast(refusal)
    return refusal
  }
  const lockRefusal = await takeLock($, root)
  if (lockRefusal !== null) {
    await update($, run, (s): RunState => ({ ...s, phase: before.phase }))
    await refresh($)
    $.ui.toast(lockRefusal)
    return lockRefusal
  }
  void build($, root, engine, now)

  return `Building RafEditor in ${root}.`
}

export const register: Register = on => {
  let ticker: Timer | null = null

  on('session.start', async ($, e, next) => {
    const started = await next(e)
    await $.command.register({
      name: 'raf-run',
      description: "Build RafEditor for this session's checkout and open the editor on it",
    })
    // A reload kills a running build, so a stored 'building' is stale.
    await update($, run, (s): RunState => (s.phase === 'building' ? { ...s, phase: 'idle' } : s))
    ticker?.cancel()
    ticker = $.clock.every(3000, () => void refresh($))
    await refresh($)

    return started
  })

  on('command.run', { command: 'raf-run' }, async $ => ({ text: await startRun($), isTextDisplayOnly: true }))

  on('ui.message', async ($, e, next) => {
    const data = e.data as { action?: unknown } | null
    if (e.component === 'BesidePrompt' && data?.action === 'run') {
      void startRun($)
    }

    return next(e)
  })

  on('ui.render', { component: 'BesidePrompt' }, async ($, e, next) => {
    const state = await read($, run)
    if (state.root === null || (e.surface !== 'desktop' && e.surface !== 'terminal')) {
      return next(e)
    }
    const minutes = Math.floor(state.elapsed / 60)
    const seconds = String(state.elapsed % 60).padStart(2, '0')
    const props: ButtonProps = {
      label:
        state.phase === 'building' ? `Building ${minutes}:${seconds}`
        : state.phase === 'running' ? '● Running'
        : state.phase === 'failed' ? '✕ Build failed'
        : '▶ Run',
      tone: state.phase === 'running' ? 'good' : state.phase === 'failed' ? 'bad' : 'normal',
      isOtherOpen: state.isOtherOpen,
    }
    // Label, padding and border.
    if (e.props.maxColumns < props.label.length + 4) {
      return next(e)
    }
    const { Client } = $.ui.resolve(e)

    return <Client key="run" module="./button.tsx" props={props} />
  })
}
