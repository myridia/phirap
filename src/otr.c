#include "otr.h"

#include <stdlib.h>
#include <string.h>

static char i_lower(const char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

int cal_otr_is_message(const char *text)
{
    return strncmp(text, "?OTR", 4) == 0 ? 1 : 0;
}

int cal_otr_same_address(const char *left, const char *right)
{
    while (*left != '\0' && *left != '/' && i_lower(*left) == i_lower(*right))
    {
        left += 1;
        right += 1;
    }
    return (*left == '\0' || *left == '/') && (*right == '\0' || *right == '/') ? 1 : 0;
}

#if defined(PHIRAP_HAVE_OTR)

#include <stdio.h>
#include <time.h>

#include <libotr/proto.h>
#include <libotr/context.h>
#include <libotr/message.h>
#include <libotr/privkey.h>
#include <libotr/instag.h>

#define CAL_OTR_PROTOCOL "xmpp"
#define CAL_OTR_QUERY "?OTRv23?\nI would like to encrypt this conversation (OTR), but your program does not support it."

struct _cal_otr_t
{
    OtrlUserState user;
    OtrlMessageAppOps ops;
    CalOtrCalls calls;
    char *account;
    char *keys;
    char *fingerprints;
    char *instance;
    char *plain;
    int refuse;
    time_t polled;
};

static char *i_join(const char *first, const char *second, const char *third)
{
    const size_t a = strlen(first);
    const size_t b = strlen(second);
    const size_t c = strlen(third);
    char *text = (char *)malloc(a + b + c + 1);

    if (text == NULL)
        return NULL;
    memcpy(text, first, a);
    memcpy(text + a, second, b);
    memcpy(text + a + b, third, c + 1);
    return text;
}

static char *i_address(const char *jid)
{
    char *name = i_join(jid, "", "");
    size_t i;

    if (name == NULL)
        return NULL;
    for (i = 0; name[i] != '\0' && name[i] != '/'; i += 1)
        name[i] = i_lower(name[i]);
    name[i] = '\0';
    return name;
}

static char *i_file(const char *folder, const char *account, const char *ending)
{
    char *start = i_join(folder, "/", "");
    char *name = i_join(account, ending, "");
    char *path = NULL;
    char *p;

    if (start != NULL && name != NULL)
    {
        for (p = name; *p != '\0'; p += 1)
        {
            if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || strchr("@._-", *p) != NULL))
                *p = '_';
        }
        path = i_join(start, name, "");
    }
    free(start);
    free(name);
    return path;
}

static size_t i_tag_length(const char *text)
{
    static const char *names[] = {"a", "b", "blockquote", "body", "br", "code", "div", "em", "font",
                                  "h1", "h2", "h3", "head", "html", "i", "img", "li", "ol", "p", "pre",
                                  "s", "span", "strong", "sub", "sup", "u", "ul"};
    const char *name = text + 1;
    const char *end = strchr(text, '>');
    size_t length = 0;
    size_t i;

    if (end == NULL)
        return 0;
    if (*name == '/')
        name += 1;
    while ((i_lower(name[length]) >= 'a' && i_lower(name[length]) <= 'z')
           || (name[length] >= '0' && name[length] <= '9'))
        length += 1;
    if (length == 0 || strchr(" \t\r\n/>", name[length]) == NULL)
        return 0;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i += 1)
    {
        size_t n = 0;

        while (n < length && names[i][n] != '\0' && names[i][n] == i_lower(name[n]))
            n += 1;
        if (n == length && names[i][n] == '\0')
            return (size_t)(end - text) + 1;
    }
    return 0;
}

