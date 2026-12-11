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

// Stands in for the Mac, git, ps and the editor lock; `ps` lists the given editor command lines,
// and each `take` answers with the next of `locks`, the last one repeating.
function stubHost(on: any, editors: string[], opened: string[][] = [], locks = [{ exitCode: 0, stderr: '' }]) {
  on('session.machine', () => ({ value: { sysname: 'Darwin', release: '25.5.0', machine: 'arm64' } }))
  on('fs.read', () => ({ value: '{ "EngineAssociation": "5.8" }' }))
  on('command.register', () => ({ value: { command: 'raf-run' } }))
  on('clock.every', () => ({ value: undefined }))
  on('process.run', (_: unknown, e: { argv: readonly string[] }) => {
    if (e.argv[0] === 'open') {
      opened.push([...e.argv])
    }
    const isLock = e.argv[0] === 'sh' && e.argv[1]?.endsWith('/Scripts/editor-lock.sh')
    const lock = !isLock ? null : locks.length > 1 ? locks.shift()! : locks[0]
    return { value: {
      exitCode: lock ? lock.exitCode : 0,
      stdout: e.argv[0] === 'git' ? `${ROOT}\n` : `${editors.join('\n')}\n`,
      stderr: lock ? lock.stderr : '',
      isStdoutTruncated: false,
      isStderrTruncated: false,
    } }
  })
  on('session.cwd', () => ({ value: ROOT }))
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

test("refuses while the editor lock is another checkout's", async ($, on) => {
  const opened: string[][] = []
  const refusal = 'The editor lock is held by /raf/.claude/worktrees/other since 14:05 for: PIE test.'
  stubHost(on, [], opened, [{ exitCode: 1, stderr: `${refusal}\n` }])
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
  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: false })
})

test('opens no editor when the lock is taken during the build', async ($, on) => {
  const opened: string[][] = []
  const refusal = 'The editor lock is held by /raf/.claude/worktrees/other since 14:20 for: PIE test.'
  stubHost(on, [], opened, [{ exitCode: 0, stderr: '' }, { exitCode: 1, stderr: `${refusal}\n` }])
  const toasts: string[] = []
  on('ui.toast', (_: unknown, e: { text: string }) => {
    toasts.push(e.text)
    return { value: undefined }
  })
  on('process.spawn', async function* () {
    return { value: { code: 0, signal: null } }
  })
  await $.session.start({ cwd: ROOT, surface: 'desktop', isInteractive: true })

  const result = await $.command.run({ command: 'raf-run', args: '', origin: { kind: 'composer' }, presentation: { isFullscreen: false, columns: 80 } })
  // The build runs on after the command answers.
  for (let i = 0; i < 100 && toasts.length === 0; i++) {
    await new Promise(resolve => setTimeout(resolve, 5))
  }

  expect(result.text).toBe(`Building RafEditor in ${ROOT}.`)
  expect(toasts).toEqual([refusal])
  expect(opened.length).toBe(0)
  expect(await button($)).toEqual({ label: '▶ Run', tone: 'normal', isOtherOpen: false })
})
