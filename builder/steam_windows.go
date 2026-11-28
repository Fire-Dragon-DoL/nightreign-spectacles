//go:build windows

package main

import (
	"syscall"
	"unsafe"
)

// steamRootFromRegistry reads HKCU\Software\Valve\Steam\SteamPath.
func steamRootFromRegistry() []string {
	var key syscall.Handle
	path, _ := syscall.UTF16PtrFromString(`Software\Valve\Steam`)
	if syscall.RegOpenKeyEx(syscall.HKEY_CURRENT_USER, path, 0, syscall.KEY_READ, &key) != nil {
		return nil
	}
	defer syscall.RegCloseKey(key)
	name, _ := syscall.UTF16PtrFromString("SteamPath")
	var buf [1024]uint16
	n := uint32(len(buf) * 2)
	var typ uint32
	if syscall.RegQueryValueEx(key, name, nil, &typ, (*byte)(unsafe.Pointer(&buf[0])), &n) != nil {
		return nil
	}
	return []string{syscall.UTF16ToString(buf[:])}
}
