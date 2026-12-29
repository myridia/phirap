package main

import (
	"bytes"
	"encoding/binary"
	"errors"
	"image"
	"image/color"
	"image/draw"
	"image/jpeg"
	_ "image/png"
	"os"
)

const (
	photoMaxSide   = 2560
	photoMaxPixels = 100000000
	previewSide    = 96
	posterSide     = 640
	posterMinSide  = 240
	posterMaxBytes = 40 * 1024
)

func orientation(data []byte) int {
	if len(data) < 4 || data[0] != 0xFF || data[1] != 0xD8 {
		return 1
	}
	for at := 2; at+4 <= len(data) && data[at] == 0xFF; {
		size := int(binary.BigEndian.Uint16(data[at+2:]))
		if data[at+1] == 0xDA || size < 2 || at+2+size > len(data) {
			return 1
		}
		segment := data[at+4 : at+2+size]
		if data[at+1] == 0xE1 && bytes.HasPrefix(segment, []byte("Exif\x00\x00")) {
			return exifOrientation(segment[6:])
		}
		at += 2 + size
	}
	return 1
}

func exifOrientation(data []byte) int {
	if len(data) < 8 {
		return 1
	}
	var order binary.ByteOrder = binary.BigEndian
	if data[0] == 'I' {
		order = binary.LittleEndian
	}
	at := uint64(order.Uint32(data[4:]))
	if at+2 > uint64(len(data)) {
		return 1
	}
	count := uint64(order.Uint16(data[at:]))
	for i := uint64(0); i < count; i++ {
		entry := at + 2 + i*12
		if entry+12 > uint64(len(data)) {
			return 1
		}
		if order.Uint16(data[entry:]) == 0x0112 {
			value := int(order.Uint16(data[entry+8:]))
			if value >= 1 && value <= 8 {
				return value
			}
			return 1
		}
	}
	return 1
}

func turned(src *image.RGBA, how int) *image.RGBA {
	if how <= 1 {
		return src
	}
	w, h := src.Rect.Dx(), src.Rect.Dy()
	outW, outH := w, h
	if how >= 5 {
		outW, outH = h, w
	}
	out := image.NewRGBA(image.Rect(0, 0, outW, outH))
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			toX, toY := x, y
			switch how {
			case 2:
				toX = w - 1 - x
			case 3:
				toX, toY = w-1-x, h-1-y
			case 4:
				toY = h - 1 - y
			case 5:
				toX, toY = y, x
			case 6:
				toX, toY = h-1-y, x
			case 7:
				toX, toY = h-1-y, w-1-x
			case 8:
				toX, toY = y, w-1-x
			}
			copy(out.Pix[toY*out.Stride+toX*4:][:4], src.Pix[y*src.Stride+x*4:][:4])
		}
	}
	return out
}

func shrunk(src *image.RGBA, side int) *image.RGBA {
	w, h := src.Rect.Dx(), src.Rect.Dy()
	if w <= side && h <= side {
		return src
	}
	outW, outH := side, max(1, h*side/w)
	if h > w {
		outW, outH = max(1, w*side/h), side
	}
	out := image.NewRGBA(image.Rect(0, 0, outW, outH))
	for y := 0; y < outH; y++ {
		top, bottom := y*h/outH, max(y*h/outH+1, (y+1)*h/outH)
		for x := 0; x < outW; x++ {
			left, right := x*w/outW, max(x*w/outW+1, (x+1)*w/outW)
			var sum [4]int
			for fromY := top; fromY < bottom; fromY++ {
				for fromX := left; fromX < right; fromX++ {
					pixel := src.Pix[fromY*src.Stride+fromX*4:][:4]
					for i := range sum {
						sum[i] += int(pixel[i])
					}
				}
			}
			for i := range sum {
				out.Pix[y*out.Stride+x*4+i] = byte(sum[i] / ((bottom - top) * (right - left)))
			}
		}
	}
	return out
}

func preparePhoto(path string) (photo, preview []byte, width, height int, err error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return
	}
	config, _, err := image.DecodeConfig(bytes.NewReader(data))
	if err != nil {
		return
	}
	if config.Width < 1 || config.Height < 1 || config.Width > photoMaxPixels/config.Height {
		err = errors.New("photo too large")
		return
	}
	decoded, _, err := image.Decode(bytes.NewReader(data))
	if err != nil {
		return
	}
	bounds := decoded.Bounds()
	flat := image.NewRGBA(image.Rect(0, 0, bounds.Dx(), bounds.Dy()))
	draw.Draw(flat, flat.Rect, image.NewUniform(color.White), image.Point{}, draw.Src)
	draw.Draw(flat, flat.Rect, decoded, bounds.Min, draw.Over)
	flat = turned(shrunk(flat, photoMaxSide), orientation(data))
	var large, small bytes.Buffer
	if err = jpeg.Encode(&large, flat, &jpeg.Options{Quality: 88}); err != nil {
		return
	}
	if err = jpeg.Encode(&small, shrunk(flat, previewSide), &jpeg.Options{Quality: 60}); err != nil {
		return
	}
	return large.Bytes(), small.Bytes(), flat.Rect.Dx(), flat.Rect.Dy(), nil
}

func preparePoster(path string) ([]byte, error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	decoded, _, err := image.Decode(bytes.NewReader(data))
	if err != nil {
		return nil, err
	}
	bounds := decoded.Bounds()
	flat := image.NewRGBA(image.Rect(0, 0, bounds.Dx(), bounds.Dy()))
	draw.Draw(flat, flat.Rect, decoded, bounds.Min, draw.Src)
	for side := posterSide; ; side -= 80 {
		var small bytes.Buffer
		if err := jpeg.Encode(&small, shrunk(flat, side), &jpeg.Options{Quality: 65}); err != nil {
			return nil, err
		}
		if small.Len() <= posterMaxBytes || side <= posterMinSide {
			return small.Bytes(), nil
		}
	}
}
