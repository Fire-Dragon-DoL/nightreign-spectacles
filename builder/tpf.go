package main

// TPF: FromSoftware's texture container (PC flavour: whole DDS files inside).
//
// To add one texture without disturbing the others, the existing texture
// headers are kept field for field, their data region is copied byte for byte
// (just shifted, by a multiple of 16), and the new texture goes at the end.

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"unicode/utf16"
)

type tpfTexture struct {
	offset, size uint32
	format       byte
	texType      byte
	mipmaps      byte
	flags1       byte
	nameOffset   uint32
	floatStruct  []byte // raw, including its 8-byte header; nil if none
	name         string
}

type tpf struct {
	raw      []byte
	dataSize uint32
	platform byte
	flag2    byte
	encoding byte
	textures []tpfTexture
	namesEnd int
}

func readTPF(d []byte) (*tpf, error) {
	if len(d) < 16 || string(d[0:4]) != "TPF\x00" {
		return nil, errors.New("not a TPF")
	}
	le := binary.LittleEndian
	t := &tpf{raw: d}
	t.dataSize = le.Uint32(d[4:])
	n := int(le.Uint32(d[8:]))
	t.platform = d[12]
	t.flag2 = d[13]
	t.encoding = d[14]
	if t.platform != 0 {
		return nil, fmt.Errorf("TPF platform %d is not PC", t.platform)
	}
	p := 16
	for i := 0; i < n; i++ {
		if p+20 > len(d) {
			return nil, errors.New("TPF header truncated")
		}
		var tx tpfTexture
		tx.offset = le.Uint32(d[p:])
		tx.size = le.Uint32(d[p+4:])
		tx.format = d[p+8]
		tx.texType = d[p+9]
		tx.mipmaps = d[p+10]
		tx.flags1 = d[p+11]
		tx.nameOffset = le.Uint32(d[p+12:])
		hasFloat := le.Uint32(d[p+16:])
		p += 20
		if hasFloat == 1 {
			if p+8 > len(d) {
				return nil, errors.New("TPF float struct truncated")
			}
			l := int(le.Uint32(d[p+4:]))
			if l < 0 || l%4 != 0 || p+8+l > len(d) {
				return nil, errors.New("bad TPF float struct")
			}
			tx.floatStruct = append([]byte(nil), d[p:p+8+l]...)
			p += 8 + l
		} else if hasFloat != 0 {
			return nil, errors.New("unexpected TPF texture flag")
		}
		if int(tx.offset)+int(tx.size) > len(d) || int(tx.nameOffset) >= len(d) {
			return nil, errors.New("TPF texture out of range")
		}
		var err error
		var end int
		if t.encoding == 1 {
			tx.name, err = readCString16(d, int(tx.nameOffset))
			end = int(tx.nameOffset) + (len(utf16.Encode([]rune(tx.name)))+1)*2
		} else {
			tx.name, err = readCString8(d, int(tx.nameOffset))
			end = int(tx.nameOffset) + len(tx.name) + 1
		}
		if err != nil {
			return nil, err
		}
		if end > t.namesEnd {
			t.namesEnd = end
		}
		t.textures = append(t.textures, tx)
	}
	if t.namesEnd == 0 {
		t.namesEnd = p
	}
	return t, nil
}

func (t *tpf) has(name string) bool {
	for _, tx := range t.textures {
		if tx.name == name {
			return true
		}
	}
	return false
}

