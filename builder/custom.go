package main

// Your own pictures: every PNG in the "my-icons" folder next to the builder
// becomes an icon named after the file (fire.png replaces the fire icon,
// dragon.png adds a new "dragon" icon to use in effects.csv).

import (
	"fmt"
	"image"
	"image/draw"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
)

const cellSize = 128

var validIconName = regexp.MustCompile(`^[a-z0-9_]{1,32}$`)

// loadCustomIcons reads dir/*.png. Missing folder = no custom icons.
func loadCustomIcons(dir string) (map[string]*image.NRGBA, []string, error) {
	entries, err := os.ReadDir(dir)
	if err != nil {
		if os.IsNotExist(err) {
			return nil, nil, nil
		}
		return nil, nil, err
	}
	icons := map[string]*image.NRGBA{}
	var notes []string
	for _, e := range entries {
		if e.IsDir() || !strings.EqualFold(filepath.Ext(e.Name()), ".png") {
			continue
		}
		name := strings.ToLower(strings.TrimSuffix(e.Name(), filepath.Ext(e.Name())))
		if !validIconName.MatchString(name) {
			notes = append(notes, fmt.Sprintf("skipped %s: use only letters, digits and _ in the file name", e.Name()))
			continue
		}
		f, err := os.Open(filepath.Join(dir, e.Name()))
		if err != nil {
			return nil, nil, err
		}
		img, _, err := image.Decode(f)
		f.Close()
		if err != nil {
			notes = append(notes, fmt.Sprintf("skipped %s: not a readable PNG (%v)", e.Name(), err))
			continue
		}
		icons[name] = fitSquare(img, cellSize)
	}
	return icons, notes, nil
}

// fitSquare scales an image to fit a size x size square (keeping its shape,
// centred, transparent around it), averaging pixels when shrinking.
func fitSquare(src image.Image, size int) *image.NRGBA {
	b := src.Bounds()
	in := image.NewNRGBA(image.Rect(0, 0, b.Dx(), b.Dy()))
	draw.Draw(in, in.Bounds(), src, b.Min, draw.Src)
	w, h := b.Dx(), b.Dy()
	if w == 0 || h == 0 {
		return image.NewNRGBA(image.Rect(0, 0, size, size))
	}
	scale := float64(size) / float64(w)
	if s := float64(size) / float64(h); s < scale {
		scale = s
	}
	nw, nh := int(float64(w)*scale+0.5), int(float64(h)*scale+0.5)
	if nw < 1 {
		nw = 1
	}
	if nh < 1 {
		nh = 1
	}
	out := image.NewNRGBA(image.Rect(0, 0, size, size))
	ox, oy := (size-nw)/2, (size-nh)/2
	for y := 0; y < nh; y++ {
		y0, y1 := y*h/nh, (y+1)*h/nh
		if y1 <= y0 {
			y1 = y0 + 1
		}
		for x := 0; x < nw; x++ {
			x0, x1 := x*w/nw, (x+1)*w/nw
			if x1 <= x0 {
				x1 = x0 + 1
			}
			var r, g, bl, a, n int
			for sy := y0; sy < y1 && sy < h; sy++ {
				for sx := x0; sx < x1 && sx < w; sx++ {
					o := in.PixOffset(sx, sy)
					pa := int(in.Pix[o+3])
					r += int(in.Pix[o]) * pa
					g += int(in.Pix[o+1]) * pa
					bl += int(in.Pix[o+2]) * pa
					a += pa
					n++
				}
			}
			o := out.PixOffset(ox+x, oy+y)
			if a > 0 {
				out.Pix[o] = byte(r / a)
				out.Pix[o+1] = byte(g / a)
				out.Pix[o+2] = byte(bl / a)
			}
			if n > 0 {
				out.Pix[o+3] = byte(a / n)
			}
		}
	}
	return out
}

// sameImage: equal pixels (within rounding), ignoring colour under full transparency.
func sameImage(a, b *image.NRGBA) bool {
	if a.Bounds() != b.Bounds() {
		return false
	}
	for i := 0; i+3 < len(a.Pix); i += 4 {
		da, db := a.Pix[i+3], b.Pix[i+3]
		if diff(da, db) > 2 {
			return false
		}
		if da == 0 && db == 0 {
			continue
		}
		for k := 0; k < 3; k++ {
			if diff(a.Pix[i+k], b.Pix[i+k]) > 2 {
				return false
			}
		}
	}
	return true
}

func diff(x, y byte) int {
	if x > y {
		return int(x - y)
	}
	return int(y - x)
}

// mergeIcons builds the final sheet: built-in icons, replaced or extended by
// custom ones, 8 per row.
func mergeIcons(sheet *image.NRGBA, cells []iconCell, custom map[string]*image.NRGBA) (*image.NRGBA, []iconCell, []string) {
	type icon struct {
		name string
		img  *image.NRGBA
	}
	var list []icon
	var notes []string
	seen := map[string]bool{}
	for _, c := range cells {
		cut := image.NewNRGBA(image.Rect(0, 0, c.w, c.h))
		draw.Draw(cut, cut.Bounds(), sheet, image.Pt(c.x, c.y), draw.Src)
		builtin := fitSquare(cut, cellSize)
		if im, ok := custom[c.name]; ok && !sameImage(im, builtin) {
			list = append(list, icon{c.name, im})
			notes = append(notes, "your picture replaces: "+c.name)
		} else {
			// not replaced, or my-icons still holds the original picture
			list = append(list, icon{c.name, builtin})
		}
		seen[c.name] = true
	}
	var extra []string
	for name := range custom {
		if !seen[name] {
			extra = append(extra, name)
		}
	}
	sort.Strings(extra)
	for _, name := range extra {
		list = append(list, icon{name, custom[name]})
		notes = append(notes, "new icon from your picture: "+name)
	}
	const cols = 8
	rows := (len(list) + cols - 1) / cols
	if rows < 4 {
		rows = 4
	}
	out := image.NewNRGBA(image.Rect(0, 0, cols*cellSize, rows*cellSize))
	var outCells []iconCell
	for i, ic := range list {
		x, y := (i%cols)*cellSize, (i/cols)*cellSize
		draw.Draw(out, image.Rect(x, y, x+cellSize, y+cellSize), ic.img, image.Point{}, draw.Src)
		outCells = append(outCells, iconCell{ic.name, x, y, cellSize, cellSize})
	}
	return out, outCells, notes
}
