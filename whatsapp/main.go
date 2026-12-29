package main

import (
	"bufio"
	"context"
	"database/sql"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/skip2/go-qrcode"
	"go.mau.fi/whatsmeow"
	"go.mau.fi/whatsmeow/appstate"
	"go.mau.fi/whatsmeow/proto/waCompanionReg"
	"go.mau.fi/whatsmeow/proto/waE2E"
	"go.mau.fi/whatsmeow/store"
	"go.mau.fi/whatsmeow/store/sqlstore"
	"go.mau.fi/whatsmeow/types"
	"go.mau.fi/whatsmeow/types/events"
	waLog "go.mau.fi/whatsmeow/util/log"
	"google.golang.org/protobuf/proto"
	_ "modernc.org/sqlite"
)

const (
	databaseAddress = "file:session.db?_pragma=foreign_keys(1)&_pragma=busy_timeout(10000)"
	requestTimeout  = 60 * time.Second
	contactsTimeout = 25 * time.Second
	exitTimeout     = 2 * time.Second
)

type outgoing struct {
	chat string
	id   string
	text string
}

type bridge struct {
	container *sqlstore.Container
	client    *whatsmeow.Client
	login     bool
	folder    string
	media     string
	sends     chan outgoing
	medias    chan outgoingMedia
	ready     sync.Once

	fetching   sync.Map
	fetchSlots chan struct{}
	avatars    avatarQueue
	states     chan []string
}

func (b *bridge) open(folder string, login bool) error {
	b.login = login
	if err := os.MkdirAll(folder, 0o700); err != nil {
		return err
	}
	if err := os.Chdir(folder); err != nil {
		return err
	}
	b.folder = folder
	if left, err := filepath.Glob(uploadPattern); err == nil {
		for _, name := range left {
			os.Remove(name)
		}
	}
	db, err := sql.Open("sqlite", databaseAddress)
	if err != nil {
		return err
	}
	db.SetMaxOpenConns(1)
	b.container = sqlstore.NewWithDB(db, "sqlite", waLog.Noop)
	if err = b.container.Upgrade(context.Background()); err != nil {
		return err
	}
	device, err := b.container.GetFirstDevice(context.Background())
	if err != nil {
		return err
	}
	if device.ID != nil {
		b.media = filepath.Join(filepath.Dir(folder), "media", device.ID.User)
	}
	store.DeviceProps.Os = proto.String("Phirap")
	store.DeviceProps.PlatformType = waCompanionReg.DeviceProps_DESKTOP.Enum()
	store.DeviceProps.HistorySyncConfig.FullSyncDaysLimit = proto.Uint32(1)
	store.DeviceProps.HistorySyncConfig.FullSyncSizeMbLimit = proto.Uint32(1)
	b.client = whatsmeow.NewClient(device, waLog.Noop)
	b.client.InitialAutoReconnect = !login
	b.client.AddEventHandler(b.handle)
	return nil
}

func (b *bridge) connect() {
	if !b.login {
		if b.client.Store.ID == nil {
			emit("unlinked")
			return
		}
		b.showAvatars()
		if err := b.client.Connect(); err != nil {
			emit("stopped", "WhatsApp cannot be reached. Check the internet connection.")
		}
		return
	}
	codes, err := b.client.GetQRChannel(context.Background())
	if err == nil {
		err = b.client.Connect()
	}
	if err != nil {
		emit("failed", "WhatsApp cannot be reached. Check the internet connection.")
		return
	}
	go b.showCodes(codes)
}

func (b *bridge) showCodes(codes <-chan whatsmeow.QRChannelItem) {
	for item := range codes {
		switch item.Event {
		case whatsmeow.QRChannelEventCode:
			code, err := qrcode.New(item.Code, qrcode.Low)
			if err != nil {
				emit("failed", "The code could not be drawn.")
				return
			}
			rows := code.Bitmap()
			var bits strings.Builder
			for _, row := range rows {
				for _, dark := range row {
					if dark {
						bits.WriteByte('1')
					} else {
						bits.WriteByte('0')
					}
				}
			}
			emit("qr", strconv.Itoa(len(rows)), bits.String())
		case whatsmeow.QRChannelSuccess.Event:
			emit("state", "Phone linked. Getting your contacts...")
		case whatsmeow.QRChannelTimeout.Event:
			emit("failed", "The code was not scanned in time.")
		case whatsmeow.QRChannelClientOutdated.Event:
			emit("failed", "WhatsApp needs a newer version of Phirap.")
		case whatsmeow.QRChannelScannedWithoutMultidevice.Event:
			emit("failed", "Please update WhatsApp on your phone first.")
		case whatsmeow.QRChannelEventPasskeyRequest, whatsmeow.QRChannelEventPasskeyResponse:
			emit("failed", "WhatsApp asks for a passkey. Phirap does not support that yet.")
		default:
			emit("failed", "The phone could not be linked. Please try again.")
		}
	}
}

