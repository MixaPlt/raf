import { expect, test } from 'claude-code/testing'

// The test environment has it; the plugin types don't declare it.
declare const setTimeout: (fn: (value?: unknown) => void, ms: number) => unknown

const ROOT = '/raf/.claude/worktrees/wt'
const EDITOR = '/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor'

const CELL = {
  plugin: 'raf-run',
  component: 'BesidePrompt',
  requestId: 'beside',
  props: { maxColumns: 40, floatRows: 0, floatColumns: 0, isWorking: false, view: {} },
} as const

// Stands in for the Mac, git and ps; `ps` lists the given editor command lines, as they are when it runs; git finds no repo outside ROOT.
function stubHost(on: any, editors: string[], opened: string[][] = [], cwd = () => ROOT) {
  on('session.machine', () => ({ value: { sysname: 'Darwin', release: '25.5.0', machine: 'arm64' } }))
  on('fs.read', () => ({ value: '{ "EngineAssociation": "5.8" }' }))
  on('command.register', () => ({ value: { command: 'raf-run' } }))
  on('clock.every', () => ({ value: undefined }))
  on('process.run', (_: unknown, e: { argv: readonly string[]; init?: { cwd?: string } }) => {
    if (e.argv[0] === 'open') {
      opened.push([...e.argv])
    }
    const isOutside = e.argv[0] === 'git' && e.init?.cwd !== ROOT
    return { value: {
      exitCode: isOutside ? 128 : 0,
      stdout: isOutside ? '' : e.argv[0] === 'git' ? `${ROOT}\n` : `${editors.join('\n')}\n`,
      stderr: '',
      isStdoutTruncated: false,
      isStderrTruncated: false,
    } }
  })
  on('session.cwd', () => ({ value: cwd() }))
  on('clock.now', () => ({ value: 1000 }))
  on('session.start', (_: unknown, e: { cwd: string }) => ({ cwd: e.cwd }))
}

async function button($: any) {
  const ui = await $.ui.mount({ ...CELL, surface: 'desktop' })
  const found = await ui.find({ type: 'Client', key: 'run' })
  await ui.unmount()
  return found?.props.props as { label: string; isOtherOpen: boolean; tone: string }
}

test('idle with no editor open', async ($, on) => {
  stubHost(on, [])
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: false })
})

test("red while another checkout's editor is open", async ($, on) => {
  stubHost(on, [`${EDITOR} /raf/Raf.uproject`])
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  expect((await button($)).isOtherOpen).toBe(true)
  const ui = await $.ui.mount({ ...CELL, surface: 'desktop' })
  const box = await ui.find({ type: 'Box', in: 'run' })
  expect(box?.props.backgroundColor).toBe('red')
  await ui.unmount()
})

test("running while this checkout's editor is open", async ($, on) => {
  stubHost(on, [`${EDITOR} ${ROOT}/Raf.uproject`])
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '● Running', tone: 'good', isOtherOpen: false })
})

test('two runs at once start one build and open one editor', async ($, on) => {
  const opened: string[][] = []
  stubHost(on, [], opened)
  let builds = 0
  on('process.spawn', async function* () {
    builds += 1
    return { value: { code: 0, signal: null } }
  })
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  const runRaf = () =>
    $.command.run({ command: 'raf-run', args: '', origin: { kind: 'composer' }, presentation: { isFullscreen: false, columns: 80 } })
  const texts = (await Promise.all([runRaf(), runRaf()])).map(r => r.text).sort()
  // The build runs on after the command answers.
  for (let i = 0; i < 100 && opened.length === 0; i++) {
    await new Promise(resolve => setTimeout(resolve, 5))
  }

  expect(texts).toEqual([`Building RafEditor in ${ROOT}.`, 'Already building.'].sort())
  expect(builds).toBe(1)
  expect(opened.length).toBe(1)
})

test("a commandlet isn't an open editor", async ($, on) => {
  stubHost(on, [`${EDITOR} /raf/Raf.uproject -run=pythonscript -Script=/tmp/read.py`])
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: false })
})

test('keeps the checkout when the session moves outside git', async ($, on) => {
  let cwd = ROOT
  stubHost(on, [], [], () => cwd)
  await $.session.start({ cwd, surface: 'desktop', isInteractive: true })
  cwd = '/notes'
  await $.session.start({ cwd, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: false })
})

const WIN_ROOT ='D:/raf/.claude/worktrees/wt'
const WIN_EDITOR = '"D:\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor.exe"'

// Stands in for Windows, git, reg, tasklist and PowerShell; PowerShell lists the given editor command lines.
function stubWindows(on: any, editors: string[], runs: { argv: string[]; env?: Record<string, string> }[] = []) {
  on('session.machine', () => ({ value: { sysname: 'Windows_NT', release: '10.0.26200', machine: 'x86_64' } }))
  on('fs.read', () => ({ value: '{ "EngineAssociation": "5.8" }' }))
  on('command.register', () => ({ value: { command: 'raf-run' } }))
  on('clock.every', () => ({ value: undefined }))
  on('process.run', (_: unknown, e: { argv: readonly string[]; init?: { env?: Record<string, string> } }) => {
    runs.push({ argv: [...e.argv], env: e.init?.env })
    const script = e.argv[e.argv.length - 1]
    const stdout =
      e.argv[0] === 'git' ? `${WIN_ROOT}\n`
      : e.argv[0] === 'reg' ? '\r\nHKEY_LOCAL_MACHINE\\SOFTWARE\\EpicGames\\Unreal Engine\\5.8\r\n    InstalledDirectory    REG_SZ    D:\\UE_5.8\r\n\r\n'
      : e.argv[0] === 'tasklist' ? (editors.length ? '"UnrealEditor.exe","1234","Console","1","900,000 K"\r\n' : 'INFO: No tasks are running which match the specified criteria.\r\n')
      : script.includes('Get-CimInstance') ? editors.map(line => `${line}\r\n`).join('')
      : ''
    return { value: { exitCode: 0, stdout, stderr: '', isStdoutTruncated: false, isStderrTruncated: false } }
  })
  on('session.cwd', () => ({ value: WIN_ROOT }))
  on('clock.now', () => ({ value: 1000 }))
  on('session.start', (_: unknown, e: { cwd: string }) => ({ cwd: e.cwd }))
}

