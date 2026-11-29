import { defineConfig } from '@playwright/test';

// E2E tests run against the BUILT single-file page
// (dist/nightreign-spectacles-configurator.html) opened over file://, exactly
// how it is used. Run `pnpm build` first. Uses the installed Google Chrome.
export default defineConfig({
  testDir: './e2e',
  fullyParallel: true,
  forbidOnly: !!process.env.CI,
  retries: process.env.CI ? 1 : 0,
  reporter: process.env.CI ? 'github' : 'list',
  use: {
    channel: 'chrome',
    trace: 'retain-on-failure',
  },
});
