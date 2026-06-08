import { useCallback, useMemo, useState } from 'react';
import MapView from './components/MapView';
import Sidebar from './components/Sidebar';
import { useTelemetry } from './hooks/useTelemetry';
import { useDroneHistory } from './hooks/useDroneHistory';

// Контракт API. Адрес WS бэкенда переопределяется через VITE_WS_URL
// (используется в Docker — см. docker-compose.yml). По умолчанию — бэкенд на хосте.
const WS_URL = import.meta.env.VITE_WS_URL ?? 'ws://127.0.0.1:9001';
const FLUSH_MS = 250; // батчинг входящих ~500/с → ре-рендер не чаще 4 раз/с
const HISTORY_LEN = 20; // точек в мини-графиках выбранного борта

export default function App() {
  // WebSocket + батчинг внутри хука.
  const { drones, status, lastFlush } = useTelemetry(WS_URL, FLUSH_MS);

  // Выбранный борт (клик по карте или по списку).
  const [selectedId, setSelectedId] = useState<number | null>(null);

  // История по выбранному борту для графиков.
  const history = useDroneHistory(drones, selectedId, HISTORY_LEN);

  // Стабильная ссылка колбэка — чтобы useMemo маркеров на карте не инвалидировался зря.
  const handleSelect = useCallback((id: number | null) => setSelectedId(id), []);

  const lastSync = useMemo(
    () => (lastFlush ? new Date(lastFlush).toLocaleTimeString() : '—'),
    [lastFlush],
  );

  return (
    // Grid на весь экран: 70% карта / 30% сайдбар.
    <div className="grid h-screen w-screen grid-cols-[7fr_3fr] overflow-hidden bg-bg text-ink">
      {/* Левая часть (70%) — карта */}
      <div className="relative h-full">
        <MapView drones={drones} selectedId={selectedId} onSelect={handleSelect} />

        {/* Оверлей-сводка поверх карты (не перехватывает клики по карте). */}
        <div className="pointer-events-none absolute right-3 top-3 z-[1000] rounded-md border border-border bg-panel/80 px-3 py-2 font-mono text-xs backdrop-blur">
          <div className="text-neon-green">● {drones.size} UAV TRACKED</div>
          <div className="text-muted">last sync: {lastSync}</div>
        </div>
      </div>

      {/* Правая панель (30%) — сайдбар со списком/деталями и графиками */}
      <Sidebar
        drones={drones}
        selectedId={selectedId}
        history={history}
        status={status}
        onSelect={handleSelect}
      />
    </div>
  );
}
