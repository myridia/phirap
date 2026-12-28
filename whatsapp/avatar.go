package main

import (
	"bytes"
	"context"
	"errors"
	"image"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"

	"go.mau.fi/whatsmeow"
	"go.mau.fi/whatsmeow/types"
)

const (
	avatarMaxBytes   = 1024 * 1024
	avatarAskAgain   = 7 * 24 * time.Hour
	avatarSoon       = time.Second
	avatarLater      = 4 * time.Second
	avatarRateLimit  = 10 * time.Minute
	avatarWaitOnline = 5 * time.Second
)

type avatarWish struct {
	jid     types.JID
	refresh bool
}

type avatarQueue struct {
	mu     sync.Mutex
	urgent []avatarWish
	normal []avatarWish
	wake   chan struct{}
}

func (q *avatarQueue) add(wish avatarWish, urgent bool) {
	q.mu.Lock()
	if urgent {
		q.urgent = append(q.urgent, wish)
	} else {
		q.normal = append(q.normal, wish)
	}
	q.mu.Unlock()
	select {
	case q.wake <- struct{}{}:
	default:
	}
}

func (q *avatarQueue) next() (wish avatarWish, pause time.Duration) {
	for {
		q.mu.Lock()
		if len(q.urgent) > 0 {
			wish, q.urgent = q.urgent[0], q.urgent[1:]
			q.mu.Unlock()
			return wish, avatarSoon
		}
		if len(q.normal) > 0 {
			wish, q.normal = q.normal[0], q.normal[1:]
			q.mu.Unlock()
			return wish, avatarLater
		}
		q.mu.Unlock()
		<-q.wake
	}
}

func (b *bridge) avatarFile(jid types.JID) string {
	name := jid.ToNonAD().String()
	for _, r := range name {
		if !(r >= '0' && r <= '9' || r >= 'a' && r <= 'z' || r == '-' || r == '.' || r == '@') {
			return ""
		}
	}
	if jid.User == "" || b.media == "" || strings.Contains(name, "..") {
		return ""
	}
	return filepath.Join(b.media, "avatars", name)
}

func (b *bridge) avatarKnown(file string) bool {
	if _, err := os.Stat(file + ".jpg"); err == nil {
		return true
	}
	info, err := os.Stat(file + ".none")
	return err == nil && time.Since(info.ModTime()) < avatarAskAgain
}

func (b *bridge) wantAvatar(jid types.JID, urgent, refresh bool) {
	file := b.avatarFile(jid)
	if b.login || file == "" || (!refresh && b.avatarKnown(file)) {
		return
	}
	b.avatars.add(avatarWish{jid.ToNonAD(), refresh}, urgent)
}

func (b *bridge) showAvatars() {
	if b.media == "" {
		return
	}
	folder := filepath.Join(b.media, "avatars")
	entries, err := os.ReadDir(folder)
	if err != nil {
		return
	}
	for _, entry := range entries {
		if chat, found := strings.CutSuffix(entry.Name(), ".jpg"); found {
			emit("avatar", chat, filepath.Join(folder, entry.Name()))
		}
	}
}

func (b *bridge) avatarLoop() {
	for {
		wish, pause := b.avatars.next()
		file := b.avatarFile(wish.jid)
		if !wish.refresh && b.avatarKnown(file) {
			continue
		}
		for !b.client.IsLoggedIn() {
			time.Sleep(avatarWaitOnline)
		}
		err := b.loadAvatar(wish.jid, file)
		switch {
		case err == nil:
			emit("avatar", wish.jid.String(), file+".jpg")
		case errors.Is(err, whatsmeow.ErrProfilePictureNotSet),
			errors.Is(err, whatsmeow.ErrProfilePictureUnauthorized):
			os.WriteFile(file+".none", nil, 0o600)
			if os.Remove(file+".jpg") == nil {
				emit("avatar", wish.jid.String(), "")
			}
		case errors.Is(err, whatsmeow.ErrIQRateOverLimit):
			pause = avatarRateLimit
		}
		time.Sleep(pause)
	}
}

func (b *bridge) loadAvatar(jid types.JID, file string) error {
	if err := os.MkdirAll(filepath.Dir(file), 0o700); err != nil {
		return err
	}
	ctx, cancel := context.WithTimeout(context.Background(), requestTimeout)
	defer cancel()
	info, err := b.client.GetProfilePictureInfo(ctx, jid, &whatsmeow.GetProfilePictureParams{Preview: true})
	if err != nil {
		return err
	}
	if info == nil || !strings.HasPrefix(info.URL, "https://") {
		return errors.New("no picture address")
	}
	request, err := http.NewRequestWithContext(ctx, http.MethodGet, info.URL, nil)
	if err != nil {
		return err
	}
	response, err := http.DefaultClient.Do(request)
	if err != nil {
		return err
	}
	defer response.Body.Close()
	if response.StatusCode != http.StatusOK {
		return errors.New("picture not available")
	}
	data, err := io.ReadAll(io.LimitReader(response.Body, avatarMaxBytes))
	if err != nil {
		return err
	}
	if _, _, err = image.DecodeConfig(bytes.NewReader(data)); err != nil {
		return err
	}
	if err = os.WriteFile(file+".part", data, 0o600); err != nil {
		return err
	}
	os.Remove(file + ".none")
	return os.Rename(file+".part", file+".jpg")
}
