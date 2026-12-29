package main

import (
	"context"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"errors"
	"io"
	"mime"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"go.mau.fi/whatsmeow"
	"go.mau.fi/whatsmeow/proto/waE2E"
	"go.mau.fi/whatsmeow/types"
	"go.mau.fi/whatsmeow/types/events"
	"google.golang.org/protobuf/proto"
)

const (
	mediaTimeout  = 3 * time.Hour
	photoMaxBytes = 10 * 1024 * 1024
	videoMaxBytes = 64 * 1024 * 1024
	uploadPattern = "upload-*.tmp"
)

type attachment struct {
	content whatsmeow.DownloadableMessage
	token   string
	name    string
	size    uint64
	width   uint32
	height  uint32
	photo   bool
}

type outgoingMedia struct {
	chat    string
	id      string
	kind    string
	path    string
	width   uint32
	height  uint32
	seconds uint32
	caption string
	poster  string
}

type progress struct {
	*os.File
	chat  string
	id    string
	total int64
	done  int64
	skip  int
	shown int64
}

func (p *progress) add(n int) {
	p.done += int64(n)
	if p.total <= 0 || p.skip > 0 {
		return
	}
	percent := min(max(p.done*100/p.total, 1), 99)
	if percent >= p.shown+2 {
		p.shown = percent
		emit("progress", p.chat, p.id, strconv.FormatInt(percent, 10))
	}
}

type download struct{ progress }

func (d *download) Write(data []byte) (int, error) {
	n, err := d.File.Write(data)
	d.add(n)
	return n, err
}

func (d *download) ReadFrom(source io.Reader) (int64, error) {
	return io.Copy(struct{ io.Writer }{d}, source)
}

type upload struct{ progress }

func (u *upload) Read(data []byte) (int, error) {
	n, err := u.File.Read(data)
	u.add(n)
	return n, err
}

func (u *upload) Seek(offset int64, whence int) (int64, error) {
	u.done = 0
	u.skip--
	return u.File.Seek(offset, whence)
}

func (u *upload) WriteTo(target io.Writer) (int64, error) {
	return io.Copy(target, struct{ io.Reader }{u})
}

func number(text string) uint32 {
	value, _ := strconv.ParseUint(text, 10, 32)
	return uint32(value)
}

func extension(mimetype, fallback string) string {
	kind, _, _ := mime.ParseMediaType(mimetype)
	switch kind {
	case "image/jpeg":
		return ".jpg"
	case "image/png":
		return ".png"
	case "image/webp":
		return ".webp"
	case "video/mp4":
		return ".mp4"
	case "video/3gpp":
		return ".3gp"
	case "audio/ogg":
		return ".ogg"
	case "audio/mpeg":
		return ".mp3"
	case "audio/mp4":
		return ".m4a"
	case "audio/aac":
		return ".aac"
	}
	return fallback
}

func cleanName(name string) string {
	name = strings.Map(func(r rune) rune {
		if r < 32 || r == 127 || r == 0xFFFD || strings.ContainsRune(`/\:*?"<>|`, r) {
			return '_'
		}
		return r
	}, name)
	ending := []rune(filepath.Ext(name))
	start := []rune(strings.TrimSuffix(name, string(ending)))
	if len(ending) > 12 {
		start, ending = append(start, ending...), nil
	}
	if len(start) > 40 {
		start = start[:40]
	}
	name = strings.Trim(string(start)+string(ending), ". ")
	if name == "" {
		return "File"
	}
	return name
}

