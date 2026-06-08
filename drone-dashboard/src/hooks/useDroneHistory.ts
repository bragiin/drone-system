import { useEffect, useState } from 'react';
import type { Drone, DroneSample } from '../types';

/**
 * useDroneHistory — накопление истории по ВЫБРАННОМУ борту для мини-графиков.
 *
 * Хранит последние `max` точек (по умолчанию 20). Точка добавляется на каждый
 * flush телеметрии (т.е. с частотой ре-рендера ~2-4/с, а не с частотой WS).
 * При смене выбранного борта история сбрасывается.
 */
export function useDroneHistory(
  drones: Map<number, Drone>,
  selectedId: number | null,
  max = 20,
): DroneSample[] {
  const [history, setHistory] = useState<DroneSample[]>([]);

  // Сброс истории при смене выбора.
  useEffect(() => {
    setHistory([]);
  }, [selectedId]);

  // Добавляем актуальный сэмпл выбранного борта при каждом обновлении телеметрии.
  useEffect(() => {
    if (selectedId == null) return;
    const d = drones.get(selectedId);
    if (!d) return;

    setHistory((prev) => {
      const last = prev[prev.length - 1];
      // Не дублируем точку, если новое измерение ещё не пришло (тот же ts).
      if (last && last.t === d.ts) return prev;

      const next = [...prev, { t: d.ts, altitude_m: d.altitude_m, battery: d.battery }];
      // Держим скользящее окно из `max` точек.
      return next.length > max ? next.slice(next.length - max) : next;
    });
  }, [drones, selectedId, max]);

  return history;
}
