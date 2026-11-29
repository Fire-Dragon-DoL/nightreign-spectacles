import { describe, expect, it } from 'vitest';
import { fromFileList, type Node, sortDropped } from './drop.ts';

const file = (name: string, text = ''): Node => ({
  name,
  kind: 'file',
  file: async () => new File([text], name),
});
const dir = (name: string, kids: Node[]): Node => ({
  name,
  kind: 'directory',
  children: async () => kids,
});

describe('sortDropped', () => {
  it('a CSV and the my-icons folder at once', async () => {
    const r = await sortDropped([
      file('effects.csv', 'text_id'),
      dir('my-icons', [file('fire.png'), file('README.txt'), file('bad name.png')]),
    ]);
    expect(r.csvs.map((c) => [c.name, c.text])).toEqual([['effects.csv', 'text_id']]);
    expect(r.icons?.folder).toBe('my-icons');
    expect([...(r.icons?.files.keys() ?? [])]).toEqual(['fire']);
  });

  it('the whole mod folder', async () => {
    const r = await sortDropped([
      dir('nightreign-spectacles', [
        file('effects.csv'),
        file('powers.csv'),
        file('spectacles.ini'),
        dir('my-icons', [file('heart.png')]),
        dir('files', []),
      ]),
    ]);
    expect(r.csvs.map((c) => c.name)).toEqual(['effects.csv', 'powers.csv']);
    expect(r.icons?.files.has('heart')).toBe(true);
  });

  it('reports what it could not use', async () => {
    const r = await sortDropped([file('notes.txt'), dir('empty', [])]);
    expect(r.ignored).toEqual(['notes.txt', 'empty/']);
  });

  it('works with <input webkitdirectory> file lists', async () => {
    const mk = (path: string) => {
      const f = new File([''], path.split('/').at(-1) as string);
      Object.defineProperty(f, 'webkitRelativePath', { value: path });
      return f;
    };
    const r = await sortDropped(fromFileList([mk('my-icons/fire.png'), mk('my-icons/heart.png')]));
    expect([...(r.icons?.files.keys() ?? [])].sort()).toEqual(['fire', 'heart']);
  });
});
