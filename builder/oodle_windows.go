//go:build windows

package main

import (
	"errors"
	"fmt"
	"path/filepath"
	"syscall"
	"unsafe"
)

// oodle wraps the game's own oo2core_9_win64.dll (Oodle 2.9).
type oodle struct {
	dll        *syscall.DLL
	decompress *syscall.Proc
	compress   *syscall.Proc
	sizeNeeded *syscall.Proc
	decodeSize *syscall.Proc
	defaults   *syscall.Proc
}

func loadOodle(gameDir string) (compressor, error) {
	path := filepath.Join(gameDir, "oo2core_9_win64.dll")
	dll, err := syscall.LoadDLL(path)
	if err != nil {
		return nil, fmt.Errorf("loading %s: %w", path, err)
	}
	o := &oodle{dll: dll}
	for name, dst := range map[string]**syscall.Proc{
		"OodleLZ_Decompress":                    &o.decompress,
		"OodleLZ_Compress":                      &o.compress,
		"OodleLZ_GetCompressedBufferSizeNeeded": &o.sizeNeeded,
		"OodleLZ_GetDecodeBufferSize":           &o.decodeSize,
		"OodleLZ_CompressOptions_GetDefault":    &o.defaults,
	} {
		p, err := dll.FindProc(name)
		if err != nil {
			return nil, fmt.Errorf("%s has no %s", filepath.Base(path), name)
		}
		*dst = p
	}
	return o, nil
}

const (
	oodleKraken = 8
)

func (o *oodle) Decompress(src []byte, rawLen int) ([]byte, error) {
	if len(src) == 0 {
		return nil, errors.New("empty Oodle payload")
	}
	bufLen, _, _ := o.decodeSize.Call(uintptr(oodleKraken), uintptr(rawLen), 1)
	if int(bufLen) < rawLen {
		bufLen = uintptr(rawLen + 64)
	}
	out := make([]byte, int(bufLen))
	n, _, _ := o.decompress.Call(
		uintptr(unsafe.Pointer(&src[0])), uintptr(len(src)),
		uintptr(unsafe.Pointer(&out[0])), uintptr(rawLen),
		1, // fuzz safe
		0, // no CRC check
		0, // verbosity
		0, 0, 0, 0, 0, 0,
		3, // unthreaded
	)
	if int(n) != rawLen {
		return nil, fmt.Errorf("Oodle decompressed %d of %d bytes", int(n), rawLen)
	}
	return out[:rawLen], nil
}

func (o *oodle) Compress(src []byte, level int) ([]byte, error) {
	if len(src) == 0 {
		return nil, errors.New("nothing to compress")
	}
	// Default options, with seek chunk resets on like the game's own files
	// (other tools found the game crashes without them).
	def, _, _ := o.defaults.Call(uintptr(oodleKraken), uintptr(level))
	if def == 0 {
		return nil, errors.New("OodleLZ_CompressOptions_GetDefault failed")
	}
	var opts [96]byte
	copy(opts[:], unsafe.Slice((*byte)(unsafe.Pointer(def)), len(opts)))
	*(*int32)(unsafe.Pointer(&opts[8])) = 1        // seekChunkReset
	*(*int32)(unsafe.Pointer(&opts[12])) = 0x40000 // seekChunkLen

	need, _, _ := o.sizeNeeded.Call(uintptr(oodleKraken), uintptr(len(src)))
	if int(need) < len(src) {
		need = uintptr(len(src) + 65536)
	}
	out := make([]byte, int(need))
	n, _, _ := o.compress.Call(
		uintptr(oodleKraken),
		uintptr(unsafe.Pointer(&src[0])), uintptr(len(src)),
		uintptr(unsafe.Pointer(&out[0])),
		uintptr(level),
		uintptr(unsafe.Pointer(&opts[0])),
		0, 0, 0, 0,
	)
	if int(n) <= 0 || int(n) > len(out) {
		return nil, fmt.Errorf("Oodle compression returned %d", int(n))
	}
	return out[:int(n)], nil
}
