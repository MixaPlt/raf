export type RunPhase = 'idle' | 'building' | 'running' | 'failed'

export type RunState = {
  /** The session's directory the root was found from. */
  cwd: string
  /** The session's checkout root; null outside a Raf checkout on a Mac or Windows. */
  root: string | null
  phase: RunPhase
  /** When the build started, in ms since the epoch. */
  startedAt: number
  /** Seconds since the build started. */
  elapsed: number
  /** An Unreal editor of another checkout is open. */
  isOtherOpen: boolean
}

/** What the button module posts on a click. */
export type RunPost = { action: 'run' }

/** The button module's props. */
export type ButtonProps = {
  label: string
  tone: 'normal' | 'good' | 'bad'
  isOtherOpen: boolean
}

declare module 'claude-code' {
  interface PluginState {
    'raf-run': { run: Shaped<RunState> }
  }
}
