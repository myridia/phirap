package main

import (
	"context"
	"strconv"

	"go.mau.fi/whatsmeow/types"
	"go.mau.fi/whatsmeow/types/events"
)

func (b *bridge) stateLoop() {
	attended := ""
	for fields := range b.states {
		ctx, cancel := context.WithTimeout(context.Background(), requestTimeout)
		switch fields[0] {
		case "attend":
			attended = fields[1]
			b.attend(ctx, attended)
		case "again":
			if attended != "" {
				b.attend(ctx, attended)
			}
		case "writing":
			state := types.ChatPresencePaused
			if fields[2] == "1" {
				state = types.ChatPresenceComposing
			}
			if jid, err := types.ParseJID(fields[1]); err == nil && attended != "" {
				b.client.SendChatPresence(ctx, jid, state, types.ChatPresenceMediaText)
			}
		}
		cancel()
	}
}

func (b *bridge) attend(ctx context.Context, chat string) {
	if chat == "" {
		b.client.SendPresence(ctx, types.PresenceUnavailable)
		return
	}
	jid, err := types.ParseJID(chat)
	if err != nil {
		return
	}
	b.client.SendPresence(ctx, types.PresenceAvailable)
	if jid.Server != types.GroupServer {
		b.client.SubscribePresence(ctx, jid)
	}
}

func (b *bridge) writing(evt *events.ChatPresence) {
	if evt.IsFromMe {
		return
	}
	kind := "0"
	if evt.State == types.ChatPresenceComposing {
		kind = "1"
		if evt.Media == types.ChatPresenceMediaAudio {
			kind = "2"
		}
	}
	if evt.IsGroup {
		emit("typing", evt.Chat.String(), b.personName(b.phoneAddress(evt.Sender, evt.SenderAlt), ""), kind)
		return
	}
	emit("typing", b.phoneAddress(evt.Chat, evt.SenderAlt).String(), "", kind)
}

func (b *bridge) seen(evt *events.Presence) {
	online, when := "1", "0"
	if evt.Unavailable {
		online = "0"
		if !evt.LastSeen.IsZero() {
			when = strconv.FormatInt(evt.LastSeen.Unix(), 10)
		}
	}
	emit("seen", b.phoneAddress(evt.From, types.JID{}).String(), online, when)
}
