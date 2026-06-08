import { useMemo } from 'react';
import type { Drone } from '../types';
import { isCritical } from '../constants';

interface DroneListProps {
  drones: Map<number, Drone>;
  onSelect: (id: number) => void;
}

/**
 * Состояние «дрон не выбран»: сводка (сколько бортов в воздухе, сколько в
 * критическом заряде) + список ID с подсветкой аварийных бортов красным.
 */
export default function DroneList({ drones, onSelect }: DroneListProps) {
  const list = useMemo(() => Array.from(drones.values()).sort((a, b) => a.id - b.id), [drones]);
  const criticalCount = useMemo(() => list.filter((d) => isCritical(d.battery)).length, [list]);

  return (
    <div className="p-4">
      {/* Сводка */}
      <div className="mb-4 rounded-lg border border-border bg-panel-2 p-4">
        <div className="text-[11px] uppercase tracking-wider text-muted">Drones airborne</div>
        <div className="mt-1 flex items-baseline gap-3">
          <span className="font-mono text-4xl font-bold tabular-nums text-neon-green">
            {list.length}
          </span>
          {criticalCount > 0 && (
            <span className="font-mono text-xs font-semibold text-alert-red">
              {criticalCount} critical
            </span>
          )}
        </div>
      </div>

      <div className="mb-2 text-[11px] uppercase tracking-wider text-muted">Active units</div>
      <ul className="space-y-1">
        {list.map((d) => {
          const critical = isCritical(d.battery);
          return (
            <li key={d.id}>
              <button
                type="button"
                onClick={() => onSelect(d.id)}
                className={`flex w-full items-center justify-between rounded-md border px-3 py-2 text-left transition hover:bg-panel-2 ${
                  critical
                    ? 'border-alert-red/50 bg-alert-red/10 hover:border-alert-red'
                    : 'border-transparent bg-panel-2/40 hover:border-neon-cyan/50'
                }`}
              >
                <span className={`font-mono text-sm ${critical ? 'text-alert-red' : 'text-ink'}`}>
                  UAV-{String(d.id).padStart(2, '0')}
                </span>
                <span className="flex items-center gap-3 font-mono text-xs">
                  <span className="text-muted">{Math.round(d.altitude_m)} m</span>
                  <span className={critical ? 'font-semibold text-alert-red' : 'text-neon-green'}>
                    {Math.round(d.battery)}%
                  </span>
                </span>
              </button>
            </li>
          );
        })}

        {list.length === 0 && (
          <li className="rounded-md border border-dashed border-border px-3 py-8 text-center text-xs text-muted">
            Waiting for telemetry…
          </li>
        )}
      </ul>
    </div>
  );
}
