import { fileURLToPath } from 'node:url';
import { expect, type Page, test } from '@playwright/test';

const page_ = fileURLToPath(
  new URL('../dist/nightreign-spectacles-configurator.html', import.meta.url),
);
// Fixed copies (not data/*.csv), so editing the shipped defaults does not break these tests.
const effectsCsv = fileURLToPath(new URL('./fixtures/effects.csv', import.meta.url));
const powersCsv = fileURLToPath(new URL('./fixtures/powers.csv', import.meta.url));
const myIcons = fileURLToPath(new URL('../../mod/my-icons', import.meta.url));

const cell = (p: Page, pos: number, col: number) =>
  p.locator(`[data-pos="${pos}"] [data-col="${col}"]`);
const iconOf = (p: Page, pos: number) => cell(p, pos, 0).locator('.iname');
const greatOf = (p: Page, pos: number) =>
  cell(p, pos, 1).locator('button[aria-pressed="true"]').getAttribute('data-control');

async function open(p: Page, csv = effectsCsv) {
  const errors: string[] = [];
  p.on('pageerror', (e) => errors.push(e.message));
  await p.goto(`file://${page_}`);
  await p.getByTestId('csv-input').setInputFiles(csv);
  await p.getByTestId('dir-input').setInputFiles(myIcons);
  await expect(p.getByText(/my-icons: \d+ pictures/)).toBeVisible();
  return errors;
}

/** Capture what "Save as" writes. */
async function stubSave(p: Page) {
  await p.evaluate(() => {
    const w = window as unknown as { saved: string[]; showSaveFilePicker: unknown };
    w.saved = [];
    w.showSaveFilePicker = async ({ suggestedName }: { suggestedName: string }) => ({
      name: suggestedName,
      createWritable: async () => ({
        write: async (s: string) => w.saved.push(s),
        close: async () => {},
      }),
      queryPermission: async () => 'granted',
      requestPermission: async () => 'granted',
    });
  });
}

test('loads a CSV and the icons folder, pictures included', async ({ page }) => {
  const errors = await open(page);
  await expect(page.getByText('1024 rows')).toBeVisible();
  await expect(iconOf(page, 0)).toHaveText('heart');
  await expect(cell(page, 0, 0).locator('img')).toHaveAttribute('src', /^data:image\/png/);
  expect(await greatOf(page, 0)).toBe('great:1');
  expect(errors).toEqual([]);
});

test('icon picker with search, and none', async ({ page }) => {
  await open(page);
  await cell(page, 1, 0).dblclick();
  const picker = page.getByRole('dialog', { name: 'Choose an icon' });
  await picker.getByPlaceholder('Search icons…').fill('helm');
  await picker.getByPlaceholder('Search icons…').press('Enter');
  await expect(iconOf(page, 1)).toHaveText('helmet');
  await expect(cell(page, 1, 0).locator('img')).toHaveAttribute('src', /^blob:/);
  // typing a letter on a selected icon cell opens the picker with it
  await page.keyboard.press('n');
  await picker.getByTitle('none: No picture').click();
  await expect(iconOf(page, 1)).toHaveText('none');
});

test('great buttons and typing great values', async ({ page }) => {
  await open(page);
  await cell(page, 2, 1).locator('[data-control="great:3"]').click();
  expect(await greatOf(page, 2)).toBe('great:3');
  await page.keyboard.press('-');
  await page.keyboard.press('1');
  expect(await greatOf(page, 2)).toBe('great:-1');
  await expect(page.getByText(/1 changed/)).toBeVisible();
});

test('drag the fill handle down to copy an icon and a great value', async ({ page }) => {
  await open(page);
  await cell(page, 0, 0).click(); // heart
  const handle = cell(page, 0, 0).locator('[data-fill]');
  const target = await cell(page, 4, 0).boundingBox();
  if (!target) throw new Error('no target');
  await handle.hover();
  await page.mouse.down();
  await page.mouse.move(target.x + 20, target.y + target.height / 2, { steps: 8 });
  await page.mouse.up();
  for (const pos of [1, 2, 3, 4]) await expect(iconOf(page, pos)).toHaveText('heart');
  await expect(iconOf(page, 5)).toHaveText('coin');

  // great: rows 0 has a star, drag it over 5..7
  await cell(page, 0, 1).click({ position: { x: 2, y: 2 } });
  const t2 = await cell(page, 3, 1).boundingBox();
  if (!t2) throw new Error('no target');
  await cell(page, 0, 1).locator('[data-fill]').hover();
  await page.mouse.down();
  await page.mouse.move(t2.x + 2, t2.y + t2.height / 2, { steps: 5 });
  await page.mouse.up();
  for (const pos of [1, 2, 3]) expect(await greatOf(page, pos)).toBe('great:1');
  expect(await greatOf(page, 4)).toBe('great:0');

  // one undo step per fill
  await page.keyboard.press('Control+z');
  expect(await greatOf(page, 1)).toBe('great:0');
  await expect(iconOf(page, 1)).toHaveText('heart');
});

