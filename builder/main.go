// spectacles-builder: puts the Nightreign Spectacles icons into the game's
// menu sprite sheets, using your own copy of the game's files.
//
// It reads menu/01_common_h.sblytbnd.dcx + menu/01_common_h.tpf.dcx (and the
// _l low-resolution pair) out of the game archives, adds one sprite sheet with
// the icons, and writes the modified copies into the mod's "files" folder,
// where ME3 loads them instead of the originals. The game folder itself is
// never modified.
package main

import (
	"bufio"
	"bytes"
	_ "embed"
	"errors"
	"flag"
	"fmt"
	"image"
	"image/draw"
	_ "image/png"
	"io"
	"os"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
)

var version = "dev"

//go:embed assets/atlas.png
var atlasPNG []byte

//go:embed assets/atlas.txt
var atlasTXT string

const sheetName = "SB_Spectacles"

var logw io.Writer = os.Stdout

func logf(format string, a ...any) {
	fmt.Fprintf(logw, format+"\n", a...)
}

func main() {
	var (
		gameDir = flag.String("game", "", "Nightreign 'Game' folder (found automatically if not given)")
		outDir  = flag.String("out", "", "where to write the mod files (default: the 'files' folder next to this program)")
		fromDir = flag.String("from-dir", "", "read the original menu files from this unpacked folder instead of the archives")
		noPause = flag.Bool("no-pause", false, "do not wait for Enter at the end")
		dump    = flag.Bool("dump", false, "also save the untouched original files (for troubleshooting)")
	)
	flag.Parse()
	if flag.NArg() > 0 && *gameDir == "" {
		*gameDir = flag.Arg(0) // drag and drop of the game folder onto the exe
	}

	exeDir := "."
	if exe, err := os.Executable(); err == nil {
		exeDir = filepath.Dir(exe)
	}
	if *outDir == "" {
		*outDir = filepath.Join(exeDir, "files")
	}
	logFile, err := os.Create(filepath.Join(exeDir, "spectacles-builder.log"))
	if err == nil {
		logw = io.MultiWriter(os.Stdout, logFile)
		defer logFile.Close()
	}

	code := 0
	if err := runWith(*gameDir, *outDir, *fromDir, *dump, filepath.Join(exeDir, "my-icons")); err != nil {
		logf("")
		logf("FAILED: %v", err)
		logf("Nothing in your game folder was changed. Please send spectacles-builder.log if you need help.")
		code = 1
	}
	if !*noPause && runtime.GOOS == "windows" {
		fmt.Print("\nPress Enter to close this window...")
		bufio.NewReader(os.Stdin).ReadString('\n')
	}
	os.Exit(code)
}

func run(gameDir, outDir, fromDir string, dump bool) error {
	return runWith(gameDir, outDir, fromDir, dump, "")
}

