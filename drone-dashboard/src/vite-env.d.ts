/// <reference types="vite/client" />

interface ImportMetaEnv {
  /** Адрес WebSocket бэкенда (переопределяется в Docker через env). */
  readonly VITE_WS_URL?: string;
}

interface ImportMeta {
  readonly env: ImportMetaEnv;
}