func findAttachment(msg *waE2E.Message) *attachment {
	found := &attachment{}
	kept := &waE2E.Message{}
	if image := msg.GetImageMessage(); image != nil {
		kept.ImageMessage = &waE2E.ImageMessage{
			Mimetype: image.Mimetype, DirectPath: image.DirectPath, MediaKey: image.MediaKey,
			FileSHA256: image.FileSHA256, FileEncSHA256: image.FileEncSHA256, FileLength: image.FileLength,
			Width: image.Width, Height: image.Height,
		}
		found.content = kept.ImageMessage
		found.name = "Photo" + extension(image.GetMimetype(), ".jpg")
		found.size = image.GetFileLength()
		found.width, found.height = image.GetWidth(), image.GetHeight()
		found.photo = found.size <= photoMaxBytes && found.width > 0 && found.height > 0
	} else if document := msg.GetDocumentMessage(); document != nil {
		kept.DocumentMessage = &waE2E.DocumentMessage{
			Mimetype: document.Mimetype, DirectPath: document.DirectPath, MediaKey: document.MediaKey,
			FileSHA256: document.FileSHA256, FileEncSHA256: document.FileEncSHA256,
			FileLength: document.FileLength, FileName: document.FileName,
		}
		found.content = kept.DocumentMessage
		found.name = cleanName(document.GetFileName())
		found.size = document.GetFileLength()
	} else if audio := msg.GetAudioMessage(); audio != nil {
		kept.AudioMessage = &waE2E.AudioMessage{
			Mimetype: audio.Mimetype, DirectPath: audio.DirectPath, MediaKey: audio.MediaKey,
			FileSHA256: audio.FileSHA256, FileEncSHA256: audio.FileEncSHA256, FileLength: audio.FileLength,
		}
		found.content = kept.AudioMessage
		found.name = "Audio" + extension(audio.GetMimetype(), ".ogg")
		found.size = audio.GetFileLength()
	} else {
		video := msg.GetVideoMessage()
		if video == nil {
			video = msg.GetPtvMessage()
		}
		if video == nil {
			return nil
		}
		kept.VideoMessage = &waE2E.VideoMessage{
			Mimetype: video.Mimetype, DirectPath: video.DirectPath, MediaKey: video.MediaKey,
			FileSHA256: video.FileSHA256, FileEncSHA256: video.FileEncSHA256, FileLength: video.FileLength,
		}
		found.content = kept.VideoMessage
		found.name = "Video" + extension(video.GetMimetype(), ".mp4")
		found.size = video.GetFileLength()
	}
	data, err := proto.Marshal(kept)
	if err != nil || found.content.GetDirectPath() == "" {
		return nil
	}
	found.token = base64.RawStdEncoding.EncodeToString(data)
	return found
}

func localID(info types.MessageInfo) string {
	sum := sha256.Sum256([]byte(info.Chat.String() + "\n" + info.Sender.ToNonAD().String() + "\n" + info.ID))
	return "w" + hex.EncodeToString(sum[:12])
}

func validID(id string) bool {
	if len(id) != 25 || id[0] != 'w' {
		return false
	}
	_, err := hex.DecodeString(id[1:])
	return err == nil
}

func viewOnce(evt *events.Message) bool {
	return evt.IsViewOnce || evt.Message.GetImageMessage().GetViewOnce() ||
		evt.Message.GetVideoMessage().GetViewOnce()
}

func (b *bridge) fetchToken(chat, id, token string) {
	msg := &waE2E.Message{}
	data, err := base64.RawStdEncoding.DecodeString(token)
	if err == nil {
		err = proto.Unmarshal(data, msg)
	}
	found := findAttachment(msg)
	if err != nil || found == nil || !validID(id) {
		emit("mediafailed", chat, id, "The file cannot be downloaded.")
		return
	}
	b.fetch(chat, id, found)
}

func (b *bridge) fetch(chat, id string, found *attachment) {
	if _, running := b.fetching.LoadOrStore(id, true); running {
		return
	}
	defer b.fetching.Delete(id)
	b.fetchSlots <- struct{}{}
	defer func() { <-b.fetchSlots }()

	path, err := b.save(chat, id, found)
	switch {
	case err == nil && found.photo:
		emit("image", chat, id, path)
	case err == nil:
		emit("file", chat, id, path)
	case errors.Is(err, whatsmeow.ErrMediaDownloadFailedWith403),
		errors.Is(err, whatsmeow.ErrMediaDownloadFailedWith404),
		errors.Is(err, whatsmeow.ErrMediaDownloadFailedWith410):
		emit("mediafailed", chat, id, "WhatsApp no longer has this file. Ask the sender to send it again.")
	default:
		emit("mediafailed", chat, id, "The file could not be downloaded.")
	}
}

func (b *bridge) save(chat, id string, found *attachment) (string, error) {
	folder := filepath.Join(b.media, id)
	path := filepath.Join(folder, found.name)
	part := filepath.Join(folder, "download.part")
	if err := os.MkdirAll(folder, 0o700); err != nil {
		return "", err
	}
	file, err := os.OpenFile(part, os.O_RDWR|os.O_CREATE|os.O_TRUNC, 0o600)
	if err != nil {
		return "", err
	}
	ctx, cancel := context.WithTimeout(context.Background(), mediaTimeout)
	defer cancel()
	target := &download{progress{File: file, chat: chat, id: id, total: int64(found.size)}}
	err = b.client.DownloadToFile(ctx, found.content, target)
	if closed := file.Close(); err == nil {
		err = closed
	}
	if err == nil {
		err = os.Rename(part, path)
	}
	if err != nil {
		os.Remove(part)
		return "", err
	}
	return path, nil
}

