import { atom, read, update } from 'claude-code'
import type { EngineInterface, Register, Timer } from 'claude-code'

import type { ButtonProps, RunPhase, RunState } from '../types'

const IDLE: RunState = { cwd: '', root: null, phase: 'idle', startedAt: 0, elapsed: 0, isOtherOpen: false }
const run = atom({ plugin: 'raf-run', key: 'run' } as const, IDLE, { shape: 'run-2' })

const EDITOR_BINARY = '/UnrealEditor.app/Contents/MacOS/UnrealEditor'

function project(root: string) {
  return `${root}/Raf.uproject`
}

async function isWindows($: EngineInterface) {
  return (await $.session.machine()).sysname === 'Windows_NT'
}

function windowsPath(path: string) {
  return path.replace(/\//g, '\\')
}

/** The engine folder from Raf.uproject's EngineAssociation; null when the file isn't there or, on Windows, the engine isn't installed. */
async function enginePath($: EngineInterface, root: string): Promise<string | null> {
  let association: string
  try {
    association = JSON.parse(await $.fs.read(project(root))).EngineAssociation
  } catch {
    return null
  }
  if (!(await isWindows($))) {
    return `/Users/Shared/Epic Games/UE_${association}`
  }
  // The Epic launcher records each engine it installs here.
  const reg = await $.process.run([
    'reg', 'query', `HKLM\\SOFTWARE\\EpicGames\\Unreal Engine\\${association}`, '/v', 'InstalledDirectory',
  ])
  const found = /InstalledDirectory\s+REG_SZ\s+(.+)/.exec(reg.stdout)
  return reg.exitCode === 0 && found !== null ? found[1].trim() : null
}

/** The checkout root of a Raf checkout on a Mac or Windows; null otherwise. */
async function findRoot($: EngineInterface, cwd: string): Promise<string | null> {
  const { sysname } = await $.session.machine()
  if (sysname !== 'Darwin' && sysname !== 'Windows_NT') {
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
  const lines = (await editorCommandLines($))
    .filter(line => !line.includes(' -game') && !line.includes(' -run='))
  // Windows command lines may use either slash, in any case.
  const comparable = (text: string) => text.replace(/\\/g, '/').toLowerCase()
  const isMine = (line: string) => comparable(line).includes(comparable(project(root)))

  return { isMineOpen: lines.some(isMine), isOtherOpen: lines.some(line => !isMine(line)) }
}

/** The command lines of every running Unreal editor process. */
async function editorCommandLines($: EngineInterface): Promise<string[]> {
  if (!(await isWindows($))) {
    const { stdout } = await $.process.run(['ps', '-axww', '-o', 'command'])
    return stdout.split('\n').filter(line => line.includes(EDITOR_BINARY))
  }
  // tasklist is quick; PowerShell, which reads command lines, runs only while an editor is open.
  const tasks = await $.process.run(['tasklist', '/FI', 'IMAGENAME eq UnrealEditor.exe', '/FO', 'CSV', '/NH'])
  if (!tasks.stdout.includes('UnrealEditor.exe')) {
    return []
  }
  const { stdout } = await $.process.run([
    'powershell', '-NoProfile', '-NonInteractive', '-Command',
    "Get-CimInstance Win32_Process -Filter 'Name=''UnrealEditor.exe''' | ForEach-Object CommandLine",
  ])
  return stdout.split('\n').map(line => line.trim()).filter(line => line !== '')
}

/** Follows the session's directory, then reads which editors are open and how long the build has run. */
async function refresh($: EngineInterface) {
  const cwd = await $.session.cwd()
  if (cwd !== (await read($, run)).cwd) {
    // A directory outside any Raf checkout keeps the last checkout.
    const root = await findRoot($, cwd)
    await update($, run, (s): RunState => ({ ...s, cwd, root: root ?? s.root }))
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

/** The editor build: Build.sh on a Mac, Build.bat on Windows. */
function buildRequest(root: string, engine: string, isWin: boolean) {
  // -NoHotReloadFromIDE: without it the build hot-reloads into any open editor of this engine.
  if (!isWin) {
    return {
      argv: [
        `${engine}/Engine/Build/BatchFiles/Mac/Build.sh`,
        'RafEditor', 'Mac', 'Development',
        `-Project=${project(root)}`, '-WaitMutex', '-NoHotReloadFromIDE',
      ],
      cwd: root,
    }
  }
  // A .bat runs only through cmd. Quoted paths go in the environment: cmd misreads the quotes a spawn adds.
  return {
    argv: [
      'cmd.exe', '/d', '/c', 'call', '%RAF_BUILD%',
      'RafEditor', 'Win64', 'Development', '%RAF_PROJECT%', '-WaitMutex', '-NoHotReloadFromIDE',
    ],
    cwd: root,
    env: {
      RAF_BUILD: `"${windowsPath(engine)}\\Engine\\Build\\BatchFiles\\Build.bat"`,
      RAF_PROJECT: `"-Project=${windowsPath(project(root))}"`,
    },
  }
}

/** Opens a detached editor on the checkout, so it outlives the session. */
async function openEditor($: EngineInterface, root: string, engine: string, isWin: boolean) {
  if (!isWin) {
    return $.process.run([
      'open', '-n', '-a', `${engine}/Engine/Binaries/Mac/UnrealEditor.app`, '--args', project(root),
    ])
  }
  // WMI starts it outside the session's process tree, which ends with the session.
  return $.process.run(
    [
      'powershell', '-NoProfile', '-NonInteractive', '-Command',
      '$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $env:RAF_EDITOR }; exit $r.ReturnValue',
    ],
    {
      env: {
        RAF_EDITOR: `"${windowsPath(engine)}\\Engine\\Binaries\\Win64\\UnrealEditor.exe" "${windowsPath(project(root))}"`,
      },
    },
  )
}

async function build($: EngineInterface, root: string, engine: string, startedAt: number) {
  const isWin = await isWindows($)
  let output = ''
  let code: number | null = null
  try {
    const child = $.process.spawn(buildRequest(root, engine, isWin))
    for await (const { text } of child) {
      output = (output + text).replace(/\r/g, '').slice(-20000)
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

  // Again: an editor may have opened during the build.
  const refusal = openRefusal(await editors($, root))
  if (refusal !== null) {
    await update($, run, (s): RunState => ({ ...s, phase: 'idle' }))
    await refresh($)
    $.ui.toast(refusal)
    return
  }
  const opened = await openEditor($, root, engine, isWin)
  if (opened.exitCode !== 0) {
    $.ui.log(`raf-run: could not open the editor: ${opened.stderr.trim() || `exit code ${opened.exitCode}`}`)
    $.ui.toast('Could not open the editor')
    await update($, run, (s): RunState => ({ ...s, phase: 'failed' }))
    return
  }
  await update($, run, (s): RunState => ({ ...s, phase: 'idle' }))
  await refresh($)
}

/** Why no editor may open now: one is already open (AGENTS.md, Your editor); null when none is. */
function openRefusal({ isMineOpen, isOtherOpen }: { isMineOpen: boolean; isOtherOpen: boolean }): string | null {
  return isMineOpen ? "This checkout's editor is already open."
    : isOtherOpen ? "Another checkout's editor is open."
    : null
}

/** Starts a build and launch unless one runs or an editor is open; says what it did. */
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
  const refusal = engine === null ? 'Not a Raf checkout.' : openRefusal(await editors($, root))
  if (engine === null || refusal !== null) {
    await update($, run, (s): RunState => ({ ...s, phase: before.phase }))
    await refresh($)
    $.ui.toast(refusal!)
    return refusal!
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
