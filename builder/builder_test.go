package main

import (
	"bytes"
	"crypto/aes"
	"crypto/rand"
	"crypto/rsa"
	"crypto/x509"
	"encoding/binary"
	"encoding/pem"
	"fmt"
	"image"
	"image/draw"
	"image/png"
	"math/big"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// ---------------------------------------------------------------- archives

// rsaWrap is what FromSoftware's tools do: raw RSA with the private key on
// 255-byte chunks, each output block 256 bytes.
func rsaWrap(t *testing.T, plain []byte, key *rsa.PrivateKey) []byte {
	for len(plain)%255 != 0 {
		plain = append(plain, 0)
	}
	var out []byte
	for i := 0; i < len(plain); i += 255 {
		m := new(big.Int).SetBytes(plain[i : i+255])
		c := new(big.Int).Exp(m, key.D, key.N)
		b := c.Bytes()
		blk := make([]byte, 256)
		copy(blk[256-len(b):], b)
		out = append(out, blk...)
	}
	return out
}

type fakeFile struct {
	path string
	data []byte
	aes  bool
}

// makeBHD5 builds an index + data pair like the game's.
func makeBHD5(t *testing.T, files []fakeFile) (bhd []byte, bdt []byte) {
	le := binary.LittleEndian
	bdt = []byte("BDF4" + strings.Repeat("\x00", 44))
	type rec struct {
		hash            uint64
		padded, logical uint32
		offset          uint64
		key             []byte
		start, end      int64
	}
	var recs []rec
	for _, f := range files {
		for len(bdt)%16 != 0 {
			bdt = append(bdt, 0)
		}
		data := append([]byte(nil), f.data...)
		logical := len(data)
		for len(data)%16 != 0 {
			data = append(data, 0)
		}
		r := rec{hash: pathHash64(f.path), padded: uint32(len(data)), logical: uint32(logical), offset: uint64(len(bdt))}
		if f.aes {
			r.key = make([]byte, 16)
			rand.Read(r.key)
			c, _ := aes.NewCipher(r.key)
			r.start, r.end = 0, int64(len(data))
			for o := 0; o < len(data); o += 16 {
				c.Encrypt(data[o:o+16], data[o:o+16])
			}
		}
		bdt = append(bdt, data...)
		recs = append(recs, r)
	}
	buckets := 3
	// layout: header(28+salt) | bucket table | records | aes tables
	salt := []byte("salt")
	hdr := 28 + len(salt)
	table := hdr
	recordsAt := table + buckets*8
	byBucket := make([][]rec, buckets)
	for _, r := range recs {
		byBucket[r.hash%uint64(buckets)] = append(byBucket[r.hash%uint64(buckets)], r)
	}
	aesAt := recordsAt + len(recs)*40
	d := make([]byte, aesAt)
	copy(d, "BHD5")
	d[4] = 0xFF
	le.PutUint32(d[8:], 1)
	le.PutUint32(d[16:], uint32(buckets))
	le.PutUint32(d[20:], uint32(table))
	le.PutUint32(d[24:], uint32(len(salt)))
	copy(d[28:], salt)
	p := recordsAt
	for b := 0; b < buckets; b++ {
		le.PutUint32(d[table+b*8:], uint32(len(byBucket[b])))
		le.PutUint32(d[table+b*8+4:], uint32(p))
		for _, r := range byBucket[b] {
			le.PutUint64(d[p:], r.hash)
			le.PutUint32(d[p+8:], r.padded)
			le.PutUint32(d[p+12:], r.logical)
			le.PutUint64(d[p+16:], r.offset)
			if r.key != nil {
				le.PutUint64(d[p+32:], uint64(len(d)))
				a := make([]byte, 20+16)
				copy(a, r.key)
				le.PutUint32(a[16:], 1)
				le.PutUint64(a[20:], uint64(r.start))
				le.PutUint64(a[28:], uint64(r.end))
				d = append(d, a...)
			}
			p += 40
		}
	}
	le.PutUint32(d[12:], uint32(len(d)))
	return d, bdt
}

func TestArchiveRoundTrip(t *testing.T) {
	key, err := rsa.GenerateKey(rand.Reader, 2048)
	if err != nil {
		t.Fatal(err)
	}
	pemText := string(pem.EncodeToMemory(&pem.Block{Type: "RSA PUBLIC KEY", Bytes: x509.MarshalPKCS1PublicKey(&key.PublicKey)}))
	files := []fakeFile{
		{"/menu/01_common_h.sblytbnd.dcx", []byte("layouts!"), false},
		{"/menu/01_common_h.tpf.dcx", bytes.Repeat([]byte("texture"), 1000), true},
		{"/msg/engus/item.msgbnd.dcx", []byte("text"), false},
	}
	plainBHD, bdt := makeBHD5(t, files)
	dir := t.TempDir()
	os.WriteFile(filepath.Join(dir, "Data0.bhd"), rsaWrap(t, plainBHD, key), 0o644)
	os.WriteFile(filepath.Join(dir, "Data0.bdt"), bdt, 0o644)

	nightreignKeys["testkey"] = pemText
	defer delete(nightreignKeys, "testkey")
	a, err := openArchive(filepath.Join(dir, "Data0.bhd"), "testkey")
	if err != nil {
		t.Fatal(err)
	}
	for _, f := range files {
		got, found, err := a.read(strings.ToUpper(f.path)) // hash is case-insensitive
		if err != nil || !found {
			t.Fatalf("%s: found=%v err=%v", f.path, found, err)
		}
		if !bytes.Equal(got, f.data) {
			t.Fatalf("%s: wrong bytes", f.path)
		}
	}
	if _, found, _ := a.read("/nope.bin"); found {
		t.Fatal("found a file that is not there")
	}
}

func TestPathHash(t *testing.T) {
	// leading slash and backslashes do not matter
	if pathHash64("menu\\01_common_h.tpf.dcx") != pathHash64("/MENU/01_common_h.tpf.dcx") {
		t.Fatal("hash not normalised")
	}
	// known value: base 133 over "/a"
	if pathHash64("a") != uint64('/')*133+uint64('a') {
		t.Fatal("hash formula")
	}
}

// The real keys parse.
func TestRealKeysParse(t *testing.T) {
	for name, k := range nightreignKeys {
		if _, err := rsaUnwrap(make([]byte, 256), k); err != nil {
			t.Fatalf("%s: %v", name, err)
		}
	}
	if len(nightreignKeys) < 5 {
		t.Fatal("keys missing")
	}
}

// ---------------------------------------------------------------- formats

func sampleLayout(half bool) string {
	if half {
		return "\xEF\xBB\xBF<TextureAtlas imagePath=\"W:\\menu\\SB_KeyGuide.png\" width=\"512\" height=\"512\">\r\n" +
			"\t<SubTexture name=\"KG_R_R.png\" x=\"0\" y=\"0\" width=\"32\" height=\"32\" half=\"1\" originalWidth=\"64\" originalHeight=\"64\"/>\r\n" +
			"</TextureAtlas>\r\n"
	}
	return "\xEF\xBB\xBF<TextureAtlas imagePath=\"W:\\menu\\SB_KeyGuide.png\" width=\"1024\" height=\"1024\">\r\n" +
		"\t<SubTexture name=\"KG_R_R.png\" x=\"0\" y=\"0\" width=\"64\" height=\"64\" half=\"0\"/>\r\n" +
		"\t<SubTexture name=\"KG_R_D.png\" x=\"64\" y=\"0\" width=\"64\" height=\"64\" half=\"0\"/>\r\n" +
		"</TextureAtlas>\r\n"
}

func sampleBinder(half bool) *bnd4 {
	b := &bnd4{unicode: true, extended: 4, bitBigEndian: false}
	copy(b.version[:], "07D7R6\x00\x00")
	b.formatRaw = 0x74
	b.format = normalisedFormat(b.formatRaw, b.bitBigEndian)
	b.files = []bndFile{
		{flags: 0x02, id: 0, name: `N:\GR\data\INTERROOT_win64\menu\ScaleformLayout\01_common\SB_KeyGuide.layout`, data: []byte(sampleLayout(half))},
		{flags: 0x02, id: 1, name: `N:\GR\data\INTERROOT_win64\menu\ScaleformLayout\01_common\SB_Other.layout`, data: []byte(sampleLayout(half))},
	}
	return b
}

func TestBND4RoundTrip(t *testing.T) {
	b := sampleBinder(false)
	raw, err := b.write()
	if err != nil {
		t.Fatal(err)
	}
	b2, err := readBND4(raw)
	if err != nil {
		t.Fatal(err)
	}
	if len(b2.files) != 2 || b2.files[1].name != b.files[1].name || !bytes.Equal(b2.files[0].data, b.files[0].data) {
		t.Fatal("round trip mismatch")
	}
	if b2.files[0].flags != b.files[0].flags || b2.files[1].id != 1 {
		t.Fatal("flags/ids lost")
	}
	raw2, _ := b2.write()
	if !bytes.Equal(raw, raw2) {
		t.Fatal("not byte-identical on second write")
	}
}

func makeTPF(t *testing.T, textures map[string][]byte, order []string) []byte {
	le := binary.LittleEndian
	var w bytes.Buffer
	w.WriteString("TPF\x00")
	binary.Write(&w, le, uint32(0))
	binary.Write(&w, le, uint32(len(order)))
	w.Write([]byte{0, 3, 1, 0})
	hdrAt := make([]int, len(order))
	for i := range order {
		hdrAt[i] = w.Len()
		w.Write(make([]byte, 20))
	}
	nameAt := make([]int, len(order))
	for i, n := range order {
		nameAt[i] = w.Len()
		for _, r := range n {
			binary.Write(&w, le, uint16(r))
		}
		w.Write([]byte{0, 0})
	}
	out := w.Bytes()
	first := len(out)
	for i, n := range order {
		off := len(out)
		out = append(out, textures[n]...)
		h := hdrAt[i]
		le.PutUint32(out[h:], uint32(off))
		le.PutUint32(out[h+4:], uint32(len(textures[n])))
		out[h+8] = 102
		out[h+10] = 1
		le.PutUint32(out[h+12:], uint32(nameAt[i]))
	}
	le.PutUint32(out[4:], uint32(len(out)-first))
	return out
}

func TestTPFAppend(t *testing.T) {
	tex := map[string][]byte{"SB_A": bytes.Repeat([]byte{1}, 100), "SB_B": bytes.Repeat([]byte{2}, 37)}
	raw := makeTPF(t, tex, []string{"SB_A", "SB_B"})
	tp, err := readTPF(raw)
	if err != nil {
		t.Fatal(err)
	}
	dds := ddsBGRA(4, 2, bytes.Repeat([]byte{10, 20, 30, 255}, 8))
	out, err := tp.withTexture("SB_Spectacles", 9, 0, dds)
	if err != nil {
		t.Fatal(err)
	}
	t2, err := readTPF(out)
	if err != nil {
		t.Fatal(err)
	}
	if len(t2.textures) != 3 || !t2.has("SB_Spectacles") {
		t.Fatal("texture not added")
	}
	for _, tx := range t2.textures {
		got := out[tx.offset : tx.offset+tx.size]
		switch tx.name {
		case "SB_Spectacles":
			if !bytes.Equal(got, dds) || tx.format != 9 {
				t.Fatal("our texture wrong")
			}
			if tx.offset%16 != 0 {
				t.Fatal("our texture not aligned")
			}
		default:
			if !bytes.Equal(got, tex[tx.name]) || tx.format != 102 {
				t.Fatalf("%s changed", tx.name)
			}
		}
	}
	// data size rule kept: end of file minus first texture
	first := t2.textures[0].offset
	if binary.LittleEndian.Uint32(out[4:]) != uint32(len(out))-first {
		t.Fatal("data size field")
	}
	// DDS pixel swizzle RGBA -> BGRA
	if dds[128] != 30 || dds[129] != 20 || dds[130] != 10 || dds[131] != 255 {
		t.Fatal("dds channel order")
	}
}

func TestLayoutStyleAndPatch(t *testing.T) {
	cells, err := parseAtlasTXT(atlasTXT)
	if err != nil || len(cells) < 20 {
		t.Fatalf("embedded atlas: %v (%d cells)", err, len(cells))
	}
	full, err := decodeAtlas()
	if err != nil {
		t.Fatal(err)
	}
	for _, half := range []bool{false, true} {
		b := sampleBinder(half)
		layoutRaw, _ := b.write()
		tex := makeTPF(t, map[string][]byte{"SB_KeyGuide": make([]byte, 300)}, []string{"SB_KeyGuide"})
		layoutDCX, _, _ := dcxCompress(layoutRaw, dflt, nil)
		texDCX, _, _ := dcxCompress(tex, dflt, nil)

		nl, nt, report, err := patchPair(layoutDCX, texDCX, full, cells, nil)
		if err != nil {
			t.Fatal(err)
		}
		t.Log(report)
		if err := verifyPair(nl, nt, len(cells), nil); err != nil {
			t.Fatal(err)
		}
		raw, _, _ := dcxDecompress(nl, nil)
		b2, _ := readBND4(raw)
		if len(b2.files) != 3 {
			t.Fatal("layout not added")
		}
		ours := b2.files[2]
		if !strings.HasSuffix(ours.name, `\01_common\SB_Spectacles.layout`) || ours.id != 2 || ours.flags != b.files[0].flags {
			t.Fatalf("new member %q id %d flags %x", ours.name, ours.id, ours.flags)
		}
		text := string(ours.data)
		if !strings.Contains(text, `imagePath="W:\menu\SB_Spectacles.png"`) ||
			!strings.Contains(text, `name="SB_Spectacles_fire.png"`) || !strings.Contains(text, "\r\n") {
			t.Fatalf("layout text:\n%s", text)
		}
		traw, _, _ := dcxDecompress(nt, nil)
		tp, _ := readTPF(traw)
		var ourSize uint32
		for _, tx := range tp.textures {
			if tx.name == "SB_Spectacles" {
				ourSize = tx.size
			}
		}
		w, h := full.Bounds().Dx(), full.Bounds().Dy()
		if half {
			w, h = w/2, h/2
			if !strings.Contains(text, `width="64" height="64" half="1" originalWidth="128" originalHeight="128"`) {
				t.Fatalf("half layout text:\n%s", text)
			}
		} else if !strings.Contains(text, `x="128" y="0" width="128" height="128" half="0"`) {
			t.Fatalf("full layout text:\n%s", text)
		}
		if ourSize != uint32(128+w*h*4) {
			t.Fatalf("texture size %d for %dx%d", ourSize, w, h)
		}
		// running twice is refused (would stack icons)
		if _, _, _, err := patchPair(nl, nt, full, cells, nil); err == nil {
			t.Fatal("second patch should be refused")
		}
	}
}

func TestDCXRoundTrip(t *testing.T) {
	data := bytes.Repeat([]byte("hello nightreign "), 500)
	c, _, err := dcxCompress(data, dflt, nil)
	if err != nil {
		t.Fatal(err)
	}
	got, info, err := dcxDecompress(c, nil)
	if err != nil || !bytes.Equal(got, data) || info.tag != "DFLT" {
		t.Fatal("dcx round trip", err)
	}
	if len(c) < dcxHeaderSize || string(c[40:44]) != "DFLT" {
		t.Fatal("header")
	}
}

func TestRunFromDir(t *testing.T) {
	src := t.TempDir()
	out := t.TempDir()
	os.MkdirAll(filepath.Join(src, "menu"), 0o755)
	for _, v := range []string{"_h", "_l"} {
		b := sampleBinder(v == "_l")
		raw, _ := b.write()
		l, _, _ := dcxCompress(raw, dflt, nil)
		tex := makeTPF(t, map[string][]byte{"SB_KeyGuide": make([]byte, 64)}, []string{"SB_KeyGuide"})
		tx, _, _ := dcxCompress(tex, dflt, nil)
		os.WriteFile(filepath.Join(src, "menu", "01_common"+v+".sblytbnd.dcx"), l, 0o644)
		os.WriteFile(filepath.Join(src, "menu", "01_common"+v+".tpf.dcx"), tx, 0o644)
	}
	var log bytes.Buffer
	logw = &log
	defer func() { logw = os.Stdout }()
	if err := run("", out, src, false); err != nil {
		t.Fatalf("%v\n%s", err, log.String())
	}
	for _, f := range []string{"01_common_h.sblytbnd.dcx", "01_common_h.tpf.dcx", "01_common_l.sblytbnd.dcx", "01_common_l.tpf.dcx"} {
		if _, err := os.Stat(filepath.Join(out, "menu", f)); err != nil {
			t.Fatalf("missing %s\n%s", f, log.String())
		}
	}
	t.Log(log.String())
}

func TestRefusesToWriteIntoGameFolder(t *testing.T) {
	game := t.TempDir()
	os.WriteFile(filepath.Join(game, "Data0.bhd"), []byte("x"), 0o644)
	var log bytes.Buffer
	logw = &log
	defer func() { logw = os.Stdout }()
	err := run(game, filepath.Join(game, "files"), t.TempDir(), false)
	if err == nil || !strings.Contains(err.Error(), "refusing") {
		t.Fatalf("expected refusal, got %v", err)
	}
	if !isInside(filepath.Join(game, "a", "b"), game) || isInside(t.TempDir(), game) {
		t.Fatal("isInside")
	}
}

func TestCustomIcons(t *testing.T) {
	dir := t.TempDir()
	write := func(name string, w, h int) {
		img := image.NewNRGBA(image.Rect(0, 0, w, h))
		for i := range img.Pix {
			img.Pix[i] = 200
		}
		f, _ := os.Create(filepath.Join(dir, name))
		png.Encode(f, img)
		f.Close()
	}
	write("fire.png", 300, 300)   // replaces a built-in icon
	write("Dragon.png", 64, 32)   // new icon, name lowercased, not square
	write("bad name.png", 10, 10) // refused
	os.WriteFile(filepath.Join(dir, "notes.txt"), []byte("x"), 0o644)
	custom, notes, err := loadCustomIcons(dir)
	if err != nil || len(custom) != 2 || len(notes) != 1 {
		t.Fatalf("custom=%d notes=%v err=%v", len(custom), notes, err)
	}
	cells, _ := parseAtlasTXT(atlasTXT)
	full, _ := decodeAtlas()
	sheet, out, _ := mergeIcons(full, cells, custom)
	if len(out) != len(cells)+1 || out[len(out)-1].name != "dragon" {
		t.Fatalf("cells %d last %q", len(out), out[len(out)-1].name)
	}
	if sheet.Bounds().Dx() != 1024 || sheet.Bounds().Dy() != 512 {
		t.Fatalf("sheet %v", sheet.Bounds())
	}
	// fire cell now holds the custom grey; dragon is letterboxed (transparent top row)
	o := sheet.PixOffset(64, 64)
	if sheet.Pix[o] != 200 || sheet.Pix[o+3] != 200 {
		t.Fatal("fire not replaced")
	}
	d := out[len(out)-1]
	if sheet.Pix[sheet.PixOffset(d.x+64, d.y+2)+3] != 0 || sheet.Pix[sheet.PixOffset(d.x+64, d.y+64)+3] == 0 {
		t.Fatal("dragon not fitted/centred")
	}
	// the shipped originals in my-icons change nothing and are not reported
	orig := t.TempDir()
	for _, c := range cells {
		cut := image.NewNRGBA(image.Rect(0, 0, c.w, c.h))
		draw.Draw(cut, cut.Bounds(), full, image.Pt(c.x, c.y), draw.Src)
		f, _ := os.Create(filepath.Join(orig, c.name+".png"))
		png.Encode(f, cut)
		f.Close()
	}
	oc, _, _ := loadCustomIcons(orig)
	_, oCells, oNotes := mergeIcons(full, cells, oc)
	if len(oNotes) != 0 || len(oCells) != len(cells) {
		t.Fatalf("originals reported as changes: %v", oNotes)
	}

	// many icons grow the sheet
	many := map[string]*image.NRGBA{}
	for i := 0; i < 20; i++ {
		many[fmt.Sprintf("extra%02d", i)] = custom["dragon"]
	}
	big, _, _ := mergeIcons(full, cells, many)
	if big.Bounds().Dy() != 6*128 {
		t.Fatalf("grown sheet %v", big.Bounds())
	}
}
