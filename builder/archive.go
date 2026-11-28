package main

// Reading files out of the game's own archives (DataN.bhd + DataN.bdt).
//
// A .bhd is an index, encrypted with RSA (we know the public keys). Once
// decrypted it is a "BHD5" table: buckets of 40-byte records, keyed by a hash
// of the file's path. Each record says where the file sits in the matching
// .bdt and, for some files, which byte ranges are AES-128-ECB encrypted.
// Same layout as Elden Ring.

import (
	"crypto/aes"
	"encoding/asn1"
	"encoding/binary"
	"encoding/pem"
	"errors"
	"fmt"
	"math/big"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"unicode/utf16"
)

type bhdEntry struct {
	hash      uint64
	padded    uint32
	logical   uint32
	offset    uint64
	aesKey    []byte
	aesRanges [][2]int64
}

type archive struct {
	name    string
	bdtPath string
	entries map[uint64]bhdEntry
}

// pathHash64 is how Elden Ring / Nightreign key their archive files:
// lowercase path, forward slashes, leading slash, base 133 over UTF-16 units.
func pathHash64(path string) uint64 {
	p := strings.ToLower(strings.ReplaceAll(path, "\\", "/"))
	if !strings.HasPrefix(p, "/") {
		p = "/" + p
	}
	var h uint64
	for _, u := range utf16.Encode([]rune(p)) {
		h = h*133 + uint64(u)
	}
	return h
}

// rsaUnwrap undoes the archive index encryption: every 256-byte block is
// raised to the public exponent, giving 255 bytes of plain text.
func rsaUnwrap(data []byte, pemText string) ([]byte, error) {
	block, _ := pem.Decode([]byte(pemText))
	if block == nil {
		return nil, errors.New("bad PEM key")
	}
	// PKCS#1 RSAPublicKey. Parsed by hand: some of the game's keys use an
	// exponent larger than Go's crypto/x509 accepts.
	var pub struct{ N, E *big.Int }
	if rest, err := asn1.Unmarshal(block.Bytes, &pub); err != nil || len(rest) != 0 {
		return nil, fmt.Errorf("bad RSA key: %v", err)
	}
	if pub.N == nil || pub.E == nil || pub.N.Sign() <= 0 || pub.E.Sign() <= 0 {
		return nil, errors.New("bad RSA key")
	}
	if len(data)%256 != 0 || len(data) == 0 {
		return nil, fmt.Errorf("index size %d is not a multiple of 256", len(data))
	}
	n := pub.N
	e := pub.E
	out := make([]byte, 0, len(data)/256*255)
	c := new(big.Int)
	m := new(big.Int)
	for i := 0; i < len(data); i += 256 {
		c.SetBytes(data[i : i+256])
		if c.Cmp(n) >= 0 {
			return nil, fmt.Errorf("index block %d is not encrypted with this key", i/256)
		}
		m.Exp(c, e, n)
		b := m.Bytes()
		if len(b) > 255 {
			return nil, fmt.Errorf("index block %d decrypts to %d bytes", i/256, len(b))
		}
		var slot [255]byte
		copy(slot[255-len(b):], b)
		out = append(out, slot[:]...)
	}
	return out, nil
}

func parseBHD5(d []byte) (map[uint64]bhdEntry, error) {
	if len(d) < 28 || string(d[0:4]) != "BHD5" {
		return nil, errors.New("not a BHD5 index (wrong key?)")
	}
	if d[4] != 0xFF {
		return nil, errors.New("big-endian BHD5 is not supported")
	}
	le := binary.LittleEndian
	if le.Uint32(d[8:]) != 1 {
		return nil, errors.New("unknown BHD5 version")
	}
	end := int(le.Uint32(d[12:]))
	if end > len(d) || end < 28 {
		return nil, errors.New("BHD5 size field out of range")
	}
	d = d[:end]
	count := int(le.Uint32(d[16:]))
	table := int(le.Uint32(d[20:]))
	if table+count*8 > len(d) {
		return nil, errors.New("BHD5 bucket table out of range")
	}
	u64 := func(at int) (uint64, error) {
		if at < 0 || at+8 > len(d) {
			return 0, errors.New("BHD5 read out of range")
		}
		return le.Uint64(d[at:]), nil
	}
	entries := make(map[uint64]bhdEntry)
	for b := 0; b < count; b++ {
		slot := table + b*8
		n := int(le.Uint32(d[slot:]))
		ptr := int(le.Uint32(d[slot+4:]))
		if ptr+n*40 > len(d) {
			return nil, errors.New("BHD5 bucket out of range")
		}
		for i := 0; i < n; i++ {
			p := ptr + i*40
			e := bhdEntry{
				hash:    le.Uint64(d[p:]),
				padded:  le.Uint32(d[p+8:]),
				logical: le.Uint32(d[p+12:]),
				offset:  le.Uint64(d[p+16:]),
			}
			aesAt, err := u64(p + 32)
			if err != nil {
				return nil, err
			}
			if aesAt != 0 {
				a := int(aesAt)
				if a+20 > len(d) {
					return nil, errors.New("BHD5 AES table out of range")
				}
				e.aesKey = append([]byte(nil), d[a:a+16]...)
				rc := int(le.Uint32(d[a+16:]))
				if a+20+rc*16 > len(d) {
					return nil, errors.New("BHD5 AES ranges out of range")
				}
				for r := 0; r < rc; r++ {
					q := a + 20 + r*16
					e.aesRanges = append(e.aesRanges, [2]int64{int64(le.Uint64(d[q:])), int64(le.Uint64(d[q+8:]))})
				}
			}
			entries[e.hash] = e
		}
	}
	return entries, nil
}

