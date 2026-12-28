package main

import (
	"fmt"
	"strings"

	"go.mau.fi/whatsmeow/proto/waE2E"
)

func label(name, detail string) string {
	if detail == "" {
		return name
	}
	return name + ": " + detail
}

func duration(seconds uint32) string {
	if seconds == 0 {
		return ""
	}
	return fmt.Sprintf("%d:%02d", seconds/60, seconds%60)
}

func messageText(msg *waE2E.Message) string {
	if msg == nil {
		return ""
	}
	if text := msg.GetConversation(); text != "" {
		return text
	}
	if text := msg.GetExtendedTextMessage().GetText(); text != "" {
		return text
	}
	if image := msg.GetImageMessage(); image != nil {
		return label("📷 Photo", image.GetCaption())
	}
	if video := msg.GetVideoMessage(); video != nil {
		return label("🎬 Video", strings.TrimSpace(duration(video.GetSeconds())+" "+video.GetCaption()))
	}
	if video := msg.GetPtvMessage(); video != nil {
		return label("🎬 Video message", duration(video.GetSeconds()))
	}
	if audio := msg.GetAudioMessage(); audio != nil {
		if audio.GetPTT() {
			return label("🎤 Voice message", duration(audio.GetSeconds()))
		}
		return label("🎵 Audio", duration(audio.GetSeconds()))
	}
	if document := msg.GetDocumentMessage(); document != nil {
		text := label("📄 File", document.GetFileName())
		if document.GetCaption() != "" && document.GetCaption() != document.GetFileName() {
			text += "\n" + document.GetCaption()
		}
		return text
	}
	if msg.GetStickerMessage() != nil || msg.GetLottieStickerMessage() != nil {
		return "Sticker"
	}
	if contact := msg.GetContactMessage(); contact != nil {
		return label("👤 Contact", contact.GetDisplayName())
	}
	if msg.GetContactsArrayMessage() != nil {
		return "👤 Contacts"
	}
	if location := msg.GetLocationMessage(); location != nil {
		return label("📍 Location", location.GetName())
	}
	if msg.GetLiveLocationMessage() != nil {
		return "📍 Live location"
	}
	for _, poll := range []*waE2E.PollCreationMessage{
		msg.GetPollCreationMessage(), msg.GetPollCreationMessageV2(), msg.GetPollCreationMessageV3(),
		msg.GetPollCreationMessageV5(), msg.GetPollCreationMessageV6(),
	} {
		if poll != nil {
			return label("📊 Poll", poll.GetName())
		}
	}
	if msg.GetGroupInviteMessage() != nil {
		return "Group invitation"
	}
	if msg.GetEventMessage() != nil {
		return "📅 Event"
	}
	return ""
}
