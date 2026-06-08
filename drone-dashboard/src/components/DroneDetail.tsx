import { useMemo } from 'react';
import type { Drone, DroneSample } from '../types';
import MiniChart from './MiniChart';

interface DroneDetailProps {
  drone: Drone;
  history: DroneSample[];
  onBack: () => void;
}

/**
 * Состояние «дрон выбран»: точные текущие координаты + два мини-графика
 * (история высоты и заряда по последним точкам из useDroneHistory).
 */
export default function DroneDetail({ drone, history, onBack }: DroneDetailProps) {
  // Преобразуем историю в ряды для каждого графика.
  const altSeries = useMemo(() => history.map((s) => ({ t: s.t, value: s.altitude_m })), [history]);
  const batSeries = useMemo(() => history.map((s) => ({ t: s.t, value: s.battery })), [history]);

  const low = drone.battery < 20;

  return (
    <div className="p-4">
      <button
        type="button"
        onClick={onBack}
        className="mb-3 font-mono text-xs text-neon-cyan hover:underline"
      >
        ← back to list
      </button>

      {/* Шапка борта + текущая телеметрия */}
      <div className="mb-4 rounded-lg border border-neon-cyan/40 bg-panel-2 p-4">
        <div className="flex items-center justify-between">
          <h2 className="font-mono text-lg font-bold text-neon-cyan">
            UAV-{String(drone.id).padStart(2, '0')}
          </h2>
          <span
            className={`rounded px-2 py-0.5 font-mono text-[11px] ${
              low ? 'bg-alert-red/20 text-alert-red' : 'bg-neon-green/15 text-neon-green'
            }`}
          >
            {low ? 'LOW BATTERY' : 'NOMINAL'}
          </span>
        </div>

        <dl className="mt-3 grid grid-cols-2 gap-3 font-mono text-sm">
          <Field label="LAT" value={drone.lat.toFixed(6)} />
          <Field label="LON" value={drone.lon.toFixed(6)} />
          <Field label="ALT" value={`${drone.altitude_m.toFixed(1)} m`} />
          <Field
            label="BATTERY"
            value={`${drone.battery.toFixed(1)} %`}
            accent={low ? 'text-alert-red' : 'text-neon-green'}
          />
        </dl>
      </div>

      {/* Графики истории */}
      <div className="space-y-3">
        <MiniChart title="ALTITUDE" unit="m" data={altSeries} color="#22d3ee" />
        <MiniChart
          title="BATTERY"
          unit="%"
          data={batSeries}
          color={low ? '#ff4d4f' : '#22e84d'}
          domain={[0, 100]}
        />
      </div>
    </div>
  );
}

/** Одно поле «метка → значение» в сетке телеметрии. */
function Field({ label, value, accent }: { label: string; value: string; accent?: string }) {
  return (
    <div>
      <dt className="text-[10px] uppercase tracking-wider text-muted">{label}</dt>
      <dd className={`mt-0.5 ${accent ?? 'text-ink'}`}>{value}</dd>
    </div>
  );
}
