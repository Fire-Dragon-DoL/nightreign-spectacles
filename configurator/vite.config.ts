import react from '@vitejs/plugin-react';
import { defineConfig } from 'vite';
import { viteSingleFile } from 'vite-plugin-singlefile';
import pkg from './package.json' with { type: 'json' };

// The build output must be ONE self-contained HTML file that works when opened
// over file:// in Chrome: dist/nightreign-spectacles-configurator.html.
// Everything (JS, CSS) is inlined; icons come from the folder the user drops.
export default defineConfig({
  base: './',
  define: {
    __APP_VERSION__: JSON.stringify(pkg.version),
  },
  plugins: [react(), viteSingleFile({ removeViteModuleLoader: true })],
  // icons/extra_icons.txt lives one level up, in the mod's repo
  server: { fs: { allow: ['..'] } },
  build: {
    target: 'chrome120',
    assetsInlineLimit: Number.MAX_SAFE_INTEGER,
    cssCodeSplit: false,
    reportCompressedSize: false,
    rollupOptions: {
      input: 'nightreign-spectacles-configurator.html',
    },
  },
});