func (b *bridge) mediaLoop() {
	for item := range b.medias {
		if err := b.sendMedia(item); err != nil {
			emit("mediafailed", item.chat, item.id, "WhatsApp could not deliver a photo or file.")
		} else if item.kind != "photo" {
			emit("file", item.chat, item.id, item.path)
		}
	}
}

func caption(text string) *string {
	if text == "" {
		return nil
	}
	return proto.String(text)
}

func (b *bridge) sendMedia(item outgoingMedia) error {
	jid, err := types.ParseJID(item.chat)
	if err != nil {
		return err
	}
	ctx, cancel := context.WithTimeout(context.Background(), mediaTimeout)
	defer cancel()
	var msg *waE2E.Message
	if item.kind == "photo" {
		msg, err = b.photoMessage(ctx, item)
	} else {
		msg, err = b.fileMessage(ctx, item)
	}
	if err != nil {
		return err
	}
	sendCtx, sendCancel := context.WithTimeout(context.Background(), requestTimeout)
	defer sendCancel()
	sent, err := b.client.SendMessage(sendCtx, jid, msg)
	if err == nil {
		emit("sent", item.chat, item.id, sent.ID)
	}
	return err
}

func (b *bridge) photoMessage(ctx context.Context, item outgoingMedia) (*waE2E.Message, error) {
	photo, preview, width, height, err := preparePhoto(item.path)
	if err != nil {
		return nil, err
	}
	sent, err := b.client.Upload(ctx, photo, whatsmeow.MediaImage)
	if err != nil {
		return nil, err
	}
	return &waE2E.Message{ImageMessage: &waE2E.ImageMessage{
		URL: &sent.URL, DirectPath: &sent.DirectPath, MediaKey: sent.MediaKey,
		FileSHA256: sent.FileSHA256, FileEncSHA256: sent.FileEncSHA256, FileLength: &sent.FileLength,
		Mimetype: proto.String("image/jpeg"), Caption: caption(item.caption), JPEGThumbnail: preview,
		Width: proto.Uint32(uint32(width)), Height: proto.Uint32(uint32(height)),
	}}, nil
}

func (b *bridge) fileMessage(ctx context.Context, item outgoingMedia) (*waE2E.Message, error) {
	source, err := os.Open(item.path)
	if err != nil {
		return nil, err
	}
	defer source.Close()
	info, err := source.Stat()
	if err != nil {
		return nil, err
	}
	temp, err := os.CreateTemp(b.folder, uploadPattern)
	if err != nil {
		return nil, err
	}
	defer os.Remove(temp.Name())
	defer temp.Close()

	ending := strings.ToLower(filepath.Ext(item.path))
	video := item.kind == "video" && info.Size() <= videoMaxBytes && (ending == ".mp4" || ending == ".m4v")
	target := &upload{progress{File: temp, chat: item.chat, id: item.id, total: info.Size(), skip: 1}}
	kind := whatsmeow.MediaDocument
	if video {
		kind = whatsmeow.MediaVideo
		target.skip = 2
	}
	sent, err := b.client.UploadReader(ctx, source, target, kind)
	if err != nil {
		return nil, err
	}
	if video {
		var preview []byte
		if item.poster != "" {
			preview, _ = preparePoster(item.poster)
		}
		return &waE2E.Message{VideoMessage: &waE2E.VideoMessage{
			URL: &sent.URL, DirectPath: &sent.DirectPath, MediaKey: sent.MediaKey,
			FileSHA256: sent.FileSHA256, FileEncSHA256: sent.FileEncSHA256, FileLength: &sent.FileLength,
			StreamingSidecar: sent.StreamingSidecar, Mimetype: proto.String("video/mp4"),
			Caption: caption(item.caption), Seconds: proto.Uint32(item.seconds),
			Width: proto.Uint32(item.width), Height: proto.Uint32(item.height), JPEGThumbnail: preview,
		}}, nil
	}
	mimetype := mime.TypeByExtension(ending)
	if mimetype == "" {
		mimetype = "application/octet-stream"
	}
	name := filepath.Base(item.path)
	return &waE2E.Message{DocumentMessage: &waE2E.DocumentMessage{
		URL: &sent.URL, DirectPath: &sent.DirectPath, MediaKey: sent.MediaKey,
		FileSHA256: sent.FileSHA256, FileEncSHA256: sent.FileEncSHA256, FileLength: &sent.FileLength,
		Mimetype: &mimetype, FileName: &name, Title: &name, Caption: caption(item.caption),
	}}, nil
}
