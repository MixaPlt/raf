import type { ClientModule } from 'claude-code'

import type { ButtonProps } from '../types'

type Hover = { isHovered: boolean }

const Button: ClientModule<ButtonProps, Hover> = (props, surface) => {
  const { Box, Text } = surface.elements
  const isHovered = surface.state?.isHovered ?? false

  surface.onPointer(e => {
    if (e.type === 'enter' || e.type === 'leave') {
      surface.setState({ isHovered: e.type === 'enter' })
    } else if (e.type === 'up' && e.button === 'left') {
      surface.post({ action: 'run' })
    }
  })

  // Red while an editor of another checkout is open.
  const color =
    props.isOtherOpen ? 'red'
    : props.tone === 'good' ? 'green'
    : props.tone === 'bad' ? 'red'
    : undefined

  return (
    <Box
      borderStyle="round"
      borderColor={color}
      backgroundColor={props.isOtherOpen ? 'red' : isHovered ? 'gray' : undefined}
      paddingX={1}
    >
      <Text bold color={props.isOtherOpen ? 'white' : color}>
        {props.label}
      </Text>
    </Box>
  )
}

export default Button