test('Windows: idle with no editor open', async ($, on) => {
  stubWindows(on, [])
  await $.session.start({ cwd: WIN_ROOT, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: false })
})

test("Windows: running while this checkout's editor is open, in backslashes and any case", async ($, on) => {
  stubWindows(on, [`${WIN_EDITOR} "d:\\raf\\.claude\\worktrees\\wt\\Raf.uproject" -skipcompile`])
  await $.session.start({ cwd: WIN_ROOT, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '● Running', tone: 'good', isOtherOpen: false })
})

test("Windows: red while another checkout's editor is open, not for a commandlet", async ($, on) => {
  stubWindows(on, [`${WIN_EDITOR} D:\\raf\\Raf.uproject`, `${WIN_EDITOR} D:\\raf\\.claude\\worktrees\\wt\\Raf.uproject -run=pythonscript`])
  await $.session.start({ cwd: WIN_ROOT, surface: 'desktop', isInteractive: true })

  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: true })
})

test('Windows: builds through cmd and opens the editor through WMI', async ($, on) => {
  const runs: { argv: string[]; env?: Record<string, string> }[] = []
  stubWindows(on, [], runs)
  const builds: { argv: readonly string[]; env?: Record<string, string> }[] = []
  on('process.spawn', async function* (_: unknown, e: { argv: readonly string[]; env?: Record<string, string> }) {
    builds.push(e)
    return { value: { code: 0, signal: null } }
  })
  await $.session.start({ cwd: WIN_ROOT, surface: 'desktop', isInteractive: true })

  const result = await $.command.run({ command: 'raf-run', args: '', origin: { kind: 'composer' }, presentation: { isFullscreen: false, columns: 80 } })
  const opens = () => runs.filter(r => r.argv[r.argv.length - 1].includes('Invoke-CimMethod'))
  // The build runs on after the command answers.
  for (let i = 0; i < 100 && opens().length === 0; i++) {
    await new Promise(resolve => setTimeout(resolve, 5))
  }

  expect(result.text).toBe(`Building RafEditor in ${WIN_ROOT}.`)
  expect(builds.length).toBe(1)
  expect(builds[0].argv).toEqual([
    'cmd.exe', '/d', '/c', 'call', '%RAF_BUILD%',
    'RafEditor', 'Win64', 'Development', '%RAF_PROJECT%', '-WaitMutex', '-NoHotReloadFromIDE',
  ])
  expect(builds[0].env).toEqual({
    RAF_BUILD: '"D:\\UE_5.8\\Engine\\Build\\BatchFiles\\Build.bat"',
    RAF_PROJECT: '"-Project=D:\\raf\\.claude\\worktrees\\wt\\Raf.uproject"',
  })
  expect(opens().length).toBe(1)
  expect(opens()[0].env).toEqual({
    RAF_EDITOR: '"D:\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor.exe" "D:\\raf\\.claude\\worktrees\\wt\\Raf.uproject"',
  })
})

test("refuses while another checkout's editor is open", async ($, on) => {
  const opened: string[][] = []
  const refusal = "Another checkout's editor is open."
  stubHost(on, [`${EDITOR} /raf/Raf.uproject`], opened)
  const toasts: string[] = []
  on('ui.toast', (_: unknown, e: { text: string }) => {
    toasts.push(e.text)
    return { value: undefined }
  })
  let builds = 0
  on('process.spawn', async function* () {
    builds += 1
    return { value: { code: 0, signal: null } }
  })
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  const result = await $.command.run({ command: 'raf-run', args: '', origin: { kind: 'composer' }, presentation: { isFullscreen: false, columns: 80 } })

  expect(result.text).toBe(refusal)
  expect(toasts).toEqual([refusal])
  expect(builds).toBe(0)
  expect(opened.length).toBe(0)
  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: true })
})

test('opens no editor when another opens during the build', async ($, on) => {
  const opened: string[][] = []
  const editors: string[] = []
  stubHost(on, editors, opened)
  const toasts: string[] = []
  on('ui.toast', (_: unknown, e: { text: string }) => {
    toasts.push(e.text)
    return { value: undefined }
  })
  on('process.spawn', async function* () {
    editors.push(`${EDITOR} /raf/Raf.uproject`)
    return { value: { code: 0, signal: null } }
  })
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  const result = await $.command.run({ command: 'raf-run', args: '', origin: { kind: 'composer' }, presentation: { isFullscreen: false, columns: 80 } })
  // The build runs on after the command answers.
  for (let i = 0; i < 100 && toasts.length === 0; i++) {
    await new Promise(resolve => setTimeout(resolve, 5))
  }

  expect(result.text).toBe(`Building RafEditor in ${ROOT}.`)
  expect(toasts).toEqual(["Another checkout's editor is open."])
  expect(opened.length).toBe(0)
  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: true })
})
