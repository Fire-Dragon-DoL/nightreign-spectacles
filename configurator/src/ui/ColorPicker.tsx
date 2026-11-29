import { useState } from 'react';
import { isColor, normalizeColor } from '../core/csv.ts';
import { Popover } from './Popover.tsx';

const PRESETS = [
  '#FF5A36',
  '#FFB000',
  '#FFE14D',
  '#7CDB4A',
  '#38C9B0',
  '#4FA3FF',
  '#9B7BFF',
  '#FF6FD0',
  '#FFFFFF',
  '#B0B0B0',
];

export function ColorPicker({
  rect,
  current,
  count,
  onPick,
  onClose,
}: {
  rect: DOMRect;
  current: string;
  count: number;
  onPick(color: string): void;
  onClose(): void;
}) {
  const [text, setText] = useState(isColor(current) ? current : '');
  const norm = normalizeColor(text);
  const ok = norm === 'none' || isColor(norm);
  return (
    <Popover rect={rect} onClose={onClose} className="color-picker" label="Choose a text colour">
      <div className="picker-head">
        <input
          type="color"
          value={isColor(norm) ? norm.toLowerCase() : '#ffffff'}
          onChange={(e) => setText(e.target.value.toUpperCase())}
          aria-label="colour"
        />
        <input
          // biome-ignore lint/a11y/noAutofocus: the picker is opened to type into it
          autoFocus
          className="hex"
          placeholder="#RRGGBB"
          value={text}
          onChange={(e) => setText(e.target.value)}
          onKeyDown={(e) => {
            if (e.key === 'Enter' && ok) onPick(norm);
          }}
        />
        <button type="button" className="primary" disabled={!ok} onClick={() => onPick(norm)}>
          Set{count > 1 ? ` ${count} rows` : ''}
        </button>
      </div>
      <div className="presets">
        {PRESETS.map((c) => (
          <button
            type="button"
            key={c}
            className="swatch big"
            style={{ background: c }}
            title={c}
            aria-label={c}
            onClick={() => onPick(c)}
          />
        ))}
        <button type="button" className="none-btn" onClick={() => onPick('none')}>
          none (colour from spectacles.ini)
        </button>
      </div>
    </Popover>
  );
}
