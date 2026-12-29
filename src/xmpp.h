#ifndef PHIRAP_XMPP_H
#define PHIRAP_XMPP_H

#include "backend.h"
#include "otr.h"

#ifndef PHIRAP_HAVE_XMPP
#define PHIRAP_HAVE_XMPP 0
#endif

#define CAL_XMPP_MAX_EVENTS 256
#define CAL_XMPP_MAX_PHOTOS 64
#define CAL_XMPP_MAX_OUT 64

typedef struct _xmpp_backend_t XmppBackend;

typedef enum _cal_xmpp_event_type_t
{
    ekCAL_XMPP_EVENT_CONTACT = 0,
    ekCAL_XMPP_EVENT_PRESENCE,
    ekCAL_XMPP_EVENT_MESSAGE,
    ekCAL_XMPP_EVENT_CONNECTION,
    ekCAL_XMPP_EVENT_PHOTO,
    ekCAL_XMPP_EVENT_TYPING,
    ekCAL_XMPP_EVENT_RECEIPT,
    ekCAL_XMPP_EVENT_PROGRESS,
    ekCAL_XMPP_EVENT_FILE_SENT,
    ekCAL_XMPP_EVENT_FILE_FAILED,
    ekCAL_XMPP_EVENT_OTR
} cal_xmpp_event_type_t;

typedef enum _cal_xmpp_out_type_t
{
    ekCAL_XMPP_OUT_MESSAGE = 0,
    ekCAL_XMPP_OUT_PRESENCE,
    ekCAL_XMPP_OUT_ADD,
    ekCAL_XMPP_OUT_STATE,
    ekCAL_XMPP_OUT_OTR_START,
    ekCAL_XMPP_OUT_OTR_STOP
} cal_xmpp_out_type_t;

typedef struct _cal_xmpp_photo_t
{
    char_t jid[128];
    char_t hash[64];
} CalXmppPhoto;

typedef struct _cal_xmpp_event_t
{
    cal_xmpp_event_type_t type;
    char_t name[64];
    char_t jid[128];
    char_t text[256];
    char_t id[32];
    uint32_t progress;
    char_t *body;
    cal_status_t status;
} CalXmppEvent;

typedef struct _cal_xmpp_out_t
{
    cal_xmpp_out_type_t type;
    char_t name[64];
    char_t jid[128];
    char_t text[256];
    char_t *body;
    cal_status_t status;
} CalXmppOut;

XmppBackend *cal_xmpp_create(void);
void cal_xmpp_destroy(XmppBackend **backend);
bool_t cal_xmpp_available(void);
bool_t cal_xmpp_connect(XmppBackend *backend, const char_t *jid, const char_t *password, const char_t *server,
                        const char_t *otr_folder);
bool_t cal_xmpp_test_connection(const char_t *jid, const char_t *password, const char_t *server);
bool_t cal_xmpp_is_connected(const XmppBackend *backend);
bool_t cal_xmpp_pop_event(XmppBackend *backend, CalXmppEvent *event);
bool_t cal_xmpp_send(XmppBackend *backend, const char_t *jid, const char_t *id, const char_t *text);
bool_t cal_xmpp_can_send_files(void);
bool_t cal_xmpp_send_file(XmppBackend *backend, const char_t *jid, const char_t *id, const char_t *path,
                          const uint64_t size, const char_t *caption);
bool_t cal_xmpp_writing(XmppBackend *backend, const char_t *jid, const bool_t writing);
bool_t cal_xmpp_set_status(XmppBackend *backend, const cal_status_t status, const char_t *text);
bool_t cal_xmpp_add_buddy(XmppBackend *backend, const char_t *jid, const char_t *name);
void cal_xmpp_otr_key(XmppBackend *backend, char_t key[CAL_OTR_KEY_SIZE]);
cal_otr_state_t cal_xmpp_otr_state(XmppBackend *backend, const char_t *jid);
bool_t cal_xmpp_otr_restart(XmppBackend *backend, const char_t *jid, const bool_t encrypted);
bool_t cal_xmpp_disconnect(XmppBackend *backend);

#endif
