package main

// BND4: FromSoftware's file container ("binder"). The menu sprite layouts
// (01_common_h.sblytbnd) are a BND4 of small XML .layout files.
//
// Only little-endian binders whose members are stored uncompressed are
// supported, which is what the menu layout binders are; anything else is
// refused rather than written back wrong.

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"math/bits"
	"strings"
	"unicode/utf16"
)

type bndFile struct {
	flags byte // normalised (bit order fixed)
	id    int32
	name  string
	data  []byte
}

type bnd4 struct {
	unk04, unk05 bool
	bitBigEndian bool
	version      [8]byte
	unicode      bool
	formatRaw    byte
	format       byte
	extended     byte
	files        []bndFile
}

func normalisedFormat(raw byte, bitBE bool) byte {
	if bitBE || (raw&1 != 0 && raw&128 == 0) {
		return raw
	}
	return bits.Reverse8(raw)
}

func (b *bnd4) recordSize() int {
	f := b.format
	n := 16
	if f&16 != 0 {
		n += 8
	} else {
		n += 4
	}
	if f&32 != 0 {
		n += 8
	}
	if f&2 != 0 {
		n += 4
	}
	if f&12 != 0 {
		n += 4
	}
	if f == 4 {
		n += 8
	}
	return n
}

func readCString16(d []byte, at int) (string, error) {
	var u []uint16
	for p := at; p+1 < len(d); p += 2 {
		c := binary.LittleEndian.Uint16(d[p:])
		if c == 0 {
			return string(utf16.Decode(u)), nil
		}
		u = append(u, c)
	}
	return "", errors.New("unterminated name")
}

func readCString8(d []byte, at int) (string, error) {
	i := bytes.IndexByte(d[at:], 0)
	if i < 0 {
		return "", errors.New("unterminated name")
	}
	return string(d[at : at+i]), nil
}

func readBND4(d []byte) (*bnd4, error) {
	if len(d) < 64 || string(d[0:4]) != "BND4" {
		return nil, errors.New("not a BND4 binder")
	}
	le := binary.LittleEndian
	b := &bnd4{unk04: d[4] != 0, unk05: d[5] != 0}
	if d[9] != 0 {
		return nil, errors.New("big-endian binders are not supported")
	}
	b.bitBigEndian = d[10] == 0
	n := int(le.Uint32(d[12:]))
	if le.Uint64(d[16:]) != 64 {
		return nil, errors.New("unexpected BND4 header size")
	}
	copy(b.version[:], d[24:32])
	record := int(le.Uint64(d[32:]))
	b.unicode = d[48] != 0
	b.formatRaw = d[49]
	b.format = normalisedFormat(b.formatRaw, b.bitBigEndian)
	b.extended = d[50]
	if b.format&0xC1 != 0 {
		return nil, fmt.Errorf("unsupported BND4 format flags %#x", b.format)
	}
	if record != b.recordSize() {
		return nil, fmt.Errorf("BND4 record size %d, expected %d", record, b.recordSize())
	}
	if 64+n*record > len(d) {
		return nil, errors.New("BND4 file table out of range")
	}
	f := b.format
	for i := 0; i < n; i++ {
		p := 64 + i*record
		var fl byte = d[p]
		if !b.bitBigEndian {
			fl = bits.Reverse8(fl)
		}
		size := int(le.Uint64(d[p+8:]))
		q := p + 16
		if f&32 != 0 {
			q += 8 // decoded size
		}
		var off int
		if f&16 != 0 {
			off = int(le.Uint64(d[q:]))
			q += 8
		} else {
			off = int(le.Uint32(d[q:]))
			q += 4
		}
		bf := bndFile{flags: fl, id: -1}
		if f&2 != 0 {
			bf.id = int32(le.Uint32(d[q:]))
			q += 4
		}
		if f&12 != 0 {
			no := int(le.Uint32(d[q:]))
			q += 4
			if no >= len(d) {
				return nil, errors.New("BND4 name out of range")
			}
			var err error
			if b.unicode {
				bf.name, err = readCString16(d, no)
			} else {
				bf.name, err = readCString8(d, no)
			}
			if err != nil {
				return nil, err
			}
		}
		if f == 4 {
			bf.id = int32(le.Uint32(d[q:]))
		}
		if fl&1 != 0 {
			return nil, fmt.Errorf("binder member %q is compressed, which is not supported", bf.name)
		}
		if off < 0 || off+size > len(d) {
			return nil, fmt.Errorf("binder member %q out of range", bf.name)
		}
		bf.data = append([]byte(nil), d[off:off+size]...)
		b.files = append(b.files, bf)
	}
	return b, nil
}

// bndNameHash is the hash used by BND4's optional name lookup table.
func bndNameHash(name string) uint32 {
	var h uint32
	feed := func(u uint16) {
		if u >= 'A' && u <= 'Z' {
			u += 32
		}
		h = h*37 + uint32(u)
	}
	if !strings.HasPrefix(name, "/") && !strings.HasPrefix(name, "\\") {
		feed('/')
	}
	for _, u := range utf16.Encode([]rune(name)) {
		if u == '\\' {
			u = '/'
		}
		feed(u)
	}
	return h
}

func isPrime(n int) bool {
	if n < 2 {
		return false
	}
	for d := 2; d*d <= n; d++ {
		if n%d == 0 {
			return false
		}
	}
	return true
}

func alignUp(n, a int) int { return (n + a - 1) / a * a }

