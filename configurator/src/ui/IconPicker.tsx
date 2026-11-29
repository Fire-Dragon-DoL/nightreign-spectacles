import { useMemo, useState } from 'react';
import { ICON_LABELS } from '../core/icons.ts';
import { Popover } from './Popover.tsx';

export function IconPicker({
  rect,
  choices,
  pictures,
  current,
  initial,
  count,
  onPick,
  onClose,
}: {
  rect: DOMRect;
  choices: string[];
  pictures: ReadonlyMap<string, string>;
  current: string;
  initial: string;
  count: number;
  onPick(icon: string): void;
  onClose(): void;
}) {
  const [q, setQ] = useState(initial);
  const list = useMemo(() => {
    const t = q.trim().toLowerCase();
    const all = ['none', ...choices];
    if (!t) return all;
    return all.filter((n) => n.includes(t) || (ICON_LABELS.get(n) ?? '').toLowerCase().includes(t));
  }, [q, choices]);

  return (
    <Popover rect={rect} onClose={onClose} className="icon-picker" label="Choose an icon">
      <div className="picker-head">
        <input
          // biome-ignore lint/a11y/noAutofocus: the picker is opened to type into it
          autoFocus
          placeholder="Search icons…"
          value={q}
          onChange={(e) => setQ(e.target.value)}
          onKeyDown={(e) => {
            if (e.key === 'Enter' && list[0]) onPick(list[0]);
          }}
        />
        <span className="muted">{count > 1 ? `for ${count} rows` : ''}</span>
      </div>
      <div className="tiles">
        {list.map((n) => {
          const url = pictures.get(n);
          const label = n === 'none' ? 'No picture' : (ICON_LABELS.get(n) ?? 'your own icon');
          return (
            <button
              type="button"
              key={n}
              className={`tile${n === current ? ' on' : ''}${n === 'none' ? ' none' : ''}`}
              title={`${n}: ${label}`}
              onClick={() => onPick(n)}
            >
              {n === 'none' ? (
                <span className="tile-pic none">∅</span>
              ) : url ? (
                <img
                  className="tile-pic"
                  src={url}
                  alt=""
                  width={40}
                  height={40}
                  draggable={false}
                />
              ) : (
                <span className="tile-pic missing">?</span>
              )}
              <span className="tile-name">{n}</span>
            </button>
          );
        })}
        {list.length === 0 && <div className="muted">No icon called “{q}”.</div>}
      </div>
    </Popover>
  );
}