test('copy and paste icon and great from one row to another', async ({ page }) => {
  await open(page);
  await page.context().grantPermissions(['clipboard-read', 'clipboard-write']);
  // icon: row 6 (coin) → row 0
  await cell(page, 6, 0).click({ position: { x: 4, y: 4 } });
  await page.getByRole('button', { name: 'Copy' }).click();
  await cell(page, 0, 0).click({ position: { x: 4, y: 4 } });
  await page.getByRole('button', { name: 'Paste' }).click();
  await expect(iconOf(page, 0)).toHaveText('coin');

  // great with the keyboard: row 0 (star) → rows 8..10 (shift+click)
  await cell(page, 0, 1).click({ position: { x: 2, y: 2 } });
  await page.keyboard.press('Control+c');
  await cell(page, 8, 1).click({ position: { x: 2, y: 2 } });
  await cell(page, 10, 1).click({ position: { x: 2, y: 2 }, modifiers: ['Shift'] });
  await page.keyboard.press('Control+v');
  for (const pos of [8, 9, 10]) expect(await greatOf(page, pos)).toBe('great:1');
  expect(await greatOf(page, 11)).toBe('great:0');

  // a whole row (icon, great, colour) by clicking its text id
  await cell(page, 3, 1).locator('[data-control="great:-3"]').click();
  await page.locator('[data-pos="3"] .cell.id').click();
  await page.keyboard.press('Control+c');
  await page.locator('[data-pos="12"] .cell.id').click();
  await page.keyboard.press('Control+v');
  await expect(iconOf(page, 12)).toHaveText('heart');
  expect(await greatOf(page, 12)).toBe('great:-3');
});

test('text colour and saving writes only the changed rows', async ({ page }) => {
  await open(page, powersCsv);
  await stubSave(page);
  await cell(page, 0, 2).dblclick();
  const dlg = page.getByRole('dialog', { name: 'Choose a text colour' });
  await dlg.getByPlaceholder('#RRGGBB').fill('ff8800');
  await dlg.getByPlaceholder('#RRGGBB').press('Enter');
  await expect(cell(page, 0, 2).locator('.cname')).toHaveText('#FF8800');
  await cell(page, 1, 1).locator('[data-control="great:-3"]').click();

  await page.getByRole('button', { name: 'Save…' }).click();
  await expect(page.getByText(/Saved powers.csv \(2 rows changed\)/)).toBeVisible();
  const saved = await page.evaluate(() => (window as unknown as { saved: string[] }).saved);
  const lines = (saved[0] ?? '').split('\n');
  expect(lines).toContain('8000000,heart,1,#FF8800,Increased Maximum HP');
  expect(lines).toContain('8000001,heart,-3,none,Increased Maximum HP');
  expect(lines[0]).toMatch(/^# Nightreign Spectacles/);
  await expect(page.getByText(/0 changed/)).toBeVisible();
  // now it saves to the same file without asking
  await expect(page.getByRole('button', { name: 'Save powers.csv' })).toBeVisible();
});

test('dropping files loads them', async ({ page }) => {
  await page.goto(`file://${page_}`);
  await page.evaluate(() => {
    const dt = new DataTransfer();
    dt.items.add(
      new File(['text_id,icon,great,text_color,name\n1,fire,0,none,Hot\n'], 'effects.csv', {
        type: 'text/csv',
      }),
    );
    dt.items.add(
      new File(['text_id,icon,great,text_color,name\n2,frost,3,none,Cold\n'], 'powers.csv'),
    );
    window.dispatchEvent(
      new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }),
    );
  });
  await expect(page.locator('.tab', { hasText: 'effects.csv' })).toBeVisible();
  await page
    .locator('.tab', { hasText: 'powers.csv' })
    .getByRole('button', { name: 'powers.csv', exact: true })
    .click();
  await expect(iconOf(page, 0)).toHaveText('frost');
});

test('filtering, then filling only the rows shown', async ({ page }) => {
  await open(page);
  await page.getByLabel('icon filter').selectOption('coin');
  const n = await page.locator('[data-pos]').count();
  expect(n).toBeGreaterThan(3);
  await cell(page, 0, 1).locator('[data-control="great:3"]').click();
  await page.keyboard.press('Shift+End');
  await page.keyboard.press('Control+d');
  expect(await greatOf(page, n - 1)).toBe('great:3');
  await expect(page.getByText(new RegExp(`${n} changed`))).toBeVisible();
});