func (b *bnd4) write() ([]byte, error) {
	le := binary.LittleEndian
	f := b.format
	if normalisedFormat(b.formatRaw, b.bitBigEndian) != f {
		return nil, errors.New("inconsistent BND4 format byte")
	}
	ids := f&2 != 0
	names := f&12 != 0
	long := f&16 != 0
	compressed := f&32 != 0
	record := b.recordSize()
	n := len(b.files)

	tableEnd := 64 + n*record
	var nameBlob bytes.Buffer
	nameOffsets := make([]int, n)
	if names {
		for i, file := range b.files {
			nameOffsets[i] = tableEnd + nameBlob.Len()
			if b.unicode {
				for _, u := range utf16.Encode([]rune(file.name)) {
					_ = binary.Write(&nameBlob, le, u)
				}
				nameBlob.Write([]byte{0, 0})
			} else {
				nameBlob.WriteString(file.name)
				nameBlob.WriteByte(0)
			}
		}
	}
	namesEnd := tableEnd + nameBlob.Len()

	var hashBytes []byte
	hashPtr := 0
	if b.extended == 4 {
		if !names {
			return nil, errors.New("name hash table needs names")
		}
		hashPtr = alignUp(namesEnd, 8)
		groups := n / 7
		for !isPrime(groups) {
			groups++
		}
		type he struct {
			hash  uint32
			index uint32
		}
		es := make([]he, n)
		for i, file := range b.files {
			es[i] = he{bndNameHash(file.name), uint32(i)}
		}
		// sort by (group, hash, index)
		for i := 1; i < len(es); i++ {
			for j := i; j > 0; j-- {
				a, c := es[j-1], es[j]
				ka := [3]uint32{a.hash % uint32(groups), a.hash, a.index}
				kc := [3]uint32{c.hash % uint32(groups), c.hash, c.index}
				if ka[0] > kc[0] || (ka[0] == kc[0] && (ka[1] > kc[1] || (ka[1] == kc[1] && ka[2] > kc[2]))) {
					es[j-1], es[j] = es[j], es[j-1]
				} else {
					break
				}
			}
		}
		counts := make([]uint32, groups)
		for _, e := range es {
			counts[e.hash%uint32(groups)]++
		}
		var hb bytes.Buffer
		entriesAt := hashPtr + 16 + groups*8
		_ = binary.Write(&hb, le, uint64(entriesAt))
		_ = binary.Write(&hb, le, uint32(groups))
		hb.Write([]byte{0x10, 0x08, 0x08, 0x00})
		var first uint32
		for _, c := range counts {
			_ = binary.Write(&hb, le, c)
			_ = binary.Write(&hb, le, first)
			first += c
		}
		for _, e := range es {
			_ = binary.Write(&hb, le, e.hash)
			_ = binary.Write(&hb, le, e.index)
		}
		hashBytes = hb.Bytes()
	}
	headerEnd := namesEnd
	if hashPtr != 0 {
		headerEnd = hashPtr + len(hashBytes)
	}

	cursor := headerEnd
	offsets := make([]int, n)
	for i, file := range b.files {
		if len(file.data) > 0 {
			cursor = alignUp(cursor, 16)
		}
		offsets[i] = cursor
		cursor += len(file.data)
	}

	var w bytes.Buffer
	w.WriteString("BND4")
	w.WriteByte(boolByte(b.unk04))
	w.WriteByte(boolByte(b.unk05))
	w.Write([]byte{0, 0, 0})
	w.WriteByte(0) // little endian
	w.WriteByte(boolByte(!b.bitBigEndian))
	w.WriteByte(0)
	_ = binary.Write(&w, le, uint32(n))
	_ = binary.Write(&w, le, uint64(64))
	w.Write(b.version[:])
	_ = binary.Write(&w, le, uint64(record))
	_ = binary.Write(&w, le, uint64(headerEnd))
	w.WriteByte(boolByte(b.unicode))
	w.WriteByte(b.formatRaw)
	w.WriteByte(b.extended)
	w.Write([]byte{0, 0, 0, 0, 0})
	_ = binary.Write(&w, le, uint64(hashPtr))
	for i, file := range b.files {
		fl := file.flags
		if !b.bitBigEndian {
			fl = bits.Reverse8(fl)
		}
		w.WriteByte(fl)
		w.Write([]byte{0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF})
		_ = binary.Write(&w, le, uint64(len(file.data)))
		if compressed {
			_ = binary.Write(&w, le, uint64(len(file.data)))
		}
		if long {
			_ = binary.Write(&w, le, uint64(offsets[i]))
		} else {
			_ = binary.Write(&w, le, uint32(offsets[i]))
		}
		if ids {
			_ = binary.Write(&w, le, file.id)
		}
		if names {
			_ = binary.Write(&w, le, uint32(nameOffsets[i]))
		}
		if f == 4 {
			_ = binary.Write(&w, le, file.id)
			_ = binary.Write(&w, le, uint32(0))
		}
	}
	w.Write(nameBlob.Bytes())
	if hashPtr != 0 {
		for w.Len() < hashPtr {
			w.WriteByte(0)
		}
		w.Write(hashBytes)
	}
	for i, file := range b.files {
		for w.Len() < offsets[i] {
			w.WriteByte(0)
		}
		w.Write(file.data)
	}
	return w.Bytes(), nil
}

func boolByte(v bool) byte {
	if v {
		return 1
	}
	return 0
}
