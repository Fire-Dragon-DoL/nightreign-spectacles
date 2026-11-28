//go:build !windows

package main

import "errors"

// The game ships Oodle as a Windows DLL only. On other systems the builder
// can still work on DFLT files (used by the tests), or be run with Wine.
func loadOodle(gameDir string) (compressor, error) {
	return nil, errors.New("Oodle (oo2core_9_win64.dll) can only be loaded on Windows")
}
