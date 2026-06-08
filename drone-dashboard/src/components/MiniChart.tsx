import { Area, AreaChart, CartesianGrid, ResponsiveContainer, Tooltip, YAxis } from 'recharts';

interface ChartPoint {
  t: number;
  value: number;
}

interface MiniChartProps {
  title: string;
  unit: string;
  data: ChartPoint[];
  color: string;
  /** Фиксированный диапазон Y (например, [0,100] для заряда). */
  domain?: [number, number];
}

/**
 * MiniChart — компактный area-chart для одного ряда (высота или заряд).
 * Анимация выключена намеренно: график обновляется ~2-4 раза/с, анимация
 * на «живых» данных только дёргает картинку и грузит CPU.
 */
export default function MiniChart({ title, unit, data, color, domain }: MiniChartProps) {
  const gradientId = `grad-${title}`;
  const latest = data.length > 0 ? data[data.length - 1].value : null;

  return (
    <div className="rounded-lg border border-border bg-panel-2 p-3">
      <div className="mb-1 flex items-center justify-between">
        <span className="text-[11px] uppercase tracking-wider text-muted">{title}</span>
        <span className="font-mono text-sm" style={{ color }}>
          {latest != null ? `${latest.toFixed(1)} ${unit}` : '—'}
        </span>
      </div>

      <div className="h-24 w-full">
        <ResponsiveContainer width="100%" height="100%">
          <AreaChart data={data} margin={{ top: 4, right: 4, bottom: 0, left: -24 }}>
            <defs>
              <linearGradient id={gradientId} x1="0" y1="0" x2="0" y2="1">
                <stop offset="0%" stopColor={color} stopOpacity={0.45} />
                <stop offset="100%" stopColor={color} stopOpacity={0} />
              </linearGradient>
            </defs>
            <CartesianGrid stroke="#1f2a37" strokeDasharray="3 3" vertical={false} />
            <YAxis
              domain={domain ?? ['auto', 'auto']}
              tick={{ fill: '#6b7c93', fontSize: 10 }}
              width={38}
              axisLine={false}
              tickLine={false}
            />
            <Tooltip
              contentStyle={{
                background: '#0f151d',
                border: '1px solid #1f2a37',
                borderRadius: 8,
                fontSize: 12,
              }}
              labelStyle={{ display: 'none' }}
              formatter={(value) => [`${Number(value).toFixed(1)} ${unit}`, title]}
            />
            <Area
              type="monotone"
              dataKey="value"
              stroke={color}
              strokeWidth={2}
              fill={`url(#${gradientId})`}
              isAnimationActive={false}
              dot={false}
            />
          </AreaChart>
        </ResponsiveContainer>
      </div>
    </div>
  );
}
