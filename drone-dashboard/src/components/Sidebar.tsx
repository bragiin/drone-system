import { useMemo } from 'react';
import type { ConnectionStatus, Drone, DroneSample } from '../types';
import { isCritical } from '../constants';
import AlertsPanel from './AlertsPanel';
import DroneDetail from './DroneDetail';
import DroneList from './DroneList';

interface SidebarProps {
  drones: Map<number, Drone>;
  selectedId: number | null;
  history: DroneSample[];
  status: ConnectionStatus;
  onSelect: (id: number | null) => void;
}

const STATUS_META: Record<ConnectionStatus, { label: string; dot: string }> = {
  connecting: { label: 'CONNECTING', dot: 'bg-alert-amber' },
  open: { label: 'ONLINE', dot: 'bg-neon-green' },
  closed: { label: 'OFFLINE', dot: 'bg-alert-red' },
  error: { label: 'ERROR', dot: 'bg-alert-red' },
};

/**
 * Правая панель. Сверху — алерты по низкому заряду (всегда видны), ниже —
 * список бортов (ничего не выбрано) или детальная карточка выбранного борта.
 */
export default function Sidebar({ drones, selectedId, history, status, onSelect }: SidebarProps) {
  const selected = selectedId != null ? (drones.get(selectedId) ?? null) : null;
  const meta = STATUS_META[status];

  // Критические борты (battery < 20%), худшие — сверху.
  const critical = useMemo(
    () =>
      Array.from(drones.values())
        .filter((d) => isCritical(d.battery))
        .sort((a, b) => a.battery - b.battery),
    [drones],
  );

  return (
    <aside className="flex h-full flex-col border-l border-border bg-panel">
      {/* Заголовок + индикатор соединения */}
      <header className="flex items-center justify-between border-b border-border px-4 py-3">
        <div>
          <h1 className="font-mono text-sm font-semibold tracking-wider text-ink">UAV TELEMETRY</h1>
          <p className="text-[11px] text-muted">Tactical Ops · Kyiv sector</p>
        </div>
        <div className="flex items-center gap-2">
          <span
            className={`h-2 w-2 rounded-full ${meta.dot} ${status === 'open' ? 'animate-pulse' : ''}`}
          />
          <span className="font-mono text-[11px] text-muted">{meta.label}</span>
        </div>
      </header>

      {/* Алерты — над основным списком, видны и в режиме деталей */}
      <AlertsPanel critical={critical} onSelect={onSelect} />

      {/* Контент: список или детали */}
      <div className="scroll-thin min-h-0 flex-1 overflow-y-auto">
        {selected ? (
          <DroneDetail drone={selected} history={history} onBack={() => onSelect(null)} />
        ) : (
          <DroneList drones={drones} onSelect={onSelect} />
        )}
      </div>
    </aside>
  );
}