static size_t i_entity(const char *text, char *out, size_t *written)
{
    static const char *names[] = {"&lt;", "&gt;", "&amp;", "&quot;", "&apos;", "&nbsp;"};
    static const char values[] = {'<', '>', '&', '"', '\'', ' '};
    size_t i;

    *written = 0;
    for (i = 0; i < sizeof(values); i += 1)
    {
        if (strncmp(text, names[i], strlen(names[i])) == 0)
        {
            out[0] = values[i];
            *written = 1;
            return strlen(names[i]);
        }
    }
    if (text[1] == '#')
    {
        const int hex = text[2] == 'x' || text[2] == 'X' ? 1 : 0;
        const char *digits = text + 2 + hex;
        char *end = NULL;
        unsigned long code;

        if (!((*digits >= '0' && *digits <= '9')
              || (hex == 1 && i_lower(*digits) >= 'a' && i_lower(*digits) <= 'f')))
            return 0;
        code = strtoul(digits, &end, hex == 1 ? 16 : 10);
        if (*end != ';' || (code < 32 && code != 9 && code != 10) || code > 0x10FFFF
            || (code >= 0xD800 && code <= 0xDFFF))
            return 0;
        if (code < 0x80)
        {
            out[(*written)++] = (char)code;
        }
        else if (code < 0x800)
        {
            out[(*written)++] = (char)(0xC0 | (code >> 6));
            out[(*written)++] = (char)(0x80 | (code & 0x3F));
        }
        else if (code < 0x10000)
        {
            out[(*written)++] = (char)(0xE0 | (code >> 12));
            out[(*written)++] = (char)(0x80 | ((code >> 6) & 0x3F));
            out[(*written)++] = (char)(0x80 | (code & 0x3F));
        }
        else
        {
            out[(*written)++] = (char)(0xF0 | (code >> 18));
            out[(*written)++] = (char)(0x80 | ((code >> 12) & 0x3F));
            out[(*written)++] = (char)(0x80 | ((code >> 6) & 0x3F));
            out[(*written)++] = (char)(0x80 | (code & 0x3F));
        }
        return (size_t)(end - text) + 1;
    }
    return 0;
}

static char *i_from_html(const char *text)
{
    char *result = (char *)malloc(strlen(text) + 1);
    char *out = result;

    if (result == NULL)
        return NULL;
    while (*text != '\0')
    {
        size_t skip = 0;
        size_t written = 0;

        if (*text == '<')
        {
            skip = i_tag_length(text);
            if (skip > 0 && i_lower(text[1]) == 'b' && i_lower(text[2]) == 'r')
                *out++ = '\n';
        }
        else if (*text == '&')
        {
            skip = i_entity(text, out, &written);
            out += written;
        }
        if (skip == 0)
        {
            *out++ = *text;
            skip = 1;
        }
        text += skip;
    }
    *out = '\0';
    return result;
}

static char *i_to_html(const char *text)
{
    char *result = (char *)malloc(strlen(text) * 5 + 1);
    char *out = result;

    if (result == NULL)
        return NULL;
    for (; *text != '\0'; text += 1)
    {
        char ignored[4];
        size_t written;

        if (*text == '<' && i_tag_length(text) > 0)
        {
            memcpy(out, "&lt;", 4);
            out += 4;
        }
        else if (*text == '&' && i_entity(text, ignored, &written) > 0)
        {
            memcpy(out, "&amp;", 5);
            out += 5;
        }
        else
        {
            *out++ = *text;
        }
    }
    *out = '\0';
    return result;
}

static cal_otr_state_t i_state(CalOtr *otr, const char *name)
{
    const ConnContext *context = otrl_context_find(otr->user, name, otr->account, CAL_OTR_PROTOCOL,
                                                   OTRL_INSTAG_BEST, 0, NULL, NULL, NULL);

    if (context == NULL || context->msgstate == OTRL_MSGSTATE_PLAINTEXT)
        return ekCAL_OTR_OFF;
    return context->msgstate == OTRL_MSGSTATE_ENCRYPTED ? ekCAL_OTR_ON : ekCAL_OTR_ENDED;
}

static void i_report(CalOtr *otr, const char *name, const cal_otr_state_t before)
{
    const cal_otr_state_t state = i_state(otr, name);

    if (state != before)
        otr->calls.changed(otr->calls.data, name, state);
}

static OtrlPolicy i_OnPolicy(void *data, ConnContext *context)
{
    (void)data;
    (void)context;
    return OTRL_POLICY_DEFAULT;
}

static void i_OnCreateKey(void *data, const char *account, const char *protocol)
{
    CalOtr *otr = (CalOtr *)data;

    otrl_privkey_generate(otr->user, otr->keys, account, protocol);
}

static void i_OnCreateInstance(void *data, const char *account, const char *protocol)
{
    CalOtr *otr = (CalOtr *)data;

    otrl_instag_generate(otr->user, otr->instance, account, protocol);
}

static int i_OnLoggedIn(void *data, const char *account, const char *protocol, const char *recipient)
{
    (void)data;
    (void)account;
    (void)protocol;
    (void)recipient;
    return 1;
}

static void i_OnInject(void *data, const char *account, const char *protocol, const char *recipient,
                       const char *message)
{
    CalOtr *otr = (CalOtr *)data;

    (void)account;
    (void)protocol;
    otr->calls.send(otr->calls.data, recipient, message);
}

