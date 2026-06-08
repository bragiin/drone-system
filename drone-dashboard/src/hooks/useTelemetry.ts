import { useEffect, useRef, useState } from 'react';
import type { ConnectionStatus, Drone } from '../types';

// Борт исчезает из набора, если не присылал данных дольше этого окна.
const STALE_MS = 10_000;
// Пауза перед авто-переподключением после обрыва WS.
const RECONNECT_MS = 1_500;

// ------------------------------------------------------------
//  Парсинг входящего кадра
// ------------------------------------------------------------

/**
 * Привести один элемент кадра к Drone (null = мусор/неполные данные).
 *
 * ВАЖНО про контракт: реальный C++-бэкенд шлёт поле `alt` и оборачивает список в
 * `{ "type":"drones", "count":N, "drones":[...] }`. В ТЗ поле названо `altitude_m`.
 * Принимаем ОБА варианта (и `alt`, и `altitude_m`), плюс альтернативные имена
 * широты/долготы — фронт работает с бэкендом «как есть», без правок.
 */
function toDrone(raw: unknown): Drone | null {
  if (!raw || typeof raw !== 'object') return null;
  const r = raw as Record<string, unknown>;

  const id = Number(r.id);
  const lat = Number(r.lat ?? r.latitude);
  const lon = Number(r.lon ?? r.lng ?? r.longitude);
  if (!Number.isFinite(id) || !Number.isFinite(lat) || !Number.isFinite(lon)) {
    return null;
  }

  const altitude_m = Number(r.altitude_m ?? r.alt ?? r.altitude ?? 0);
  return {
    id,
    lat,
    lon,
    altitude_m: Number.isFinite(altitude_m) ? altitude_m : 0,
    battery: Number(r.battery ?? r.bat ?? 0),
    ts: Number(r.ts ?? r.timestamp_ms ?? Date.now()),
  };
}

/** Разобрать WS-кадр. Поддерживаем: массив | {drones:[...]} | {data:[...]}. */
function parseFrame(payload: string): Drone[] {
  let json: unknown;
  try {
    json = JSON.parse(payload);
  } catch {
    return [];
  }

  const container = json as Record<string, unknown> | unknown[];
  const list = Array.isArray(container)
    ? container
    : ((container?.['drones'] as unknown[]) ?? (container?.['data'] as unknown[]) ?? []);

  if (!Array.isArray(list)) return [];

  const drones: Drone[] = [];
  for (const item of list) {
    const d = toDrone(item);
    if (d) drones.push(d);
  }
  return drones;
}

// ------------------------------------------------------------
//  Хук
// ------------------------------------------------------------

export interface TelemetryState {
  /** Актуальный снимок всех активных бортов (id -> Drone). */
  drones: Map<number, Drone>;
  status: ConnectionStatus;
  /** ts последнего применённого обновления (индикатор «живости»). */
  lastFlush: number;
}

/**
 * useTelemetry — WebSocket + БАТЧИНГ обновлений состояния.
 *
 * Проблема производительности: на вход может идти ~500 сообщений/с
 * (50 бортов × 10 Гц). Вызывать setState на каждое сообщение нельзя — React
 * не успеет перерисоваться и «commit phase» забьёт главный поток.
 *
 * Решение (декуплинг скорости приёма и скорости рендера):
 *   1) каждое WS-сообщение лишь МУТИРУЕТ буфер в useRef — без setState, без ре-рендера;
 *   2) один setInterval раз в `flushMs` копирует буфер в React-state.
 * Итог: вход 500/с → ре-рендер не чаще 1000/`flushMs` раз/с (по умолчанию 4/с).
 *
 * Бонус: авто-reconnect и «протухание» бортов, переставших слать данные.
 */
export function useTelemetry(url: string, flushMs = 250): TelemetryState {
  const [drones, setDrones] = useState<Map<number, Drone>>(() => new Map());
  const [status, setStatus] = useState<ConnectionStatus>('connecting');
  const [lastFlush, setLastFlush] = useState(0);

  // Буфер последних координат (мутируется на каждый пакет) + флаг «есть новое».
  const bufferRef = useRef<Map<number, Drone>>(new Map());
  const lastSeenRef = useRef<Map<number, number>>(new Map()); // id -> время ПРИЁМА
  const dirtyRef = useRef(false);

  useEffect(() => {
    let ws: WebSocket | null = null;
    let flushTimer: ReturnType<typeof setInterval> | null = null;
    let reconnectTimer: ReturnType<typeof setTimeout> | null = null;
    let disposed = false;

    const connect = () => {
      setStatus('connecting');
      ws = new WebSocket(url);

      ws.onopen = () => setStatus('open');

      ws.onmessage = (ev) => {
        const list = parseFrame(ev.data as string);
        if (list.length === 0) return;
        const now = Date.now();
        const buf = bufferRef.current;
        const seen = lastSeenRef.current;
        for (const d of list) {
          buf.set(d.id, d); // upsert последних координат — БЕЗ setState
          seen.set(d.id, now); // фиксируем время приёма (для «протухания»)
        }
        dirtyRef.current = true;
      };

      ws.onerror = () => setStatus('error');

      ws.onclose = () => {
        if (disposed) return;
        setStatus('closed');
        reconnectTimer = setTimeout(connect, RECONNECT_MS); // авто-reconnect
      };
    };

    // Единственная точка, где состояние реально обновляется.
    flushTimer = setInterval(() => {
      if (!dirtyRef.current) return;
      dirtyRef.current = false;

      const now = Date.now();
      const buf = bufferRef.current;
      const seen = lastSeenRef.current;
      // Чистим «протухшие» борта. Пруним по времени ПРИЁМА (а не по ts измерения),
      // чтобы не зависеть от рассинхрона часов бэкенда и браузера.
      for (const [id] of buf) {
        if (now - (seen.get(id) ?? 0) > STALE_MS) {
          buf.delete(id);
          seen.delete(id);
        }
      }

      setDrones(new Map(buf)); // новая ССЫЛКА Map → ровно один ре-рендер на flush
      setLastFlush(now);
    }, flushMs);

    connect();

    // Очистка: критично, чтобы не плодить соединения/таймеры (в т.ч. в StrictMode).
    return () => {
      disposed = true;
      if (flushTimer) clearInterval(flushTimer);
      if (reconnectTimer) clearTimeout(reconnectTimer);
      ws?.close();
    };
  }, [url, flushMs]);

  return { drones, status, lastFlush };
}
