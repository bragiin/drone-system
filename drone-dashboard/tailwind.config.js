/** @type {import('tailwindcss').Config} */
export default {
  content: ['./index.html', './src/**/*.{ts,tsx}'],
  theme: {
    extend: {
      colors: {
        // Тёмный тактический интерфейс
        bg: '#0a0e14', // почти чёрный фон
        panel: '#0f151d', // панели
        'panel-2': '#141c26', // приподнятые карточки
        border: '#1f2a37', // разделители
        ink: '#d6e0f0', // основной текст
        muted: '#6b7c93', // вторичный текст
        // Акценты
        'neon-green': '#22e84d', // активные борта / норма
        'neon-cyan': '#22d3ee', // выбранный элемент
        'alert-red': '#ff4d4f', // алерты / низкий заряд
        'alert-amber': '#f59e0b', // предупреждения
      },
      fontFamily: {
        mono: ['ui-monospace', 'SFMono-Regular', 'Menlo', 'Consolas', 'monospace'],
      },
    },
  },
  plugins: [],
};