func (b *bridge) finishLogin() {
	b.ready.Do(func() {
		if b.client.Store.ID == nil {
			emit("failed", "The phone could not be linked. Please try again.")
			return
		}
		emit("ready", b.client.Store.ID.ToNonAD().String(), b.client.Store.PushName)
	})
}

func (b *bridge) handle(raw any) {
	switch evt := raw.(type) {
	case *events.Connected:
		if b.login {
			time.AfterFunc(contactsTimeout, b.finishLogin)
			return
		}
		emit("online")
		go func() { b.states <- []string{"again"} }()
		go b.sendContacts()
	case *events.Disconnected:
		if !b.login {
			emit("offline", "Connection lost, trying again...")
		}
	case *events.AppStateSyncComplete:
		if evt.Name != appstate.WAPatchCriticalUnblockLow {
			return
		}
		if b.login {
			b.finishLogin()
		} else {
			go b.sendContacts()
		}
	case *events.PairError:
		emit("failed", "The phone could not be linked. Please try again.")
	case *events.LoggedOut:
		if b.login {
			emit("failed", "WhatsApp refused the link. Please try again.")
		} else {
			emit("unlinked")
		}
	case *events.StreamReplaced:
		emit("stopped", "This account was opened in another program.")
	case *events.TemporaryBan:
		emit("stopped", "WhatsApp has blocked this account for a while: "+evt.String())
	case *events.ClientOutdated:
		emit("stopped", "WhatsApp needs a newer version of Phirap.")
	case *events.ConnectFailure:
		emit("offline", "WhatsApp refused the connection.")
	case *events.Contact:
		name := evt.Action.GetFullName()
		if name == "" {
			name = evt.Action.GetFirstName()
		}
		if b.login || evt.FromFullSync || name == "" {
			return
		}
		if jid := b.phoneAddress(evt.JID, types.JID{}); jid.Server == types.DefaultUserServer {
			emit("contact", jid.String(), name)
		}
	case *events.JoinedGroup:
		if !b.login {
			emit("contact", evt.JID.String(), evt.GroupName.Name)
		}
	case *events.GroupInfo:
		if !b.login && evt.Name != nil {
			emit("contact", evt.JID.String(), evt.Name.Name)
		}
	case *events.ChatPresence:
		if !b.login {
			b.writing(evt)
		}
	case *events.Presence:
		if !b.login {
			b.seen(evt)
		}
	case *events.Receipt:
		if !b.login {
			b.receipt(evt)
		}
	case *events.Picture:
		b.wantAvatar(b.phoneAddress(evt.JID, types.JID{}), true, true)
	case *events.Message:
		if !b.login {
			b.receive(evt)
		}
	}
}

func (b *bridge) phoneAddress(jid, alternative types.JID) types.JID {
	jid = jid.ToNonAD()
	if jid.Server != types.HiddenUserServer {
		return jid
	}
	if alternative.Server == types.DefaultUserServer {
		return alternative.ToNonAD()
	}
	ctx, cancel := context.WithTimeout(context.Background(), requestTimeout)
	defer cancel()
	phone, err := b.client.Store.LIDs.GetPNForLID(ctx, jid)
	if err != nil || phone.IsEmpty() {
		return jid
	}
	return phone.ToNonAD()
}

func savedName(info types.ContactInfo) string {
	if info.FullName != "" {
		return info.FullName
	}
	return info.FirstName
}

func (b *bridge) personName(jid types.JID, pushName string) string {
	info, err := b.client.Store.Contacts.GetContact(context.Background(), jid)
	if err == nil && savedName(info) != "" {
		return savedName(info)
	}
	if pushName != "" {
		return pushName
	}
	if err == nil && info.PushName != "" {
		return info.PushName
	}
	if err == nil && info.BusinessName != "" {
		return info.BusinessName
	}
	if jid.Server == types.DefaultUserServer {
		return "+" + jid.User
	}
	return jid.User
}

func (b *bridge) sendContacts() {
	ctx, cancel := context.WithTimeout(context.Background(), requestTimeout)
	defer cancel()
	contacts, err := b.client.Store.Contacts.GetAllContacts(ctx)
	if err == nil {
		for jid, info := range contacts {
			if name := savedName(info); name != "" && jid.Server == types.DefaultUserServer {
				emit("contact", jid.String(), name)
				b.wantAvatar(jid, false, false)
			}
		}
	}
	groups, err := b.client.GetJoinedGroups(ctx)
	if err != nil {
		return
	}
	for _, group := range groups {
		emit("contact", group.JID.String(), group.GroupName.Name)
		b.wantAvatar(group.JID, false, false)
	}
}

