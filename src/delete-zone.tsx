import { useEffect, useState } from 'react'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWebviewWindow } from '@tauri-apps/api/webviewWindow'
import { Trash2 } from 'lucide-react'

export function DeleteZone() {
  const [hovered, setHovered] = useState(false)
  useEffect(() => {
    const listener = getCurrentWebviewWindow().listen<boolean>('delete-zone-hover', ({ payload }) => setHovered(payload))
    void listener.then(() => invoke('delete_zone_ready')).catch(console.error)
    return () => void listener.then(stop => stop())
  }, [])

  return <div className="delete-zone" data-hovered={hovered}>
    <span className="delete-zone-label"><Trash2 />{hovered ? '松开以永久删除' : '拖到这里永久删除'}</span>
  </div>
}