func decryptEntry(e bhdEntry, data []byte) error {
	if e.aesKey == nil {
		return nil
	}
	c, err := aes.NewCipher(e.aesKey)
	if err != nil {
		return err
	}
	for _, r := range e.aesRanges {
		if r[0] == -1 && r[1] == -1 {
			continue
		}
		if r[0] < 0 || r[1] < r[0] || r[1] > int64(len(data)) || r[0]%16 != 0 || r[1]%16 != 0 {
			return errors.New("bad AES range")
		}
		for o := r[0]; o < r[1]; o += 16 {
			c.Decrypt(data[o:o+16], data[o:o+16])
		}
	}
	return nil
}

func openArchive(bhdPath, keyName string) (*archive, error) {
	key, ok := nightreignKeys[keyName]
	if !ok {
		return nil, fmt.Errorf("no key for archive %q", keyName)
	}
	raw, err := os.ReadFile(bhdPath)
	if err != nil {
		return nil, err
	}
	plain, err := rsaUnwrap(raw, key)
	if err != nil {
		return nil, fmt.Errorf("%s: %w", filepath.Base(bhdPath), err)
	}
	entries, err := parseBHD5(plain)
	if err != nil {
		return nil, fmt.Errorf("%s: %w", filepath.Base(bhdPath), err)
	}
	return &archive{
		name:    keyName,
		bdtPath: strings.TrimSuffix(bhdPath, filepath.Ext(bhdPath)) + ".bdt",
		entries: entries,
	}, nil
}

func (a *archive) read(path string) ([]byte, bool, error) {
	e, ok := a.entries[pathHash64(path)]
	if !ok {
		return nil, false, nil
	}
	f, err := os.Open(a.bdtPath)
	if err != nil {
		return nil, true, err
	}
	defer f.Close()
	buf := make([]byte, e.padded)
	if _, err := f.ReadAt(buf, int64(e.offset)); err != nil {
		return nil, true, fmt.Errorf("reading %s from %s: %w", path, filepath.Base(a.bdtPath), err)
	}
	if err := decryptEntry(e, buf); err != nil {
		return nil, true, err
	}
	if e.logical > 0 && e.logical <= e.padded {
		buf = buf[:e.logical]
	}
	return buf, true, nil
}

// openGameArchives opens every archive of the game folder we have a key for.
func openGameArchives(gameDir string, logf func(string, ...any)) ([]*archive, error) {
	var out []*archive
	names := make([]string, 0, len(nightreignKeys))
	for k := range nightreignKeys {
		names = append(names, k)
	}
	sort.Strings(names)
	for _, k := range names {
		rel := strings.ReplaceAll(k, "\\", string(filepath.Separator)) + ".bhd"
		p := filepath.Join(gameDir, rel)
		if _, err := os.Stat(p); err != nil {
			continue
		}
		a, err := openArchive(p, k)
		if err != nil {
			logf("  ! %s: %v", rel, err)
			continue
		}
		logf("  opened %s (%d files)", rel, len(a.entries))
		out = append(out, a)
	}
	if len(out) == 0 {
		return nil, fmt.Errorf("no game archives (Data0.bhd ...) could be opened in %s", gameDir)
	}
	return out, nil
}

func readFromArchives(archives []*archive, path string) ([]byte, error) {
	for _, a := range archives {
		data, found, err := a.read(path)
		if found {
			return data, err
		}
	}
	return nil, os.ErrNotExist
}