func runWith(gameDir, outDir, fromDir string, dump bool, iconsDir string) error {
	logf("Nightreign Spectacles icon installer %s", version)
	logf("")

	var archives []*archive
	var oo compressor
	if fromDir == "" {
		if gameDir == "" {
			gameDir = findGameDir()
			if gameDir == "" {
				return errors.New("could not find Nightreign. Drag your game folder (the one with nightreign.exe) onto spectacles-builder.exe, or run it with -game \"<folder>\"")
			}
		}
		gameDir = normaliseGameDir(gameDir)
		logf("Game folder: %s", gameDir)
		var err error
		oo, err = loadOodle(gameDir)
		if err != nil {
			return fmt.Errorf("could not load the game's Oodle library: %w", err)
		}
		logf("Reading the game archives (this takes a few seconds)...")
		archives, err = openGameArchives(gameDir, logf)
		if err != nil {
			return err
		}
	} else {
		logf("Reading original files from %s", fromDir)
		if gameDir != "" {
			oo, _ = loadOodle(normaliseGameDir(gameDir))
		}
	}

	if gameDir != "" && isInside(outDir, normaliseGameDir(gameDir)) {
		return fmt.Errorf("refusing to write into the game folder (%s); the mod's files must live outside it", outDir)
	}

	cells, err := parseAtlasTXT(atlasTXT)
	if err != nil {
		return err
	}
	full, err := decodeAtlas()
	if err != nil {
		return err
	}
	if iconsDir != "" {
		custom, notes, err := loadCustomIcons(iconsDir)
		if err != nil {
			return fmt.Errorf("reading %s: %w", iconsDir, err)
		}
		for _, n := range notes {
			logf("  my-icons: %s", n)
		}
		if len(custom) > 0 {
			var merged []string
			full, cells, merged = mergeIcons(full, cells, custom)
			if len(merged) == 0 {
				logf("my-icons holds only the original pictures: nothing replaced")
			}
			for _, n := range merged {
				logf("  %s", n)
			}
		}
	}

	done := 0
	for _, variant := range []string{"_h", "_l"} {
		layoutPath := "/menu/01_common" + variant + ".sblytbnd.dcx"
		texPath := "/menu/01_common" + variant + ".tpf.dcx"
		logf("")
		logf("== %s and %s", strings.TrimPrefix(layoutPath, "/"), strings.TrimPrefix(texPath, "/"))
		read := func(p string) ([]byte, error) {
			if fromDir != "" {
				return os.ReadFile(filepath.Join(fromDir, filepath.FromSlash(strings.TrimPrefix(p, "/"))))
			}
			return readFromArchives(archives, p)
		}
		layoutDCX, err := read(layoutPath)
		if err != nil {
			if errors.Is(err, os.ErrNotExist) {
				logf("  not in this game version, skipped")
				continue
			}
			return fmt.Errorf("reading %s: %w", layoutPath, err)
		}
		texDCX, err := read(texPath)
		if err != nil {
			return fmt.Errorf("reading %s: %w", texPath, err)
		}
		if dump {
			for p, d := range map[string][]byte{layoutPath: layoutDCX, texPath: texDCX} {
				dst := filepath.Join(outDir, "..", "original-files", filepath.FromSlash(strings.TrimPrefix(p, "/")))
				_ = os.MkdirAll(filepath.Dir(dst), 0o755)
				_ = os.WriteFile(dst, d, 0o644)
			}
		}

		newLayout, newTex, report, err := patchPair(layoutDCX, texDCX, full, cells, oo)
		if err != nil {
			return fmt.Errorf("%s: %w", variant, err)
		}
		for _, line := range report {
			logf("  %s", line)
		}
		for p, d := range map[string][]byte{layoutPath: newLayout, texPath: newTex} {
			dst := filepath.Join(outDir, filepath.FromSlash(strings.TrimPrefix(p, "/")))
			if err := os.MkdirAll(filepath.Dir(dst), 0o755); err != nil {
				return err
			}
			if err := os.WriteFile(dst, d, 0o644); err != nil {
				return err
			}
			logf("  wrote %s (%d KB)", dst, len(d)/1024)
		}
		if err := verifyPair(newLayout, newTex, len(cells), oo); err != nil {
			return fmt.Errorf("the written files did not read back correctly: %w", err)
		}
		logf("  checked: the new files read back fine")
		done++
	}
	if done == 0 {
		return errors.New("did not find the menu files in the game archives")
	}
	logf("")
	logf("All done! The icons are installed in the mod. Start the game with the Spectacles ME3 profile.")
	logf("Run this again after a game update.")
	return nil
}

func parseAtlasTXT(s string) ([]iconCell, error) {
	var cells []iconCell
	for _, line := range strings.Split(strings.TrimSpace(s), "\n") {
		f := strings.Fields(line)
		if len(f) != 5 {
			continue
		}
		var v [4]int
		for i := range v {
			n, err := strconv.Atoi(f[i+1])
			if err != nil {
				return nil, fmt.Errorf("bad atlas line %q", line)
			}
			v[i] = n
		}
		cells = append(cells, iconCell{f[0], v[0], v[1], v[2], v[3]})
	}
	if len(cells) == 0 {
		return nil, errors.New("no icons embedded")
	}
	return cells, nil
}

