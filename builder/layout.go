package main

// Shoebox sprite layouts: the XML files inside a .sblytbnd that cut named
// sprites out of a texture sheet. The menu's image-in-text support looks
// sprites up by these names.
//
//   <TextureAtlas imagePath="...\SB_Something.png" width="1024" height="1024">
//     <SubTexture name="Something_00.png" x="0" y="0" width="64" height="64" .../>
//   </TextureAtlas>
//
// The new sheet copies the conventions of an existing layout in the same
// binder (path style, extensions, extra attributes, half-resolution cells in
// the low-res _l binders) so it looks like one of the game's own.

import (
	"fmt"
	"path"
	"regexp"
	"strconv"
	"strings"
)

type iconCell struct {
	name       string
	x, y, w, h int
}

type layoutStyle struct {
	dir          string // folder part of imagePath, with trailing separator
	imageExt     string // e.g. ".png"
	subExt       string // extension on SubTexture names ("" if none)
	sizeAttrs    bool   // TextureAtlas has width/height
	half         bool   // cells are stored at half resolution
	hasHalf      bool   // cells carry a half attribute
	hasOriginal  bool   // cells carry originalWidth/originalHeight
	newline      string
	indent       string
	bom          bool
	binderDir    string // folder part of the binder member names
	sampleSprite string
}

var (
	reAtlas = regexp.MustCompile(`<TextureAtlas\b[^>]*>`)
	reSub   = regexp.MustCompile(`<SubTexture\b[^>]*/?>`)
	reAttr  = regexp.MustCompile(`([A-Za-z_]+)\s*=\s*"([^"]*)"`)
)

func attrs(tag string) map[string]string {
	m := map[string]string{}
	for _, a := range reAttr.FindAllStringSubmatch(tag, -1) {
		m[a[1]] = a[2]
	}
	return m
}

// learnStyle looks at the existing layouts of a binder.
func learnStyle(b *bnd4) (layoutStyle, error) {
	st := layoutStyle{newline: "\n", indent: "\t", subExt: ".png", imageExt: ".png"}
	found := false
	halfVotes, fullVotes := 0, 0
	for _, f := range b.files {
		if !strings.HasSuffix(strings.ToLower(f.name), ".layout") {
			continue
		}
		text := string(f.data)
		if strings.HasPrefix(text, "\xEF\xBB\xBF") {
			st.bom = true
			text = text[3:]
		}
		atlas := reAtlas.FindString(text)
		if atlas == "" {
			continue
		}
		subs := reSub.FindAllString(text, -1)
		if !found {
			found = true
			a := attrs(atlas)
			ip := a["imagePath"]
			cut := strings.LastIndexAny(ip, `\/`)
			st.dir = ip[:cut+1]
			st.imageExt = path.Ext(ip)
			_, st.sizeAttrs = a["width"]
			if strings.Contains(text, "\r\n") {
				st.newline = "\r\n"
			}
			if i := strings.Index(text, "<SubTexture"); i > 0 {
				j := strings.LastIndexAny(text[:i], "\n")
				st.indent = text[j+1 : i]
			}
			if len(subs) > 0 {
				s := attrs(subs[0])
				st.sampleSprite = s["name"]
				st.subExt = path.Ext(s["name"])
				_, st.hasHalf = s["half"]
				_, st.hasOriginal = s["originalWidth"]
			}
			name := f.name
			cut = strings.LastIndexAny(name, `\/`)
			st.binderDir = name[:cut+1]
		}
		for _, s := range subs {
			if attrs(s)["half"] == "1" {
				halfVotes++
			} else {
				fullVotes++
			}
		}
	}
	if !found {
		return st, fmt.Errorf("no sprite layouts found in the binder")
	}
	st.half = halfVotes > fullVotes
	return st, nil
}

func spriteName(st layoutStyle, icon string) string {
	return "SB_Spectacles_" + icon + st.subExt
}

// makeLayout writes our layout file. cells are in full-resolution pixels;
// sheetW/H is the size of the texture actually stored.
func makeLayout(st layoutStyle, sheetName string, sheetW, sheetH int, cells []iconCell) []byte {
	var b strings.Builder
	if st.bom {
		b.WriteString("\xEF\xBB\xBF")
	}
	b.WriteString(`<TextureAtlas imagePath="` + st.dir + sheetName + st.imageExt + `"`)
	if st.sizeAttrs {
		b.WriteString(` width="` + strconv.Itoa(sheetW) + `" height="` + strconv.Itoa(sheetH) + `"`)
	}
	b.WriteString(">" + st.newline)
	for _, c := range cells {
		x, y, w, h := c.x, c.y, c.w, c.h
		if st.half {
			x, y, w, h = x/2, y/2, w/2, h/2
		}
		b.WriteString(st.indent + `<SubTexture name="` + spriteName(st, c.name) + `"`)
		b.WriteString(fmt.Sprintf(` x="%d" y="%d" width="%d" height="%d"`, x, y, w, h))
		if st.hasHalf {
			if st.half {
				b.WriteString(` half="1"`)
			} else {
				b.WriteString(` half="0"`)
			}
		}
		if st.hasOriginal || st.half {
			b.WriteString(fmt.Sprintf(` originalWidth="%d" originalHeight="%d"`, c.w, c.h))
		}
		b.WriteString("/>" + st.newline)
	}
	b.WriteString("</TextureAtlas>" + st.newline)
	return []byte(b.String())
}

// addLayout adds (or replaces) our layout file in the binder.
func addLayout(b *bnd4, st layoutStyle, sheetName string, data []byte) {
	name := st.binderDir + sheetName + ".layout"
	var flags byte
	maxID := int32(-1)
	for i, f := range b.files {
		if strings.EqualFold(f.name, name) {
			b.files[i].data = data
			return
		}
		if strings.HasSuffix(strings.ToLower(f.name), ".layout") && flags == 0 {
			flags = f.flags
		}
		if f.id > maxID {
			maxID = f.id
		}
	}
	if flags == 0 && len(b.files) > 0 {
		flags = b.files[0].flags
	}
	b.files = append(b.files, bndFile{flags: flags, id: maxID + 1, name: name, data: data})
}