// withTexture returns the TPF bytes with one more texture appended.
func (t *tpf) withTexture(name string, format, flags1 byte, dds []byte) ([]byte, error) {
	if t.encoding != 1 && t.encoding != 0 && t.encoding != 2 {
		return nil, errors.New("unknown TPF name encoding")
	}
	le := binary.LittleEndian
	d := t.raw
	oldNamesEnd := t.namesEnd
	// existing data region, kept as is
	firstData := len(d)
	lastEnd := 0
	var sumSizes uint32
	for _, tx := range t.textures {
		if tx.size > 0 && int(tx.offset) < firstData {
			firstData = int(tx.offset)
		}
		if e := int(tx.offset + tx.size); e > lastEnd {
			lastEnd = e
		}
		sumSizes += tx.size
	}
	if firstData < oldNamesEnd {
		return nil, errors.New("TPF texture data overlaps its names")
	}
	// which rule the header's data size field follows
	rule := "fileEnd-firstStart"
	switch t.dataSize {
	case uint32(lastEnd - firstData):
		rule = "lastEnd-firstStart"
	case uint32(len(d) - firstData):
		rule = "fileEnd-firstStart"
	case uint32(len(d) - oldNamesEnd):
		rule = "fileEnd-namesEnd"
	case sumSizes:
		rule = "sumOfSizes"
	}

	all := append(append([]tpfTexture(nil), t.textures...), tpfTexture{
		format: format, texType: 0, mipmaps: 1, flags1: flags1, name: name,
	})

	// headers
	var hdr bytes.Buffer
	hdr.WriteString("TPF\x00")
	_ = binary.Write(&hdr, le, uint32(0)) // data size, filled later
	_ = binary.Write(&hdr, le, uint32(len(all)))
	hdr.Write([]byte{t.platform, t.flag2, t.encoding, 0})
	headerPos := make([]int, len(all))
	for i, tx := range all {
		headerPos[i] = hdr.Len()
		_ = binary.Write(&hdr, le, uint32(0)) // offset
		_ = binary.Write(&hdr, le, uint32(0)) // size
		hdr.Write([]byte{tx.format, tx.texType, tx.mipmaps, tx.flags1})
		_ = binary.Write(&hdr, le, uint32(0)) // name offset
		if tx.floatStruct != nil {
			_ = binary.Write(&hdr, le, uint32(1))
			hdr.Write(tx.floatStruct)
		} else {
			_ = binary.Write(&hdr, le, uint32(0))
		}
	}
	// names
	nameOff := make([]int, len(all))
	for i, tx := range all {
		nameOff[i] = hdr.Len()
		if t.encoding == 1 {
			for _, u := range utf16.Encode([]rune(tx.name)) {
				_ = binary.Write(&hdr, le, u)
			}
			hdr.Write([]byte{0, 0})
		} else {
			hdr.WriteString(tx.name)
			hdr.WriteByte(0)
		}
	}
	// keep the old data's alignment: shift it by a multiple of 16
	for (hdr.Len()-oldNamesEnd)%16 != 0 {
		hdr.WriteByte(0)
	}
	shift := hdr.Len() - oldNamesEnd
	newNamesEnd := oldNamesEnd + shift // == hdr.Len()
	out := append(hdr.Bytes(), d[oldNamesEnd:]...)
	for len(out)%16 != 0 {
		out = append(out, 0)
	}
	ourOffset := len(out)
	out = append(out, dds...)

	// fill in offsets, sizes and name offsets
	for i, tx := range all {
		h := headerPos[i]
		if i < len(t.textures) {
			le.PutUint32(out[h:], uint32(int(tx.offset)+shift))
			le.PutUint32(out[h+4:], tx.size)
		} else {
			le.PutUint32(out[h:], uint32(ourOffset))
			le.PutUint32(out[h+4:], uint32(len(dds)))
		}
		le.PutUint32(out[h+12:], uint32(nameOff[i]))
	}
	newFirst := firstData + shift
	if len(t.textures) == 0 {
		newFirst = ourOffset
	}
	var size uint32
	switch rule {
	case "lastEnd-firstStart", "fileEnd-firstStart":
		size = uint32(len(out) - newFirst)
	case "fileEnd-namesEnd":
		size = uint32(len(out) - newNamesEnd)
	case "sumOfSizes":
		size = sumSizes + uint32(len(dds))
	}
	le.PutUint32(out[4:], size)
	return out, nil
}

// ddsBGRA makes an uncompressed 32-bit DDS (B8G8R8A8, one mip level).
func ddsBGRA(width, height int, rgba []byte) []byte {
	le := binary.LittleEndian
	h := make([]byte, 128)
	copy(h, "DDS ")
	le.PutUint32(h[4:], 124)
	le.PutUint32(h[8:], 0x1|0x2|0x4|0x8|0x1000|0x20000) // caps|height|width|pitch|pixelformat|mipmapcount
	le.PutUint32(h[12:], uint32(height))
	le.PutUint32(h[16:], uint32(width))
	le.PutUint32(h[20:], uint32(width*4))
	le.PutUint32(h[28:], 1) // mip count
	// pixel format at 76
	le.PutUint32(h[76:], 32)
	le.PutUint32(h[80:], 0x41) // RGB | ALPHAPIXELS
	le.PutUint32(h[88:], 32)
	le.PutUint32(h[92:], 0x00FF0000)
	le.PutUint32(h[96:], 0x0000FF00)
	le.PutUint32(h[100:], 0x000000FF)
	le.PutUint32(h[104:], 0xFF000000)
	le.PutUint32(h[108:], 0x1000) // texture
	px := make([]byte, width*height*4)
	for i := 0; i < width*height; i++ {
		px[i*4+0] = rgba[i*4+2]
		px[i*4+1] = rgba[i*4+1]
		px[i*4+2] = rgba[i*4+0]
		px[i*4+3] = rgba[i*4+3]
	}
	return append(h, px...)
}
