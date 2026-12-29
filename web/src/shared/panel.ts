import { useEffect, useState } from 'react'
import { host } from '../bridge/host'
import './panel.css'

export function usePanel<T>(initial: T) {
  const [state, setState] = useState(initial)
  useEffect(() => {
    function receive(event: Event) {
      const { name, data } = (event as CustomEvent).detail
      if (name === 'refresh') setState(data)
    }
    window.addEventListener('hostmessage', receive)
    host.command('mounted')
    return () => window.removeEventListener('hostmessage', receive)
  }, [])
  return state
}
