package main

// DCX: FromSoftware's compression envelope. A 76-byte big-endian header
// followed by the compressed payload. The game's menu files use KRAK (Oodle
// Kraken); DFLT is plain zlib.

import (
	"bytes"
	"compress/zlib"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
)

type dcxInfo struct {
	tag     string // "KRAK", "DFLT", "ZSTD"
	version uint32
	dcpSize uint32
	level   byte
	flag    byte
}

const dcxHeaderSize = 76

// compressor is implemented with the game's Oodle library (Windows only).
type compressor interface {
	Decompress(src []byte, rawLen int) ([]byte, error)
	Compress(src []byte, level int) ([]byte, error)
}

func dcxParse(b []byte) (dcxInfo, []byte, int, error) {
	var info dcxInfo
	if len(b) < dcxHeaderSize || string(b[0:4]) != "DCX\x00" {
		return info, nil, 0, errors.New("not a DCX file")
	}
	be := binary.BigEndian
	info.version = be.Uint32(b[4:])
	info.dcpSize = be.Uint32(b[16:])
	if string(b[24:28]) != "DCS\x00" || string(b[36:40]) != "DCP\x00" || string(b[68:72]) != "DCA\x00" {
		return info, nil, 0, errors.New("unexpected DCX header")
	}
	decoded := int(be.Uint32(b[28:]))
	size := int(be.Uint32(b[32:]))
	info.tag = string(b[40:44])
	info.level = b[48]
	info.flag = b[56]
	if dcxHeaderSize+size > len(b) {
		return info, nil, 0, errors.New("DCX payload truncated")
	}
	return info, b[dcxHeaderSize : dcxHeaderSize+size], decoded, nil
}

func dcxDecompress(b []byte, oodle compressor) ([]byte, dcxInfo, error) {
	info, payload, decoded, err := dcxParse(b)
	if err != nil {
		return nil, info, err
	}
	var out []byte
	switch info.tag {
	case "DFLT":
		r, err := zlib.NewReader(bytes.NewReader(payload))
		if err != nil {
			return nil, info, err
		}
		out, err = io.ReadAll(r)
		if err != nil {
			return nil, info, err
		}
	case "KRAK":
		if oodle == nil {
			return nil, info, errors.New("this file is Oodle-compressed and the game's oo2core_9_win64.dll could not be loaded")
		}
		out, err = oodle.Decompress(payload, decoded)
		if err != nil {
			return nil, info, err
		}
	default:
		return nil, info, fmt.Errorf("unsupported DCX compression %q", info.tag)
	}
	if len(out) != decoded {
		return nil, info, fmt.Errorf("DCX decoded to %d bytes, header says %d", len(out), decoded)
	}
	return out, info, nil
}

func dcxFrame(info dcxInfo, decodedSize int, payload []byte) []byte {
	var w bytes.Buffer
	be := binary.BigEndian
	u32 := func(v uint32) { _ = binary.Write(&w, be, v) }
	w.WriteString("DCX\x00")
	u32(info.version)
	u32(0x18)
	u32(0x24)
	u32(info.dcpSize)
	if info.dcpSize == 0x24 {
		u32(0x2C)
	} else {
		u32(0x4C)
	}
	w.WriteString("DCS\x00")
	u32(uint32(decodedSize))
	u32(uint32(len(payload)))
	w.WriteString("DCP\x00")
	w.WriteString(info.tag)
	u32(0x20)
	w.WriteByte(info.level)
	w.Write([]byte{0, 0, 0})
	u32(0)
	w.WriteByte(info.flag)
	w.Write([]byte{0, 0, 0})
	u32(0)
	u32(0x10100)
	w.WriteString("DCA\x00")
	u32(8)
	w.Write(payload)
	return w.Bytes()
}

// dcxCompress re-packs data the same way the original file was packed.
func dcxCompress(raw []byte, info dcxInfo, oodle compressor) ([]byte, dcxInfo, error) {
	switch info.tag {
	case "KRAK":
		if oodle != nil {
			payload, err := oodle.Compress(raw, int(info.level))
			if err == nil {
				return dcxFrame(info, len(raw), payload), info, nil
			}
			return nil, info, fmt.Errorf("Oodle compression failed: %w", err)
		}
		return nil, info, errors.New("Oodle is needed to write this file")
	case "DFLT":
		var b bytes.Buffer
		zw, _ := zlib.NewWriterLevel(&b, zlib.BestCompression)
		zw.Write(raw)
		zw.Close()
		return dcxFrame(info, len(raw), b.Bytes()), info, nil
	}
	return nil, info, fmt.Errorf("unsupported DCX compression %q", info.tag)
}

// dflt is the zlib DCX variant the games also read (used by tests and as an
// explicit option).
var dflt = dcxInfo{tag: "DFLT", version: 0x11000, dcpSize: 0x44, level: 9}