func decodeAtlas() (*image.NRGBA, error) {
	img, _, err := image.Decode(bytes.NewReader(atlasPNG))
	if err != nil {
		return nil, fmt.Errorf("embedded icon sheet: %w", err)
	}
	out := image.NewNRGBA(img.Bounds())
	draw.Draw(out, out.Bounds(), img, img.Bounds().Min, draw.Src)
	return out, nil
}

// halfSize shrinks the sheet 2x with a box filter (for half-resolution layouts).
func halfSize(src *image.NRGBA) *image.NRGBA {
	w, h := src.Bounds().Dx()/2, src.Bounds().Dy()/2
	dst := image.NewNRGBA(image.Rect(0, 0, w, h))
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			var r, g, b, a int
			for dy := 0; dy < 2; dy++ {
				for dx := 0; dx < 2; dx++ {
					o := src.PixOffset(x*2+dx, y*2+dy)
					pa := int(src.Pix[o+3])
					r += int(src.Pix[o]) * pa
					g += int(src.Pix[o+1]) * pa
					b += int(src.Pix[o+2]) * pa
					a += pa
				}
			}
			o := dst.PixOffset(x, y)
			if a > 0 {
				dst.Pix[o] = byte(r / a)
				dst.Pix[o+1] = byte(g / a)
				dst.Pix[o+2] = byte(b / a)
			}
			dst.Pix[o+3] = byte(a / 4)
		}
	}
	return dst
}

// patchPair adds our sheet to one sblytbnd + tpf pair.
func patchPair(layoutDCX, texDCX []byte, full *image.NRGBA, cells []iconCell, oo compressor) ([]byte, []byte, []string, error) {
	var report []string
	layoutRaw, layoutInfo, err := dcxDecompress(layoutDCX, oo)
	if err != nil {
		return nil, nil, nil, fmt.Errorf("unpacking the layouts: %w", err)
	}
	texRaw, texInfo, err := dcxDecompress(texDCX, oo)
	if err != nil {
		return nil, nil, nil, fmt.Errorf("unpacking the textures: %w", err)
	}
	binder, err := readBND4(layoutRaw)
	if err != nil {
		return nil, nil, nil, fmt.Errorf("reading the layouts: %w", err)
	}
	st, err := learnStyle(binder)
	if err != nil {
		return nil, nil, nil, err
	}
	report = append(report, fmt.Sprintf("%d layout files; example sprite name %q; half resolution: %v",
		len(binder.files), st.sampleSprite, st.half))

	sheet := full
	if st.half {
		sheet = halfSize(full)
	}
	w, h := sheet.Bounds().Dx(), sheet.Bounds().Dy()
	addLayout(binder, st, sheetName, makeLayout(st, sheetName, w, h, cells))
	newLayoutRaw, err := binder.write()
	if err != nil {
		return nil, nil, nil, err
	}

	t, err := readTPF(texRaw)
	if err != nil {
		return nil, nil, nil, fmt.Errorf("reading the textures: %w", err)
	}
	if t.has(sheetName) {
		return nil, nil, nil, errors.New("these files already contain the Spectacles icons (did you point the builder at the mod's own files?)")
	}
	var flags1 byte
	for _, tx := range t.textures {
		if tx.flags1 <= 1 {
			flags1 = tx.flags1
			break
		}
	}
	newTexRaw, err := t.withTexture(sheetName, 9, flags1, ddsBGRA(w, h, sheet.Pix))
	if err != nil {
		return nil, nil, nil, err
	}
	report = append(report, fmt.Sprintf("%d textures + our %dx%d icon sheet; %d icons", len(t.textures), w, h, len(cells)))

	layoutOut, _, err := dcxCompress(newLayoutRaw, layoutInfo, oo)
	if err != nil {
		return nil, nil, nil, err
	}
	texOut, _, err := dcxCompress(newTexRaw, texInfo, oo)
	if err != nil {
		return nil, nil, nil, err
	}
	return layoutOut, texOut, report, nil
}