static void i_OnNewFingerprint(void *data, OtrlUserState user, const char *account,
                               const char *protocol, const char *name, unsigned char fingerprint[20])
{
    CalOtr *otr = (CalOtr *)data;
    const ConnContext *context = otrl_context_find(user, name, account, protocol, OTRL_INSTAG_MASTER,
                                                   0, NULL, NULL, NULL);
    const Fingerprint *known = context != NULL ? context->fingerprint_root.next : NULL;

    for (; known != NULL; known = known->next)
    {
        if (known->fingerprint != NULL && memcmp(known->fingerprint, fingerprint, 20) != 0)
        {
            otr->calls.note(otr->calls.data, name,
                            "This contact uses a new encryption key, for example from another computer");
            return;
        }
    }
}

static void i_OnWriteFingerprints(void *data)
{
    CalOtr *otr = (CalOtr *)data;

    otrl_privkey_write_fingerprints(otr->user, otr->fingerprints);
}

static const char *i_OnErrorMessage(void *data, ConnContext *context, OtrlErrorCode code)
{
    (void)data;
    (void)context;
    if (code == OTRL_ERRCODE_ENCRYPTION_ERROR)
        return "The message could not be encrypted.";
    if (code == OTRL_ERRCODE_MSG_NOT_IN_PRIVATE)
        return "You sent an encrypted message, but the encryption has ended here.";
    if (code == OTRL_ERRCODE_MSG_UNREADABLE)
        return "You sent an encrypted message that cannot be read.";
    if (code == OTRL_ERRCODE_MSG_MALFORMED)
        return "You sent a damaged encrypted message.";
    return NULL;
}

static void i_OnErrorMessageFree(void *data, const char *text)
{
    (void)data;
    (void)text;
}

static void i_OnSmp(void *data, OtrlSMPEvent event, ConnContext *context, unsigned short percent,
                    char *question)
{
    CalOtr *otr = (CalOtr *)data;

    (void)context;
    (void)percent;
    (void)question;
    if (event == OTRL_SMPEVENT_ASK_FOR_ANSWER || event == OTRL_SMPEVENT_ASK_FOR_SECRET
        || event == OTRL_SMPEVENT_CHEATED || event == OTRL_SMPEVENT_ERROR)
        otr->refuse = 1;
}

static void i_OnMessageEvent(void *data, OtrlMessageEvent event, ConnContext *context,
                             const char *message, gcry_error_t error)
{
    CalOtr *otr = (CalOtr *)data;
    const char *text = NULL;

    (void)error;
    if (event == OTRL_MSGEVENT_RCVDMSG_UNENCRYPTED)
    {
        free(otr->plain);
        otr->plain = i_join("⚠ Not encrypted: ", message != NULL ? message : "", "");
        return;
    }
    if (event == OTRL_MSGEVENT_SETUP_ERROR)
        text = "The encryption could not be started";
    else if (event == OTRL_MSGEVENT_MSG_RESENT)
        text = "The last message was sent again, encrypted";
    else if (event == OTRL_MSGEVENT_RCVDMSG_NOT_IN_PRIVATE || event == OTRL_MSGEVENT_RCVDMSG_UNREADABLE
             || event == OTRL_MSGEVENT_RCVDMSG_MALFORMED)
        text = "An encrypted message could not be read. Please ask the contact to send it again";
    else if (event == OTRL_MSGEVENT_RCVDMSG_GENERAL_ERR)
        text = "The contact's program reported an encryption error";
    if (text != NULL && context != NULL)
        otr->calls.note(otr->calls.data, context->username, text);
}

static void i_OnConvert(void *data, ConnContext *context, OtrlConvertType type, char **out,
                        const char *text)
{
    (void)data;
    (void)context;
    *out = type == OTRL_CONVERT_SENDING ? i_to_html(text) : i_from_html(text);
}

static void i_OnConvertFree(void *data, ConnContext *context, char *text)
{
    (void)data;
    (void)context;
    free(text);
}

int cal_otr_available(void)
{
    return 1;
}

int cal_otr_init(void)
{
    static int state = 0;

    if (state == 0)
        state = otrl_init(OTRL_VERSION_MAJOR, OTRL_VERSION_MINOR, OTRL_VERSION_SUB) == 0 ? 1 : -1;
    return state == 1 ? 1 : 0;
}