func (b *bridge) receive(evt *events.Message) {
	chat := evt.Info.Chat
	name := ""
	text := messageText(evt.Message)
	if text == "" || chat.Server == types.BroadcastServer || chat.Server == types.NewsletterServer {
		return
	}
	var found *attachment
	if !evt.IsEdit && !viewOnce(evt) {
		found = findAttachment(evt.Message)
	}
	if viewOnce(evt) {
		text = "A photo, video or voice message that can be opened once. Open it on your phone."
	}
	if evt.IsEdit {
		text = "✏ Edited: " + text
	}
	sender := b.phoneAddress(evt.Info.Sender, evt.Info.SenderAlt)
	if evt.Info.IsGroup {
		if !evt.Info.IsFromMe {
			text = b.personName(sender, evt.Info.PushName) + ": " + text
		}
	} else if evt.Info.IsFromMe {
		chat = b.phoneAddress(chat, evt.Info.RecipientAlt)
		name = b.personName(chat, "")
	} else {
		chat = b.phoneAddress(chat, evt.Info.SenderAlt)
		name = b.personName(chat, evt.Info.PushName)
	}
	own := "0"
	if evt.Info.IsFromMe {
		own = "1"
	}
	b.wantAvatar(chat, true, false)
	id := localID(evt.Info)
	when := strconv.FormatInt(evt.Info.Timestamp.Unix(), 10)
	if found == nil {
		emit("message", chat.String(), name, when, own, text, id, "", "0", "0", "0", "0", evt.Info.ID)
		return
	}
	loading := "0"
	if found.photo {
		loading = "1"
	}
	emit("message", chat.String(), name, when, own, text, id, found.token,
		strconv.FormatUint(found.size, 10), strconv.FormatUint(uint64(found.width), 10),
		strconv.FormatUint(uint64(found.height), 10), loading, evt.Info.ID)
	if found.photo {
		go b.fetch(chat.String(), id, found)
	}
}

func (b *bridge) sendLoop() {
	for item := range b.sends {
		jid, err := types.ParseJID(item.chat)
		if err == nil {
			ctx, cancel := context.WithTimeout(context.Background(), requestTimeout)
			sent, failed := b.client.SendMessage(ctx, jid, &waE2E.Message{Conversation: proto.String(item.text)})
			cancel()
			if err = failed; err == nil {
				emit("sent", item.chat, item.id, sent.ID)
			}
		}
		if err != nil {
			emit("undelivered", item.chat)
		}
	}
}

func (b *bridge) quit() {
	time.AfterFunc(exitTimeout, func() { os.Exit(0) })
	if b.client != nil {
		b.client.Disconnect()
	}
	if b.container != nil {
		b.container.Close()
	}
	os.Exit(0)
}

func main() {
	b := &bridge{
		sends:      make(chan outgoing, 256),
		medias:     make(chan outgoingMedia, 256),
		fetchSlots: make(chan struct{}, 3),
		avatars:    avatarQueue{wake: make(chan struct{}, 1)},
		states:     make(chan []string, 64),
	}
	reader := bufio.NewReader(os.Stdin)
	for {
		line, err := reader.ReadString('\n')
		if err != nil {
			b.quit()
		}
		fields := parse(line)
		switch {
		case fields[0] == "start" && len(fields) == 3 && b.client == nil:
			if err = b.open(fields[1], fields[2] == "login"); err != nil {
				emit("failed", "The WhatsApp data on this computer cannot be opened.")
				continue
			}
			go b.sendLoop()
			go b.mediaLoop()
			go b.stateLoop()
			go b.avatarLoop()
			go b.connect()
		case fields[0] == "send" && len(fields) == 4 && b.client != nil:
			select {
			case b.sends <- outgoing{chat: fields[1], id: fields[2], text: fields[3]}:
			default:
				emit("undelivered", fields[1])
			}
		case fields[0] == "media" && len(fields) == 10 && b.client != nil:
			item := outgoingMedia{
				chat: fields[1], id: fields[2], kind: fields[3], path: fields[4],
				width: number(fields[5]), height: number(fields[6]), seconds: number(fields[7]), caption: fields[8],
				poster: fields[9],
			}
			select {
			case b.medias <- item:
			default:
				emit("mediafailed", item.chat, item.id, "Too many files at once. Please wait a little.")
			}
		case fields[0] == "revoke" && len(fields) == 4 && b.client != nil:
			go b.revoke(fields[1], fields[2], fields[3])
		case fields[0] == "fetch" && len(fields) == 4 && b.client != nil:
			go b.fetchToken(fields[1], fields[2], fields[3])
		case (fields[0] == "attend" && len(fields) == 2 || fields[0] == "writing" && len(fields) == 3) && b.client != nil:
			b.states <- fields
		case fields[0] == "avatar" && len(fields) == 2 && b.client != nil:
			if jid, err := types.ParseJID(fields[1]); err == nil {
				b.wantAvatar(jid, true, false)
			}
		case fields[0] == "logout" && b.client != nil:
			ctx, cancel := context.WithTimeout(context.Background(), exitTimeout)
			b.client.Logout(ctx)
			cancel()
			b.quit()
		case fields[0] == "quit":
			b.quit()
		}
	}
}