func verifyPair(layoutDCX, texDCX []byte, icons int, oo compressor) error {
	raw, _, err := dcxDecompress(layoutDCX, oo)
	if err != nil {
		return err
	}
	b, err := readBND4(raw)
	if err != nil {
		return err
	}
	found := false
	for _, f := range b.files {
		if strings.HasSuffix(f.name, sheetName+".layout") {
			found = strings.Count(string(f.data), "<SubTexture") == icons
		}
	}
	if !found {
		return errors.New("our layout is missing")
	}
	traw, _, err := dcxDecompress(texDCX, oo)
	if err != nil {
		return err
	}
	t, err := readTPF(traw)
	if err != nil {
		return err
	}
	if !t.has(sheetName) {
		return errors.New("our texture is missing")
	}
	return nil
}

// isInside reports whether path p is dir or somewhere below it.
func isInside(p, dir string) bool {
	ap, err1 := filepath.Abs(p)
	ad, err2 := filepath.Abs(dir)
	if err1 != nil || err2 != nil {
		return false
	}
	rel, err := filepath.Rel(ad, ap)
	return err == nil && rel != ".." && !strings.HasPrefix(rel, ".."+string(filepath.Separator))
}

// normaliseGameDir accepts the Game folder, its parent, or nightreign.exe.
func normaliseGameDir(p string) string {
	p = strings.Trim(p, `"`)
	if st, err := os.Stat(p); err == nil && !st.IsDir() {
		p = filepath.Dir(p)
	}
	if _, err := os.Stat(filepath.Join(p, "Data0.bhd")); err != nil {
		if _, err := os.Stat(filepath.Join(p, "Game", "Data0.bhd")); err == nil {
			return filepath.Join(p, "Game")
		}
	}
	return p
}

func findGameDir() string {
	for _, lib := range steamLibraries() {
		p := filepath.Join(lib, "steamapps", "common", "ELDEN RING NIGHTREIGN", "Game")
		if _, err := os.Stat(filepath.Join(p, "Data0.bhd")); err == nil {
			return p
		}
	}
	return ""
}

// steamLibraries lists Steam library folders from libraryfolders.vdf.
func steamLibraries() []string {
	var roots []string
	roots = append(roots, steamRootFromRegistry()...)
	roots = append(roots,
		`C:\Program Files (x86)\Steam`, `C:\Program Files\Steam`,
		filepath.Join(os.Getenv("HOME"), ".steam", "steam"),
		filepath.Join(os.Getenv("HOME"), ".local", "share", "Steam"))
	seen := map[string]bool{}
	var libs []string
	add := func(p string) {
		k := strings.ToLower(filepath.Clean(p))
		if p != "" && !seen[k] {
			seen[k] = true
			libs = append(libs, p)
		}
	}
	for _, r := range roots {
		add(r)
		data, err := os.ReadFile(filepath.Join(r, "steamapps", "libraryfolders.vdf"))
		if err != nil {
			continue
		}
		for _, line := range strings.Split(string(data), "\n") {
			f := strings.Fields(strings.TrimSpace(line))
			if len(f) >= 2 && strings.Trim(f[0], `"`) == "path" {
				v := strings.Join(f[1:], " ")
				v = strings.Trim(v, `"`)
				add(strings.ReplaceAll(v, `\\`, `\`))
			}
		}
	}
	// other drives
	for _, d := range "DEFGH" {
		add(string(d) + `:\SteamLibrary`)
		add(string(d) + `:\Steam`)
	}
	return libs
}