CalOtr *cal_otr_create(const char *account, const char *folder, const CalOtrCalls *calls)
{
    CalOtr *otr;

    if (folder[0] == '\0' || cal_otr_init() == 0)
        return NULL;
    otr = (CalOtr *)calloc(1, sizeof(CalOtr));
    if (otr == NULL)
        return NULL;
    otr->calls = *calls;
    otr->polled = time(NULL);
    otr->user = otrl_userstate_create();
    otr->account = i_address(account);
    if (otr->account != NULL)
    {
        otr->keys = i_file(folder, otr->account, ".key");
        otr->fingerprints = i_file(folder, otr->account, ".fingerprints");
        otr->instance = i_file(folder, otr->account, ".instance");
    }
    if (otr->user == NULL || otr->keys == NULL || otr->fingerprints == NULL || otr->instance == NULL)
    {
        cal_otr_destroy(&otr);
        return NULL;
    }
    otr->ops.policy = i_OnPolicy;
    otr->ops.create_privkey = i_OnCreateKey;
    otr->ops.create_instag = i_OnCreateInstance;
    otr->ops.is_logged_in = i_OnLoggedIn;
    otr->ops.inject_message = i_OnInject;
    otr->ops.new_fingerprint = i_OnNewFingerprint;
    otr->ops.write_fingerprints = i_OnWriteFingerprints;
    otr->ops.otr_error_message = i_OnErrorMessage;
    otr->ops.otr_error_message_free = i_OnErrorMessageFree;
    otr->ops.handle_smp_event = i_OnSmp;
    otr->ops.handle_msg_event = i_OnMessageEvent;
    otr->ops.convert_msg = i_OnConvert;
    otr->ops.convert_free = i_OnConvertFree;
    otrl_privkey_read(otr->user, otr->keys);
    otrl_privkey_read_fingerprints(otr->user, otr->fingerprints, NULL, NULL);
    otrl_instag_read(otr->user, otr->instance);
    if (otrl_privkey_find(otr->user, otr->account, CAL_OTR_PROTOCOL) == NULL)
        i_OnCreateKey(otr, otr->account, CAL_OTR_PROTOCOL);
    if (otrl_instag_find(otr->user, otr->account, CAL_OTR_PROTOCOL) == NULL)
        i_OnCreateInstance(otr, otr->account, CAL_OTR_PROTOCOL);
    return otr;
}

void cal_otr_destroy(CalOtr **otr)
{
    if (otr == NULL || *otr == NULL)
        return;
    if ((*otr)->user != NULL)
        otrl_userstate_free((*otr)->user);
    free((*otr)->account);
    free((*otr)->keys);
    free((*otr)->fingerprints);
    free((*otr)->instance);
    free((*otr)->plain);
    free(*otr);
    *otr = NULL;
}

void cal_otr_own_key(CalOtr *otr, char key[CAL_OTR_KEY_SIZE])
{
    char human[OTRL_PRIVKEY_FPRINT_HUMAN_LEN];

    key[0] = '\0';
    if (otrl_privkey_fingerprint(otr->user, human, otr->account, CAL_OTR_PROTOCOL) != NULL)
        memcpy(key, human, CAL_OTR_KEY_SIZE);
}

char *cal_otr_sending(CalOtr *otr, const char *jid, const char *text)
{
    char *name = i_address(jid);
    char *wire = NULL;
    char *result = NULL;
    cal_otr_state_t before;

    if (name == NULL)
        return NULL;
    before = i_state(otr, name);
    if (otrl_message_sending(otr->user, &otr->ops, otr, otr->account, CAL_OTR_PROTOCOL, name,
                             OTRL_INSTAG_BEST, text, NULL, &wire, OTRL_FRAGMENT_SEND_SKIP, NULL, NULL,
                             NULL) == 0)
    {
        if (wire != NULL && wire[0] != '\0')
            result = i_join(wire, "", "");
        else if (wire == NULL && before == ekCAL_OTR_OFF)
            result = i_join(text, "", "");
    }
    otrl_message_free(wire);
    i_report(otr, name, before);
    free(name);
    return result;
}

