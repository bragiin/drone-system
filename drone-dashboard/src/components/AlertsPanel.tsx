import type { Drone } from '../types';

interface AlertsPanelProps {
  /** Борты с критическим зарядом (уже отфильтрованы и отсортированы). */
  critical: Drone[];
  onSelect: (id: number) => void;
}

/**
 * Секция «Критический заряд / Alerts».
 * Рендерится только при наличии аварийных бортов, поэтому в норме не занимает
 * места. Клик по ID — выбирает борт (переход к детальной карточке).
 */
export default function AlertsPanel({ critical, onSelect }: AlertsPanelProps) {
  if (critical.length === 0) return null;

  return (
    <section className="border-b border-alert-red/30 bg-alert-red/10 px-4 py-3">
      <div className="mb-2 flex items-center gap-2">
        <span className="h-2 w-2 animate-pulse rounded-full bg-alert-red" />
        <span className="font-mono text-[11px] font-semibold uppercase tracking-wider text-alert-red">
          ⚠ Critical battery · {critical.length}
        </span>
      </div>

      <div className="flex flex-wrap gap-1.5">
        {critical.map((d) => (
          <button
            key={d.id}
            type="button"
            onClick={() => onSelect(d.id)}
            title={`UAV-${d.id} · ${d.battery.toFixed(0)}%`}
            className="rounded border border-alert-red/40 bg-alert-red/15 px-2 py-0.5 font-mono text-xs text-alert-red transition hover:bg-alert-red/30"
          >
            UAV-{String(d.id).padStart(2, '0')} · {Math.round(d.battery)}%
          </button>
        ))}
      </div>
    </section>
  );
}
