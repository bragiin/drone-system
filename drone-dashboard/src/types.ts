// ============================================================
//  Доменные типы клиента телеметрии
// ============================================================

/** Нормализованное состояние одного борта (то, с чем работает UI). */
export interface Drone {
  id: number;
  lat: number;
  lon: number;
  altitude_m: number; // высота в метрах
  battery: number; // заряд, 0..100 %
  ts: number; // время измерения, Unix epoch (мс)
}

/** Статус WebSocket-соединения для индикатора в UI. */
export type ConnectionStatus = 'connecting' | 'open' | 'closed' | 'error';

/** Точка истории для мини-графиков выбранного борта. */
export interface DroneSample {
  t: number; // ts измерения
  altitude_m: number;
  battery: number;
}