char *cal_otr_receiving(CalOtr *otr, const char *jid, const char *text)
{
    char *name = i_address(jid);
    char *fresh = NULL;
    char *result = NULL;
    OtrlTLV *extras = NULL;
    ConnContext *context = NULL;
    cal_otr_state_t before;
    int internal;

    if (name == NULL)
        return NULL;
    before = i_state(otr, name);
    otr->refuse = 0;
    internal = otrl_message_receiving(otr->user, &otr->ops, otr, otr->account, CAL_OTR_PROTOCOL, name,
                                      text, &fresh, &extras, &context, NULL, NULL);
    if (otr->refuse == 1 && context != NULL)
    {
        otrl_message_abort_smp(otr->user, &otr->ops, otr, context);
        otr->calls.note(otr->calls.data, name,
                        "The contact asked for a check of identity (OTR), which Phirap does not offer");
    }
    if (otr->plain != NULL)
    {
        result = otr->plain;
        otr->plain = NULL;
    }
    else if (internal == 0)
    {
        result = i_join(fresh != NULL ? fresh : text, "", "");
        if (result != NULL && result[0] == '\0')
        {
            free(result);
            result = NULL;
        }
    }
    otrl_tlv_free(extras);
    otrl_message_free(fresh);
    i_report(otr, name, before);
    free(name);
    return result;
}

cal_otr_state_t cal_otr_state(CalOtr *otr, const char *jid)
{
    char *name = i_address(jid);
    const cal_otr_state_t state = name != NULL ? i_state(otr, name) : ekCAL_OTR_OFF;

    free(name);
    return state;
}

int cal_otr_is_known(CalOtr *otr, const char *jid)
{
    char *name = i_address(jid);
    const ConnContext *context = NULL;

    if (name != NULL)
        context = otrl_context_find(otr->user, name, otr->account, CAL_OTR_PROTOCOL, OTRL_INSTAG_MASTER,
                                    0, NULL, NULL, NULL);
    free(name);
    return context != NULL && context->fingerprint_root.next != NULL ? 1 : 0;
}

void cal_otr_start(CalOtr *otr, const char *jid)
{
    otr->calls.send(otr->calls.data, jid, CAL_OTR_QUERY);
}

void cal_otr_stop(CalOtr *otr, const char *jid)
{
    char *name = i_address(jid);
    cal_otr_state_t before;

    if (name == NULL)
        return;
    before = i_state(otr, name);
    otrl_message_disconnect_all_instances(otr->user, &otr->ops, otr, otr->account, CAL_OTR_PROTOCOL,
                                          name);
    i_report(otr, name, before);
    free(name);
}

void cal_otr_stop_all(CalOtr *otr)
{
    ConnContext *context;

    for (context = otr->user->context_root; context != NULL; context = context->next)
    {
        if (context->msgstate != OTRL_MSGSTATE_PLAINTEXT)
            cal_otr_stop(otr, context->username);
    }
}

void cal_otr_poll(CalOtr *otr)
{
    const time_t now = time(NULL);

    if (now >= otr->polled
        && now - otr->polled < (time_t)otrl_message_poll_get_default_interval(otr->user))
        return;
    otr->polled = now;
    otrl_message_poll(otr->user, &otr->ops, otr);
}

#else

int cal_otr_available(void)
{
    return 0;
}

int cal_otr_init(void)
{
    return 0;
}

CalOtr *cal_otr_create(const char *account, const char *folder, const CalOtrCalls *calls)
{
    (void)account;
    (void)folder;
    (void)calls;
    return NULL;
}

void cal_otr_destroy(CalOtr **otr)
{
    (void)otr;
}

void cal_otr_own_key(CalOtr *otr, char key[CAL_OTR_KEY_SIZE])
{
    (void)otr;
    key[0] = '\0';
}

char *cal_otr_sending(CalOtr *otr, const char *jid, const char *text)
{
    (void)otr;
    (void)jid;
    (void)text;
    return NULL;
}

char *cal_otr_receiving(CalOtr *otr, const char *jid, const char *text)
{
    (void)otr;
    (void)jid;
    (void)text;
    return NULL;
}

cal_otr_state_t cal_otr_state(CalOtr *otr, const char *jid)
{
    (void)otr;
    (void)jid;
    return ekCAL_OTR_OFF;
}

int cal_otr_is_known(CalOtr *otr, const char *jid)
{
    (void)otr;
    (void)jid;
    return 0;
}

void cal_otr_start(CalOtr *otr, const char *jid)
{
    (void)otr;
    (void)jid;
}

void cal_otr_stop(CalOtr *otr, const char *jid)
{
    (void)otr;
    (void)jid;
}

void cal_otr_stop_all(CalOtr *otr)
{
    (void)otr;
}

void cal_otr_poll(CalOtr *otr)
{
    (void)otr;
}

#endif
