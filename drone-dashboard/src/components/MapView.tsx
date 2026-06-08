import { useMemo } from 'react';
import { CircleMarker, MapContainer, TileLayer, Tooltip } from 'react-leaflet';
import 'leaflet/dist/leaflet.css';
import type { Drone } from '../types';
import { isCritical } from '../constants';

// Локация по умолчанию — Киев.
const KYIV_CENTER: [number, number] = [50.4501, 30.5234];
const DEFAULT_ZOOM = 12;

interface MapViewProps {
  drones: Map<number, Drone>;
  selectedId: number | null;
  onSelect: (id: number) => void;
}

/** Цвет борта: критический заряд (red) приоритетнее выделения (cyan), иначе green. */
function markerColor(selected: boolean, critical: boolean): string {
  if (critical) return '#ff4d4f';
  if (selected) return '#22d3ee';
  return '#22e84d';
}

export default function MapView({ drones, selectedId, onSelect }: MapViewProps) {
  // Маркеры МЕМОИЗИРУЕМ: пересбор только при изменении дронов/выбора.
  // MapContainer/TileLayer стабильны — тайлы не перезагружаются.
  const markers = useMemo(
    () =>
      Array.from(drones.values()).map((d) => {
        const selected = d.id === selectedId;
        const critical = isCritical(d.battery);
        const color = markerColor(selected, critical);
        return (
          <CircleMarker
            // Флаг critical в key: при пересечении порога 20% маркер пере-монтируется,
            // чтобы Leaflet применил/снял CSS-класс пульсации (className ставится при
            // создании SVG-пути, setStyle его не меняет).
            key={`${d.id}:${critical ? 'c' : 'n'}`}
            center={[d.lat, d.lon]}
            radius={selected ? 9 : critical ? 7 : 6}
            pathOptions={{
              color,
              weight: selected ? 3 : critical ? 2.5 : 1.5,
              fillColor: color,
              fillOpacity: selected ? 0.9 : 0.65,
              className: critical ? 'uav-critical-marker' : undefined,
            }}
            eventHandlers={{ click: () => onSelect(d.id) }}
          >
            <Tooltip className="uav-tooltip" direction="top" offset={[0, -6]}>
              <span className="font-mono">
                UAV-{d.id} · {Math.round(d.altitude_m)} m · {Math.round(d.battery)}%
              </span>
            </Tooltip>
          </CircleMarker>
        );
      }),
    [drones, selectedId, onSelect],
  );

  return (
    // SVG-рендерер (без preferCanvas): 50 маркеров — комфортно для SVG, зато
    // работает CSS-анимация пульсации критических бортов.
    <MapContainer center={KYIV_CENTER} zoom={DEFAULT_ZOOM} className="h-full w-full" zoomControl>
      <TileLayer
        url="https://{s}.basemaps.cartocdn.com/dark_all/{z}/{x}/{y}{r}.png"
        attribution='&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> &copy; <a href="https://carto.com/attributions">CARTO</a>'
        subdomains="abcd"
        maxZoom={20}
      />
      {markers}
    </MapContainer>
  );
}
