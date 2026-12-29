package main

import (
	"go.mau.fi/whatsmeow/types"
	"go.mau.fi/whatsmeow/types/events"
)

func (b *bridge) receipt(evt *events.Receipt) {
	if evt.IsFromMe {
		return
	}
	level := "2"
	switch evt.Type {
	case types.ReceiptTypeDelivered:
	case types.ReceiptTypeRead, types.ReceiptTypePlayed:
		if !evt.IsGroup {
			level = "3"
		}
	default:
		return
	}
	chat := evt.Chat
	if !evt.IsGroup {
		chat = b.phoneAddress(evt.Chat, evt.SenderAlt)
	}
	for _, id := range evt.MessageIDs {
		emit("receipt", chat.String(), level, id)
	}
}
