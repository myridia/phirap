package main

import (
	"context"

	"go.mau.fi/whatsmeow/types"
)

func (b *bridge) revoke(chat, id, sent string) {
	jid, err := types.ParseJID(chat)
	if err == nil {
		ctx, cancel := context.WithTimeout(context.Background(), requestTimeout)
		defer cancel()
		_, err = b.client.SendMessage(ctx, jid, b.client.BuildRevoke(jid, types.EmptyJID, sent))
	}
	if err != nil {
		emit("revokefailed", chat, id)
		return
	}
	emit("revoked", chat, id)
}
