#include "gui.h"

#include "backend.h"
#include "emotions.h"

#include <nappgui.h>
#include <core/coreall.h>
#include <sewer/bstd.h>

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CAL_MAX_CHATS 64
#define CAL_MAX_LOG_PANES (CAL_MAX_CHATS + 8)
#define CAL_LOG_SIZE 16384
#define CAL_LOG_HEIGHT 160
#define CAL_TEXT_LARGER 2
#define CAL_BUDDY_ROW_HEIGHT 44
#define CAL_PHOTO_SIZE 36
#define CAL_PHOTO_MAX_BYTES 1048576
#define CAL_PHOTO_MAX_SIDE 4096
#define CAL_NO_ROW UINT32_MAX
#define CAL_EMOTION_COLUMNS 9
#define CAL_EMOTION_ROWS 6
#define CAL_EMOTION_CELL 48
#define CAL_EMOTION_SIZE 26

typedef struct _chat_t Chat;
typedef struct _account_t Account;
typedef struct _accountmanager_t AccountManager;
typedef struct _buddyform_t BuddyForm;
typedef struct _about_t About;
typedef struct _logpane_t LogPane;
typedef struct _settingsform_t SettingsForm;
typedef struct _protocolform_t ProtocolForm;
typedef struct _telegramlogin_t TelegramLogin;
typedef struct _telegramedit_t TelegramEdit;
typedef struct _emotionform_t EmotionForm;

static void i_build_menu(App *app);
static void i_refresh_accounts_menu(App *app);
static const char_t *i_protocol_name(const char_t *protocol);
static uint32_t i_protocol_index(const char_t *protocol);

struct _chat_t
{
    App *app;
    Window *window;
    View *header;
    TextView *text;
    Edit *input;
    uint32_t index;
    uint32_t account;
    uint32_t rendered;
    char_t handle[128];
};

struct _account_t
{
    App *app;
    Window *window;
    const char_t *protocol;
    Edit *name;
    Edit *jid;
    Edit *password;
    Edit *server;
    Edit *status;
    Button *auto_connect;
    Label *result;
    uint32_t account;
    bool_t accepted;
};

struct _accountmanager_t
{
    App *app;
    Window *window;
    TableView *table;
    Label *status;
    uint32_t count;
    uint32_t selected;
    uint32_t links;
};

struct _buddyform_t
{
    App *app;
    Window *window;
    Edit *name;
    Edit *handle;
    PopUp *account_popup;
    uint32_t account;
    bool_t accepted;
};

struct _about_t
{
    Window *window;
};

struct _logpane_t
{
    App *app;
    Window *window;
    Layout *outer;
    TextView *view;
};

struct _settingsform_t
{
    App *app;
    Window *window;
    Button *show_log;
    PopUp *text_size;
    Label *result;
};

struct _protocolform_t
{
    Window *window;
    Button *telegram;
    Button *xmpp;
    const char_t *protocol;
};

struct _telegramlogin_t
{
    App *app;
    Window *window;
    Layout *layout;
    Label *info;
    Edit *phone;
    Edit *code;
    Edit *password;
    Button *next;
    CalLogin *login;
    cal_login_state_t shown;
    char_t identity[128];
    char_t note[256];
    bool_t started;
    bool_t fixed;
    bool_t accepted;
};

struct _telegramedit_t
{
    App *app;
    Window *window;
    Edit *name;
    Button *auto_connect;
    Label *result;
    uint32_t account;
    bool_t accepted;
    bool_t login_again;
};

struct _emotionform_t
{
    Window *window;
    View *view;
    PopUp *groups;
    Label *name;
    Font *font;
    char_t search[128];
    uint32_t shown[CAL_EMOTIONS];
    uint32_t count;
    uint32_t hover;
    uint32_t picked;
};

typedef struct _photo_t
{
    Image *image;
    uint32_t version;
} Photo;

struct _app_t
{
    Window *window;
    View *list;
    Font *list_font;
    Font *list_small;
    uint32_t selected;
    uint32_t hover;
    Photo photos[PHIRAP_MAX_BUDDIES];
    Edit *filter;
    Label *status;
    PopUp *status_popup;
    MenuItem *offline_item;
    MenuItem *show_log_item;
    MenuItem *account_items[PHIRAP_MAX_ACCOUNTS];
    uint32_t *rows;
    uint32_t nrows;
    char_t search[128];
    bool_t show_offline;
    Backend *backend;
    Chat *chats[CAL_MAX_CHATS];
    Chat *focus_chat;
    TelegramLogin *login_form;
    AccountManager *manager;
    LogPane panes[CAL_MAX_LOG_PANES];
    char_t log_text[CAL_LOG_SIZE];
    bool_t show_log;
    uint32_t links;
    uint32_t contacts[PHIRAP_MAX_ACCOUNTS];
    char_t status_note[256];
};

static const real32_t i_SCALES[] = {1.f, 1.25f, 1.5f, 2.f};
static real32_t i_scale = 1.f;
static Font *i_ui_font = NULL;

static void i_set_text_size(const uint32_t size)
{
    i_scale = i_SCALES[size < 4 ? size : 0];
    if (i_ui_font != NULL)
        font_destroy(&i_ui_font);
    if (i_scale > 1.f)
        i_ui_font = font_system(font_regular_size() * i_scale, 0);
}

static real32_t i_large_size(void)
{
    return (font_regular_size() + CAL_TEXT_LARGER) * i_scale;
}

static Font *i_large_font(void)
{
    return font_system(i_large_size(), 0);
}

static Label *i_new_label(void)
{
    Label *label = label_create();

    if (i_ui_font != NULL)
        label_font(label, i_ui_font);
    return label;
}

static Button *i_new_button(void)
{
    Button *button = button_push();

    if (i_ui_font != NULL)
        button_font(button, i_ui_font);
    return button;
}

static Button *i_new_check(void)
{
    Button *button = button_check();

    if (i_ui_font != NULL)
        button_font(button, i_ui_font);
    return button;
}

static Edit *i_new_edit(void)
{
    Edit *edit = edit_create();

    if (i_ui_font != NULL)
        edit_font(edit, i_ui_font);
    return edit;
}

static Edit *i_new_multiline(void)
{
    Edit *edit = edit_multiline();

    if (i_ui_font != NULL)
        edit_font(edit, i_ui_font);
    return edit;
}

static TableView *i_new_table(void)
{
    TableView *table = tableview_create();

    if (i_ui_font != NULL)
        tableview_font(table, i_ui_font);
    return table;
}

static TextView *i_new_textview(void)
{
    TextView *view = textview_create();

    if (i_scale > 1.f)
        textview_fsize(view, font_regular_size() * i_scale);
    return view;
}

static void i_window_size(Window *window, const real32_t width, const real32_t height)
{
    S2Df screen = gui_resolution();
    real32_t scaled_width = width * i_scale;
    real32_t scaled_height = height * i_scale;

    if (i_scale > 1.f && screen.width > 0 && scaled_width > screen.width * 0.9f)
        scaled_width = screen.width * 0.9f;
    if (i_scale > 1.f && screen.height > 0 && scaled_height > screen.height * 0.85f)
        scaled_height = screen.height * 0.85f;
    window_client_size(window, s2df(scaled_width, scaled_height));
}

static uint32_t i_row_height(void)
{
    return (uint32_t)(CAL_BUDDY_ROW_HEIGHT * i_scale);
}

static uint32_t i_photo_size(void)
{
    return (uint32_t)(CAL_PHOTO_SIZE * i_scale);
}

static void i_log(App *app, const char_t *text)
{
    char_t line[640];
    char_t stamp[32];
    struct tm *nowtm;
    time_t now;
    size_t used;
    size_t added;
    bool_t trimmed = FALSE;
    uint32_t i;

    if (app == NULL || text == NULL || text[0] == '\0')
        return;
    now = time(NULL);
    nowtm = localtime(&now);
    if (nowtm != NULL)
        strftime(stamp, sizeof(stamp), "%H:%M:%S", nowtm);
    else
        bstd_sprintf(stamp, sizeof(stamp), "--:--:--");
    bstd_sprintf(line, sizeof(line), "[%s] %.500s\n", stamp, text);

    used = strlen(app->log_text);
    added = strlen(line);
    if (used + added + 1 > sizeof(app->log_text))
    {
        const char_t *cut = strchr(app->log_text + sizeof(app->log_text) / 2, '\n');

        if (cut != NULL)
            memmove(app->log_text, cut + 1, strlen(cut + 1) + 1);
        else
            app->log_text[0] = '\0';
        used = strlen(app->log_text);
        trimmed = TRUE;
    }
    memcpy(app->log_text + used, line, added + 1);

    for (i = 0; i < CAL_MAX_LOG_PANES; i += 1)
    {
        TextView *view = app->panes[i].view;

        if (view == NULL)
            continue;
        if (trimmed == TRUE)
        {
            textview_clear(view);
            textview_writef(view, app->log_text);
        }
        else
        {
            textview_writef(view, line);
        }
        textview_scroll_caret(view);
    }
}

static void i_OnLogCopyIdle(LogPane *pane, Event *e)
{
    if (pane->view != NULL)
    {
        textview_copy(pane->view);
        textview_select(pane->view, -1, -1);
    }
    unref(e);
}

static void i_OnLogCopy(LogPane *pane, Event *e)
{
    if (pane->view != NULL)
    {
        textview_select(pane->view, 0, -1);
        gui_OnIdle(listener(pane, i_OnLogCopyIdle, LogPane));
    }
    unref(e);
}

static void i_OnLogSave(LogPane *pane, Event *e)
{
    const char_t *types[] = {"log", "txt"};
    const char_t *path = comwin_save_file(pane->window, "Save log", types, 2, NULL, "phirap.log");

    if (path != NULL)
    {
        const byte_t *data = (const byte_t *)pane->app->log_text;
        uint32_t size = (uint32_t)strlen(pane->app->log_text);

        if (hfile_from_data(path, data, size, NULL) == TRUE)
            i_log(pane->app, "Log saved.");
        else
            i_log(pane->app, "Could not save the log.");
    }
    unref(e);
}

static void i_OnLogClear(LogPane *pane, Event *e)
{
    App *app = pane->app;
    uint32_t i;

    app->log_text[0] = '\0';
    for (i = 0; i < CAL_MAX_LOG_PANES; i += 1)
    {
        if (app->panes[i].view != NULL)
            textview_clear(app->panes[i].view);
    }
    unref(e);
}

static Layout *i_layout_with_log(App *app, Window *window, Layout *content, const real32_t width)
{
    LogPane *pane = NULL;
    Layout *outer;
    Layout *box;
    Layout *bar;
    Label *title;
    Button *copy;
    Button *save;
    Button *clear;
    uint32_t i;

    for (i = 0; i < CAL_MAX_LOG_PANES && pane == NULL; i += 1)
    {
        if (app->panes[i].view == NULL)
            pane = &app->panes[i];
    }
    if (pane == NULL)
        return content;

    outer = layout_create(1, 2);
    box = layout_create(1, 2);
    bar = layout_create(4, 1);
    title = i_new_label();
    copy = i_new_button();
    save = i_new_button();
    clear = i_new_button();

    pane->app = app;
    pane->window = window;
    pane->outer = outer;
    pane->view = i_new_textview();
    textview_size(pane->view, s2df(width * i_scale, 110 * i_scale));
    textview_editable(pane->view, FALSE);
    textview_wrap(pane->view, TRUE);
    textview_scroll_visible(pane->view, FALSE, TRUE);
    if (app->log_text[0] != '\0')
    {
        textview_writef(pane->view, app->log_text);
        textview_scroll_caret(pane->view);
    }

    label_text(title, "Log");
    button_text(copy, "Copy");
    button_text(save, "Save Log...");
    button_text(clear, "Clear");
    button_OnClick(copy, listener(pane, i_OnLogCopy, LogPane));
    button_OnClick(save, listener(pane, i_OnLogSave, LogPane));
    button_OnClick(clear, listener(pane, i_OnLogClear, LogPane));

    layout_label(bar, title, 0, 0);
    layout_button(bar, copy, 1, 0);
    layout_button(bar, save, 2, 0);
    layout_button(bar, clear, 3, 0);
    layout_hexpand(bar, 0);
    layout_halign(bar, 0, 0, ekLEFT);
    layout_hmargin(bar, 1, 4);
    layout_hmargin(bar, 2, 4);

    layout_layout(box, bar, 0, 0);
    layout_textview(box, pane->view, 0, 1);
    layout_vmargin(box, 0, 4);
    layout_vexpand(box, 1);
    layout_margin4(box, 0, 12, 12, 12);

    layout_layout(outer, content, 0, 0);
    layout_layout(outer, box, 0, 1);
    layout_hexpand(outer, 0);
    layout_vexpand(outer, 0);
    layout_show_row(outer, 1, app->show_log);
    return outer;
}

static void i_release_log(App *app, const Window *window)
{
    uint32_t i;

    for (i = 0; i < CAL_MAX_LOG_PANES; i += 1)
    {
        if (app->panes[i].view != NULL && app->panes[i].window == window)
        {
            app->panes[i].view = NULL;
            app->panes[i].window = NULL;
            app->panes[i].outer = NULL;
        }
    }
}

static real32_t i_log_height(const App *app)
{
    return app->show_log == TRUE ? (real32_t)CAL_LOG_HEIGHT : 0;
}

static void i_account_log(Account *form, const char_t *text)
{
    if (form != NULL)
        i_log(form->app, text);
}

static void i_mask_identity(const char_t *text, char_t *out, const uint32_t size)
{
    size_t length;

    if (out == NULL || size == 0)
        return;
    out[0] = '\0';
    if (text == NULL)
        return;
    length = strlen(text);
    if (length <= 6)
        bstd_sprintf(out, size, "%s", text);
    else
        bstd_sprintf(out, size, "%.3s***%s", text, text + length - 4);
}

static void i_account_label(const App *app, const uint32_t index, const bool_t masked,
                            char_t *out, const uint32_t size)
{
    const CalAccount *account = cal_backend_account(app->backend, index);
    char_t name[64];

    out[0] = '\0';
    if (account == NULL)
        return;
    if (masked == TRUE && account->name[0] == '+')
        i_mask_identity(account->name, name, sizeof(name));
    else
        bstd_sprintf(name, sizeof(name), "%s", account->name);
    bstd_sprintf(out, size, "%s (%s)", name, i_protocol_name(account->protocol));
}

static uint32_t i_links(const App *app)
{
    uint32_t count = cal_backend_account_count(app->backend);
    uint32_t links = 0;
    uint32_t i;

    for (i = 0; i < count; i += 1)
    {
        if (cal_backend_account_link(app->backend, i) == ekCAL_LINK_ONLINE)
            links |= 1u << i;
    }
    return links;
}

static void i_show_status(App *app, const char_t *text)
{
    char_t combined[512];
    uint32_t count;
    uint32_t online = 0;
    uint32_t status;
    uint32_t i;

    cassert_no_null(app);
    count = cal_backend_account_count(app->backend);
    status = (uint32_t)cal_backend_status(app->backend);
    if (text != app->status_note)
        bstd_sprintf(app->status_note, sizeof(app->status_note), "%s", text != NULL ? text : "");

    for (i = 0; i < count; i += 1)
    {
        if (cal_backend_account_link(app->backend, i) == ekCAL_LINK_ONLINE)
            online += 1;
    }

    if (count == 0)
    {
        bstd_sprintf(combined, sizeof(combined), "%s",
                     "No account yet.\nChoose Accounts > Add Account...");
    }
    else if (count == 1)
    {
        char_t label[96];

        i_account_label(app, 0, FALSE, label, sizeof(label));
        bstd_sprintf(combined, sizeof(combined), "%s: %s\n%s", label,
                     online == 1 ? "connected" : "not connected", app->status_note);
    }
    else
    {
        bstd_sprintf(combined, sizeof(combined), "%u of %u accounts connected\n%s",
                     (unsigned int)online, (unsigned int)count, app->status_note);
    }
    label_text(app->status, combined);
    if (popup_get_selected(app->status_popup) != status)
        popup_selected(app->status_popup, status);
}

static void i_set_status(App *app, const char_t *text)
{
    i_show_status(app, text);
    i_log(app, text);
}

static uint32_t i_chat_index(App *app, Chat *chat)
{
    const CalBuddy *buddy;
    uint32_t count = cal_backend_buddy_count(app->backend);
    uint32_t i;

    if (chat == NULL)
        return PHIRAP_MAX_BUDDIES;

    buddy = cal_backend_buddy(app->backend, chat->index);
    if (buddy != NULL && buddy->account == chat->account
        && strcmp(buddy->handle, chat->handle) == 0)
        return chat->index;

    for (i = 0; i < count; i += 1)
    {
        buddy = cal_backend_buddy(app->backend, i);
        if (buddy != NULL && buddy->account == chat->account
            && strcmp(buddy->handle, chat->handle) == 0)
        {
            chat->index = i;
            return i;
        }
    }
    return PHIRAP_MAX_BUDDIES;
}

static void i_remove_chat(App *app, Chat *chat)
{
    uint32_t i;

    if (chat == NULL)
        return;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] == chat)
        {
            i_release_log(app, chat->window);
            window_destroy(&chat->window);
            heap_delete(&app->chats[i], Chat);
            return;
        }
    }
}

static void i_close_lost_chats(App *app)
{
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] != NULL
            && i_chat_index(app, app->chats[i]) >= PHIRAP_MAX_BUDDIES)
            i_remove_chat(app, app->chats[i]);
    }
}

static bool_t i_contains_ci(const char_t *haystack, const char_t *needle)
{
    size_t nlen;
    const char_t *h;

    if (haystack == NULL || needle == NULL)
        return FALSE;

    nlen = strlen(needle);
    if (nlen == 0)
        return TRUE;

    for (h = haystack; *h != '\0'; h += 1)
    {
        size_t i = 0;
        while (i < nlen && h[i] != '\0' &&
               tolower((unsigned char)h[i]) == tolower((unsigned char)needle[i]))
            i += 1;
        if (i == nlen)
            return TRUE;
    }

    return FALSE;
}

static void i_rebuild_rows(App *app)
{
    uint32_t accounts = cal_backend_account_count(app->backend);
    uint32_t total = cal_backend_buddy_count(app->backend);
    uint32_t selected = PHIRAP_MAX_BUDDIES;
    uint32_t count = 0;
    uint32_t account;
    uint32_t i;

    if (app->rows != NULL)
    {
        if (app->selected < app->nrows)
            selected = app->rows[app->selected];
        free(app->rows);
        app->rows = NULL;
    }
    app->nrows = 0;
    app->selected = CAL_NO_ROW;

    if (total == 0)
        return;

    app->rows = (uint32_t *)malloc(total * sizeof(uint32_t));
    if (app->rows == NULL)
    {
        i_set_status(app, "Out of memory while building the buddy list.");
        return;
    }

    for (account = 0; account < accounts; account += 1)
    {
        for (i = 0; i < total; i += 1)
        {
            const CalBuddy *buddy = cal_backend_buddy(app->backend, i);

            if (cal_backend_buddy_account(app->backend, i) != account)
                continue;
            if (app->show_offline == FALSE
                && cal_backend_buddy_status(app->backend, i) == ekCAL_OFFLINE)
                continue;
            if (app->search[0] == '\0' || i_contains_ci(buddy->name, app->search) ||
                i_contains_ci(buddy->handle, app->search))
            {
                if (i == selected)
                    app->selected = count;
                app->rows[count++] = i;
            }
        }
    }

    app->nrows = count;
}

static const CalBuddy *i_row_buddy(App *app, const uint32_t row)
{
    if (row >= app->nrows)
        return NULL;
    return cal_backend_buddy(app->backend, app->rows[row]);
}

static uint32_t i_big_endian(const byte_t *data, const uint32_t size)
{
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i < size; i += 1)
        value = (value << 8) | data[i];
    return value;
}

static bool_t i_photo_is_complete(const byte_t *data, const uint32_t size)
{
    static const byte_t png[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    uint32_t width = 0;
    uint32_t height = 0;
    bool_t ended = FALSE;

    if (size < 64)
        return FALSE;
    if (memcmp(data, png, sizeof(png)) == 0)
    {
        width = i_big_endian(data + 16, 4);
        height = i_big_endian(data + 20, 4);
        ended = memcmp(data + size - 8, "IEND", 4) == 0 ? TRUE : FALSE;
    }
    else if (data[0] == 0xFF && data[1] == 0xD8)
    {
        uint32_t pos = 2;
        uint32_t i;

        while (pos + 9 < size)
        {
            byte_t marker = data[pos + 1];
            uint32_t length;

            if (data[pos] != 0xFF)
                return FALSE;
            if (marker == 0xFF)
            {
                pos += 1;
                continue;
            }
            if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8
                && marker != 0xCC)
            {
                height = i_big_endian(data + pos + 5, 2);
                width = i_big_endian(data + pos + 7, 2);
                break;
            }
            length = i_big_endian(data + pos + 2, 2);
            if (length < 2)
                return FALSE;
            pos += 2 + length;
        }
        for (i = size - 64; i + 1 < size; i += 1)
        {
            if (data[i] == 0xFF && data[i + 1] == 0xD9)
                ended = TRUE;
        }
    }
    return ended == TRUE && width > 0 && height > 0 && width <= CAL_PHOTO_MAX_SIDE
                   && height <= CAL_PHOTO_MAX_SIDE
               ? TRUE : FALSE;
}

static Image *i_load_photo(const char_t *path)
{
    Buffer *buffer = hfile_buffer(path, NULL);
    Image *image = NULL;
    Image *result = NULL;

    if (buffer == NULL)
        return NULL;
    if (buffer_size(buffer) <= CAL_PHOTO_MAX_BYTES
        && i_photo_is_complete(buffer_data(buffer), buffer_size(buffer)) == TRUE)
        image = image_from_data(buffer_data(buffer), buffer_size(buffer));
    buffer_destroy(&buffer);

    if (image != NULL)
    {
        uint32_t width = image_width(image);
        uint32_t height = image_height(image);
        uint32_t side = width < height ? width : height;

        if (side > 0)
        {
            if (width != height)
            {
                Image *square = image_trim(image, (width - side) / 2, (height - side) / 2,
                                           side, side);

                image_destroy(&image);
                image = square;
            }
            result = image_scale(image, i_photo_size(), i_photo_size());
        }
        image_destroy(&image);
    }
    return result;
}

static const Image *i_buddy_photo(App *app, const uint32_t index, const CalBuddy *buddy)
{
    Photo *photo;

    if (index >= PHIRAP_MAX_BUDDIES)
        return NULL;
    photo = &app->photos[index];
    if (photo->version != buddy->photo_version)
    {
        if (photo->image != NULL)
            image_destroy(&photo->image);
        if (buddy->photo[0] != '\0')
            photo->image = i_load_photo(buddy->photo);
        photo->version = buddy->photo_version;
    }
    return photo->image;
}

static const char_t *i_status_name(const cal_status_t status)
{
    switch (status)
    {
    case ekCAL_AVAILABLE:
        return "Available";
    case ekCAL_AWAY:
        return "Away";
    case ekCAL_BUSY:
        return "Busy";
    case ekCAL_OFFLINE:
    default:
        return "Offline";
    }
}

static void i_list_tooltip(App *app)
{
    const CalBuddy *buddy = i_row_buddy(app, app->hover);
    char_t text[640];
    char_t label[96];
    uint32_t count;
    uint32_t n;

    if (buddy == NULL)
    {
        view_tooltip(app->list, NULL);
        return;
    }
    i_account_label(app, cal_backend_buddy_account(app->backend, app->rows[app->hover]), FALSE,
                    label, sizeof(label));
    n = bstd_sprintf(text, sizeof(text), "%s\nAddress: %s\nAccount: %s\nStatus: %s",
                     buddy->name[0] != '\0' ? buddy->name : buddy->handle, buddy->handle, label,
                     i_status_name(cal_backend_buddy_status(app->backend, app->rows[app->hover])));
    if (buddy->status_text[0] != '\0' && n < sizeof(text))
        n += bstd_sprintf(text + n, sizeof(text) - n, "\nMessage: %s", buddy->status_text);
    count = cal_backend_message_count(app->backend, app->rows[app->hover]);
    if (count > 0 && n < sizeof(text))
    {
        const CalMessage *message = cal_backend_message(app->backend, app->rows[app->hover],
                                                        count - 1);

        if (message != NULL)
            bstd_sprintf(text + n, sizeof(text) - n, "\nLast chat: %s", message->time);
    }
    view_tooltip(app->list, text);
}

static void i_refresh_table(App *app)
{
    if (app->selected != CAL_NO_ROW && app->selected >= app->nrows)
        app->selected = CAL_NO_ROW;
    if (app->hover != CAL_NO_ROW)
    {
        if (app->hover >= app->nrows)
            app->hover = CAL_NO_ROW;
        i_list_tooltip(app);
    }
    view_content_size(app->list, s2df(1, (real32_t)(app->nrows * i_row_height())),
                      s2df(10, (real32_t)i_row_height()));
    view_update(app->list);
}

static void i_apply_status(App *app, const cal_status_t status, const char_t *text)
{
    char_t line[96];

    cal_backend_set_status(app->backend, status, text);
    cal_backend_store(app->backend);
    i_rebuild_rows(app);
    i_refresh_table(app);
    i_show_status(app, text);
    bstd_sprintf(line, sizeof(line), "Your status: %s", text);
    i_log(app, line);
}

static color_t i_status_color(const cal_status_t status)
{
    switch (status)
    {
    case ekCAL_AVAILABLE:
        return color_rgb(46, 170, 80);
    case ekCAL_AWAY:
        return color_rgb(240, 150, 30);
    case ekCAL_BUSY:
        return color_rgb(215, 55, 55);
    case ekCAL_OFFLINE:
    default:
        return color_rgb(140, 140, 140);
    }
}

static void i_draw_status(DCtx *ctx, const cal_status_t status, const real32_t x,
                          const real32_t y, const real32_t radius)
{
    draw_fill_color(ctx, gui_view_color());
    draw_circle(ctx, ekFILL, x, y, radius + 2);
    draw_fill_color(ctx, i_status_color(status));
    draw_circle(ctx, ekFILL, x, y, radius);
    if (status == ekCAL_OFFLINE)
    {
        draw_fill_color(ctx, gui_view_color());
        draw_circle(ctx, ekFILL, x, y, radius * 0.55f);
    }
    else if (status == ekCAL_BUSY)
    {
        draw_fill_color(ctx, color_rgb(255, 255, 255));
        draw_rect(ctx, ekFILL, x - radius * 0.55f, y - radius * 0.17f,
                  radius * 1.1f, radius * 0.34f);
    }
}

static void i_OnListDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    const real32_t height = (real32_t)i_row_height();
    const real32_t photo_size = (real32_t)i_photo_size();
    const real32_t photo_x = 6;
    const real32_t text_x = photo_x + photo_size + 10;
    uint32_t row = p->y > 0 ? (uint32_t)(p->y / height) : 0;

    draw_fill_color(p->ctx, gui_view_color());
    draw_rect(p->ctx, ekFILL, p->x, p->y, p->width, p->height);
    draw_text_align(p->ctx, ekLEFT, ekCENTER);
    draw_text_trim(p->ctx, ekELLIPEND);
    draw_text_width(p->ctx, p->width > text_x + 20 ? p->width - text_x - 8 : 12);

    for (; row < app->nrows && (real32_t)row * height < p->y + p->height; row += 1)
    {
        const CalBuddy *buddy = i_row_buddy(app, row);
        const Image *photo;
        cal_status_t status;
        real32_t y = (real32_t)row * height;
        real32_t photo_y = y + (height - photo_size) / 2;
        char_t status_text[128];
        char_t *line_end;

        if (buddy == NULL)
            continue;
        if (row == app->selected || row == app->hover)
        {
            draw_fill_color(p->ctx, row == app->selected ? color_rgba(70, 130, 220, 90)
                                                         : color_rgba(128, 128, 128, 50));
            draw_rect(p->ctx, ekFILL, p->x, y, p->width, height);
        }

        status = cal_backend_buddy_status(app->backend, app->rows[row]);
        photo = i_buddy_photo(app, app->rows[row], buddy);
        if (photo != NULL)
        {
            draw_image(p->ctx, photo, photo_x, photo_y);
            i_draw_status(p->ctx, status, photo_x + photo_size - 4,
                          photo_y + photo_size - 4, 5 * i_scale);
        }
        else
        {
            i_draw_status(p->ctx, status, photo_x + photo_size / 2,
                          y + height / 2, 9 * i_scale);
        }

        bstd_sprintf(status_text, sizeof(status_text), "%s", buddy->status_text);
        line_end = strpbrk(status_text, "\r\n");
        if (line_end != NULL)
            *line_end = '\0';
        draw_font(p->ctx, app->list_font);
        draw_text_color(p->ctx, gui_label_color());
        draw_text(p->ctx, buddy->name[0] != '\0' ? buddy->name : buddy->handle, text_x,
                  status_text[0] != '\0' ? y + height * 0.32f : y + height / 2);
        if (status_text[0] != '\0')
        {
            draw_font(p->ctx, app->list_small);
            draw_text_color(p->ctx, color_rgb(140, 140, 140));
            draw_text(p->ctx, status_text, text_x, y + height * 0.73f);
        }
    }
}

static uint32_t i_list_row(const App *app, const real32_t y)
{
    uint32_t row = y >= 0 ? (uint32_t)(y / (real32_t)i_row_height()) : CAL_NO_ROW;

    return row < app->nrows ? row : CAL_NO_ROW;
}

static void i_OnListMove(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    uint32_t row = i_list_row(app, p->y);

    if (row != app->hover)
    {
        app->hover = row;
        i_list_tooltip(app);
        view_update(app->list);
    }
}

static void i_OnListExit(App *app, Event *e)
{
    app->hover = CAL_NO_ROW;
    view_update(app->list);
    unref(e);
}

static void i_OnChatHeader(Chat *chat, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    App *app = chat->app;
    const real32_t photo_size = (real32_t)i_photo_size();
    const real32_t text_x = photo_size + 18;
    uint32_t index = i_chat_index(app, chat);
    const CalBuddy *buddy = cal_backend_buddy(app->backend, index);
    const Image *photo;
    cal_status_t status;
    char_t line[192];
    char_t *line_end;
    S2Df size;

    view_get_size(chat->header, &size);
    draw_fill_color(p->ctx, gui_view_color());
    draw_rect(p->ctx, ekFILL, 0, 0, size.width, size.height);
    if (buddy == NULL)
        return;

    status = cal_backend_buddy_status(app->backend, index);
    photo = i_buddy_photo(app, index, buddy);
    if (photo != NULL)
    {
        real32_t photo_y = (size.height - photo_size) / 2;

        draw_image(p->ctx, photo, 8, photo_y);
        i_draw_status(p->ctx, status, 8 + photo_size - 4, photo_y + photo_size - 4, 5 * i_scale);
    }
    else
    {
        i_draw_status(p->ctx, status, 8 + photo_size / 2, size.height / 2, 9 * i_scale);
    }

    if (buddy->status_text[0] != '\0')
        bstd_sprintf(line, sizeof(line), "%s - %s", i_status_name(status), buddy->status_text);
    else
        bstd_sprintf(line, sizeof(line), "%s", i_status_name(status));
    line_end = strpbrk(line, "\r\n");
    if (line_end != NULL)
        *line_end = '\0';

    draw_text_align(p->ctx, ekLEFT, ekCENTER);
    draw_text_trim(p->ctx, ekELLIPEND);
    draw_text_width(p->ctx, size.width > text_x + 20 ? size.width - text_x - 8 : 12);
    draw_font(p->ctx, app->list_font);
    draw_text_color(p->ctx, gui_label_color());
    draw_text(p->ctx, buddy->name[0] != '\0' ? buddy->name : buddy->handle, text_x,
              size.height * 0.32f);
    draw_font(p->ctx, app->list_small);
    draw_text_color(p->ctx, color_rgb(140, 140, 140));
    draw_text(p->ctx, line, text_x, size.height * 0.72f);
}

static void i_write_message(TextView *view, const CalMessage *message)
{
    color_t name = message->own == TRUE
                       ? gui_alt_color(color_rgb(20, 95, 175), color_rgb(110, 180, 250))
                       : gui_alt_color(color_rgb(170, 60, 20), color_rgb(245, 160, 95));

    textview_bfspace(view, 10 * i_scale);
    textview_fsize(view, i_large_size());
    textview_fstyle(view, ekFBOLD);
    textview_color(view, name);
    textview_writef(view, message->own == TRUE ? "Me" : message->sender);
    textview_fsize(view, (font_regular_size() - 1) * i_scale);
    textview_fstyle(view, ekFNORMAL);
    textview_color(view, color_rgb(140, 140, 140));
    textview_printf(view, "   %s\n", message->time);
    textview_bfspace(view, 0);
    textview_fsize(view, i_large_size());
    textview_color(view, gui_label_color());
    textview_writef(view, message->text);
    textview_writef(view, "\n");
}

static void i_refresh_chat(Chat *chat)
{
    uint32_t i;
    uint32_t index = i_chat_index(chat->app, chat);
    uint32_t count;

    if (index >= PHIRAP_MAX_BUDDIES)
        return;

    chat->index = index;
    view_update(chat->header);
    count = cal_backend_message_count(chat->app->backend, index);

    for (i = chat->rendered; i < count; i += 1)
    {
        const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, i);
        if (message != NULL)
            i_write_message(chat->text, message);
    }

    chat->rendered = count;
    textview_scroll_caret(chat->text);
}

static void i_OnFocusInput(App *app, Event *e)
{
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->focus_chat != NULL && app->chats[i] == app->focus_chat)
        {
            window_focus(app->chats[i]->window, guicontrol(app->chats[i]->input));
            break;
        }
    }
    app->focus_chat = NULL;
    unref(e);
}

static void i_focus_input(App *app, Chat *chat)
{
    window_focus(chat->window, guicontrol(chat->input));
    app->focus_chat = chat;
    gui_OnIdle(listener(app, i_OnFocusInput, App));
}

static void i_lower_text(const char_t *text, char_t *out, const uint32_t size)
{
    uint32_t n = 0;

    for (; text != NULL && *text != '\0' && n + 1 < size; text += 1)
    {
        unsigned char c = (unsigned char)*text;

        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c + 32);
        else if (n > 0 && (unsigned char)out[n - 1] == 0xC3 && c >= 0x80 && c <= 0x9E && c != 0x97)
            c = (unsigned char)(c + 0x20);
        out[n++] = (char_t)c;
    }
    out[n] = '\0';
}

static bool_t i_has_word(const char_t *words, const char_t *word, const size_t length)
{
    const char_t *p = words;

    while (*p != '\0')
    {
        if (strncmp(p, word, length) == 0)
            return TRUE;
        while (*p != '\0' && *p != ' ')
            p += 1;
        while (*p == ' ')
            p += 1;
    }
    return FALSE;
}

static bool_t i_emotion_matches(const char_t *words, const char_t *search)
{
    const char_t *p = search;

    for (;;)
    {
        size_t length;

        while (*p == ' ')
            p += 1;
        if (*p == '\0')
            return TRUE;
        length = strcspn(p, " ");
        if (i_has_word(words, p, length) == FALSE)
            return FALSE;
        p += length;
    }
}

static void i_emotion_describe(EmotionForm *form)
{
    char_t text[320];

    if (form->hover < form->count)
    {
        const CalEmotion *emotion = &cal_EMOTIONS[form->shown[form->hover]];

        bstd_sprintf(text, sizeof(text), "%s\n%s", emotion->name, emotion->meaning);
        label_text(form->name, text);
        view_tooltip(form->view, text);
        return;
    }
    if (form->count == 0)
        label_text(form->name, "Nothing found. Try another word.");
    else
        label_text(form->name, "Click a picture to add it.");
    view_tooltip(form->view, NULL);
}

static void i_emotion_list(EmotionForm *form)
{
    const real32_t cell = CAL_EMOTION_CELL * i_scale;
    uint32_t group = popup_get_selected(form->groups);
    uint32_t rows;
    uint32_t pass;
    uint32_t i;

    form->count = 0;
    form->hover = CAL_NO_ROW;
    if (form->search[strspn(form->search, " ")] != '\0')
    {
        for (pass = 0; pass < 2; pass += 1)
        {
            for (i = 0; i < CAL_EMOTIONS; i += 1)
            {
                char_t name[128];
                bool_t in_name;

                i_lower_text(cal_EMOTIONS[i].name, name, sizeof(name));
                in_name = i_emotion_matches(name, form->search);
                if ((pass == 0 && in_name == TRUE)
                    || (pass == 1 && in_name == FALSE
                        && i_emotion_matches(cal_EMOTIONS[i].words, form->search) == TRUE))
                    form->shown[form->count++] = i;
            }
        }
    }
    else if (group == 0 || group == UINT32_MAX)
    {
        for (i = 0; i < CAL_FAVOURITES; i += 1)
            form->shown[form->count++] = cal_FAVOURITES[i];
    }
    else
    {
        for (i = 0; i < CAL_EMOTIONS; i += 1)
        {
            if (cal_EMOTIONS[i].group == group - 1)
                form->shown[form->count++] = i;
        }
    }

    rows = (form->count + CAL_EMOTION_COLUMNS - 1) / CAL_EMOTION_COLUMNS;
    view_content_size(form->view, s2df(1, (real32_t)rows * cell), s2df(10, cell));
    view_scroll_y(form->view, 0);
    i_emotion_describe(form);
    view_update(form->view);
}

static uint32_t i_emotion_at(const EmotionForm *form, const real32_t x, const real32_t y)
{
    const real32_t cell = CAL_EMOTION_CELL * i_scale;
    uint32_t column;
    uint32_t index;

    if (x < 0 || y < 0)
        return CAL_NO_ROW;
    column = (uint32_t)(x / cell);
    if (column >= CAL_EMOTION_COLUMNS)
        return CAL_NO_ROW;
    index = (uint32_t)(y / cell) * CAL_EMOTION_COLUMNS + column;
    return index < form->count ? index : CAL_NO_ROW;
}

static void i_OnEmotionDraw(EmotionForm *form, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    const real32_t cell = CAL_EMOTION_CELL * i_scale;
    uint32_t i = p->y > 0 ? (uint32_t)(p->y / cell) * CAL_EMOTION_COLUMNS : 0;

    draw_fill_color(p->ctx, gui_view_color());
    draw_rect(p->ctx, ekFILL, p->x, p->y, p->width, p->height);
    draw_font(p->ctx, form->font);
    draw_text_align(p->ctx, ekCENTER, ekCENTER);
    for (; i < form->count; i += 1)
    {
        const CalEmotion *emotion = &cal_EMOTIONS[form->shown[i]];
        real32_t x = (real32_t)(i % CAL_EMOTION_COLUMNS) * cell;
        real32_t y = (real32_t)(i / CAL_EMOTION_COLUMNS) * cell;

        if (y > p->y + p->height)
            break;
        if (i == form->hover)
        {
            draw_fill_color(p->ctx, color_rgba(70, 130, 220, 90));
            draw_rect(p->ctx, ekFILL, x, y, cell, cell);
        }
        if (emotion->face == TRUE)
        {
            draw_fill_color(p->ctx, color_rgb(255, 210, 60));
            draw_circle(p->ctx, ekFILL, x + cell / 2, y + cell / 2,
                        CAL_EMOTION_SIZE * 0.6f * i_scale);
        }
        draw_text_color(p->ctx, color_rgb(emotion->color[0], emotion->color[1],
                                          emotion->color[2]));
        draw_text(p->ctx, emotion->text, x + cell / 2, y + cell / 2);
    }
}

static void i_emotion_hover(EmotionForm *form, const uint32_t index)
{
    if (index == form->hover)
        return;
    form->hover = index;
    i_emotion_describe(form);
    view_update(form->view);
}

static void i_OnEmotionMove(EmotionForm *form, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);

    i_emotion_hover(form, i_emotion_at(form, p->x, p->y));
}

static void i_OnEmotionExit(EmotionForm *form, Event *e)
{
    i_emotion_hover(form, CAL_NO_ROW);
    unref(e);
}

static void i_OnEmotionClick(EmotionForm *form, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    uint32_t index = i_emotion_at(form, p->x, p->y);

    if (p->button == ekGUI_MOUSE_LEFT && index < form->count)
    {
        form->picked = form->shown[index];
        window_stop_modal(form->window, 1);
    }
}

static void i_OnEmotionSearch(EmotionForm *form, Event *e)
{
    const EvText *p = event_params(e, EvText);

    i_lower_text(p->text, form->search, sizeof(form->search));
    i_emotion_list(form);
}

static void i_OnEmotionGroup(EmotionForm *form, Event *e)
{
    i_emotion_list(form);
    unref(e);
}

static void i_add_emotion(Chat *chat, const char_t *emotion)
{
    const char_t *current = edit_get_text(chat->input);
    char_t text[2048];
    size_t length = current != NULL ? strlen(current) : 0;
    bool_t space = length > 0 && (unsigned char)current[length - 1] > ' '
                           && (unsigned char)current[length - 1] < 0x80
                       ? TRUE : FALSE;

    if (length + strlen(emotion) + 2 > sizeof(text))
        return;
    bstd_sprintf(text, sizeof(text), "%s%s%s", current != NULL ? current : "",
                 space == TRUE ? " " : "", emotion);
    edit_text(chat->input, text);
}

static void i_OnChatEmotion(Chat *chat, Event *e)
{
    static const char_t *groups[] = {"Often used", "Smileys", "People and hands", "Animals and nature",
                                     "Food and drink", "Activities", "Travel and places",
                                     "Objects", "Symbols", "Flags"};
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 3);
    Layout *top = layout_create(2, 1);
    Panel *panel = panel_create();
    Edit *search = i_new_edit();
    const real32_t cell = CAL_EMOTION_CELL * i_scale;
    const real32_t width = cell * CAL_EMOTION_COLUMNS + 20;
    EmotionForm *form = heap_new0(EmotionForm);
    uint32_t i;

    form->window = window;
    form->view = view_custom(TRUE, TRUE);
    form->groups = popup_create();
    form->name = i_new_label();
    form->font = font_system(CAL_EMOTION_SIZE * i_scale, 0);
    form->hover = CAL_NO_ROW;
    form->picked = CAL_NO_ROW;

    window_title(window, "Emotions");
    edit_phtext(search, "Search: heart, party, cat, Herz...");
    edit_OnFilter(search, listener(form, i_OnEmotionSearch, EmotionForm));
    for (i = 0; i < 10; i += 1)
        popup_add_elem(form->groups, groups[i], NULL);
    popup_list_height(form->groups, 10);
    popup_selected(form->groups, 0);
    popup_OnSelect(form->groups, listener(form, i_OnEmotionGroup, EmotionForm));
    label_multiline(form->name, TRUE);
    label_width(form->name, width);
    view_size(form->view, s2df(width, cell * CAL_EMOTION_ROWS));
    view_scroll_visible(form->view, FALSE, TRUE);
    view_OnDraw(form->view, listener(form, i_OnEmotionDraw, EmotionForm));
    view_OnMove(form->view, listener(form, i_OnEmotionMove, EmotionForm));
    view_OnExit(form->view, listener(form, i_OnEmotionExit, EmotionForm));
    view_OnClick(form->view, listener(form, i_OnEmotionClick, EmotionForm));

    layout_edit(top, search, 0, 0);
    layout_popup(top, form->groups, 1, 0);
    layout_hexpand(top, 0);
    layout_hmargin(top, 0, 6);
    layout_layout(layout, top, 0, 0);
    layout_view(layout, form->view, 0, 1);
    layout_label(layout, form->name, 0, 2);
    layout_halign(layout, 0, 2, ekJUSTIFY);
    layout_vsize(layout, 2, 56 * i_scale);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_margin(layout, 10);
    panel_layout(panel, layout);
    window_panel(window, panel);
    i_emotion_list(form);
    window_focus(window, guicontrol(search));

    window_modal(window, chat->window);
    window_destroy(&window);
    font_destroy(&form->font);

    if (form->picked < CAL_EMOTIONS)
        i_add_emotion(chat, cal_EMOTIONS[form->picked].text);
    heap_delete(&form, EmotionForm);
    window_focus(chat->window, guicontrol(chat->input));
    edit_select(chat->input, -1, -1);
    unref(e);
}

static void i_OnChatSend(Chat *chat, Event *e)
{
    const char_t *text = edit_get_text(chat->input);
    uint32_t index = i_chat_index(chat->app, chat);

    if (index >= PHIRAP_MAX_BUDDIES)
    {
        i_set_status(chat->app, "That buddy is no longer available.");
        unref(e);
        return;
    }

    if (text != NULL && text[0] != '\0')
    {
        if (cal_backend_send(chat->app->backend, index, text) == TRUE)
        {
            edit_text(chat->input, "");
            cal_backend_store(chat->app->backend);
            i_refresh_chat(chat);
            i_set_status(chat->app, "Message sent");
        }
        else
        {
            uint32_t account = cal_backend_buddy_account(chat->app->backend, index);

            if (cal_backend_account_link(chat->app->backend, account) != ekCAL_LINK_ONLINE)
                i_set_status(chat->app, "Not sent: this account is not connected.");
            else if (cal_backend_buddy_status(chat->app->backend, index) == ekCAL_OFFLINE)
                i_set_status(chat->app, "Not sent: this buddy is offline.");
            else
                i_set_status(chat->app, "Message could not be sent.");
        }
    }

    i_focus_input(chat->app, chat);
    unref(e);
}

static void i_OnChatClose(Chat *chat, Event *e)
{
    i_remove_chat(chat->app, chat);
    unref(e);
}

static V2Df i_chat_origin(const App *app)
{
    V2Df origin = window_get_origin(app->window);
    S2Df size = window_get_size(app->window);
    uint32_t open = 0;
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] != NULL)
            open += 1;
    }
    origin.x += size.width + 8 + (real32_t)(open % 8) * 30;
    origin.y += (real32_t)(open % 8) * 30;
    return origin;
}

static void i_open_chat(App *app, const uint32_t index)
{
    Font *font;
    Chat *chat;
    Panel *panel;
    Layout *layout;
    Layout *toolbar;
    Layout *bottom;
    Button *emotion;
    Button *send;
    char_t title[320];
    const CalAccount *account;
    uint32_t slot = CAL_MAX_CHATS;
    uint32_t i;
    const CalBuddy *buddy = cal_backend_buddy(app->backend, index);

    if (buddy == NULL)
        return;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Window *window;
        V2Df origin;

        if (app->chats[i] == NULL)
        {
            if (slot == CAL_MAX_CHATS)
                slot = i;
            continue;
        }
        if (i_chat_index(app, app->chats[i]) != index)
            continue;
        window = app->chats[i]->window;
        origin = window_get_origin(window);
        window_hide(window);
        window_show(window);
        if (origin.x != 0 || origin.y != 0)
            window_origin(window, origin);
        i_focus_input(app, app->chats[i]);
        return;
    }
    if (slot == CAL_MAX_CHATS)
    {
        i_set_status(app, "Too many open chats. Close one first.");
        return;
    }

    chat = heap_new0(Chat);
    chat->app = app;
    chat->index = index;
    chat->account = buddy->account;
    bstd_sprintf(chat->handle, sizeof(chat->handle), "%s", buddy->handle);
    chat->window = window_create(ekWINDOW_STDRES);
    chat->header = view_create();
    view_size(chat->header, s2df(760 * i_scale, (real32_t)i_row_height() + 8));
    view_OnDraw(chat->header, listener(chat, i_OnChatHeader, Chat));
    chat->text = i_new_textview();
    chat->input = i_new_multiline();
    emotion = i_new_button();
    send = i_new_button();

    account = cal_backend_account(app->backend, cal_backend_buddy_account(app->backend, index));
    bstd_sprintf(title, sizeof(title), "%s - %s",
                 buddy->name[0] != '\0' ? buddy->name : buddy->handle,
                 i_protocol_name(account != NULL ? account->protocol : NULL));
    window_title(chat->window, title);
    window_origin(chat->window, i_chat_origin(app));
    window_OnClose(chat->window, listener(chat, i_OnChatClose, Chat));

    textview_size(chat->text, s2df(760 * i_scale, 280 * i_scale));
    font = i_large_font();
    textview_fsize(chat->text, i_large_size());
    textview_editable(chat->text, FALSE);
    textview_wrap(chat->text, TRUE);
    edit_font(chat->input, font);
    button_font(emotion, font);
    font_destroy(&font);
    edit_height(chat->input, 110 * i_scale);
    edit_phtext(chat->input, "Type a message");
    button_text(emotion, "🙂 Emotions");
    button_width(emotion, 150 * i_scale);
    button_OnClick(emotion, listener(chat, i_OnChatEmotion, Chat));
    button_text(send, "Send");
    button_width(send, 80 * i_scale);
    button_OnClick(send, listener(chat, i_OnChatSend, Chat));

    layout = layout_create(1, 4);
    toolbar = layout_create(1, 1);
    bottom = layout_create(2, 1);
    layout_view(layout, chat->header, 0, 0);
    layout_textview(layout, chat->text, 0, 1);
    layout_layout(layout, toolbar, 0, 2);
    layout_layout(layout, bottom, 0, 3);
    layout_vmargin(layout, 0, 6);
    layout_button(toolbar, emotion, 0, 0);
    layout_halign(toolbar, 0, 0, ekLEFT);
    layout_hexpand(toolbar, 0);
    layout_edit(bottom, chat->input, 0, 0);
    layout_button(bottom, send, 1, 0);
    layout_hexpand(bottom, 0);
    layout_valign(bottom, 0, 0, ekTOP);
    layout_valign(bottom, 1, 0, ekTOP);
    layout_hmargin(bottom, 0, 6);
    layout_hexpand(layout, 0);
    layout_vexpand(layout, 1);
    layout_margin(layout, 12);

    panel = panel_create();
    panel_layout(panel, i_layout_with_log(app, chat->window, layout, 760));
    window_panel(chat->window, panel);
    window_defbutton(chat->window, send);
    i_window_size(chat->window, 880, 620);

    app->chats[slot] = chat;
    i_refresh_chat(chat);
    window_show(chat->window);
    i_focus_input(app, chat);
}

static void i_OnListClick(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    uint32_t row = i_list_row(app, p->y);

    if (p->button == ekGUI_MOUSE_LEFT && row != CAL_NO_ROW)
    {
        app->selected = row;
        view_update(app->list);
        i_open_chat(app, app->rows[row]);
    }
}

static void i_OnListKey(App *app, Event *e)
{
    const EvKey *p = event_params(e, EvKey);
    uint32_t row = app->selected;
    V2Df pos;
    S2Df size;
    real32_t top;
    real32_t height;

    if (app->nrows == 0)
        return;
    switch (p->key)
    {
    case ekKEY_UP:
        row = row == CAL_NO_ROW || row == 0 ? 0 : row - 1;
        break;
    case ekKEY_DOWN:
        row = row == CAL_NO_ROW ? 0 : row + 1;
        if (row >= app->nrows)
            row = app->nrows - 1;
        break;
    case ekKEY_HOME:
        row = 0;
        break;
    case ekKEY_END:
        row = app->nrows - 1;
        break;
    case ekKEY_RETURN:
    case ekKEY_NUMRET:
        if (row < app->nrows)
            i_open_chat(app, app->rows[row]);
        return;
    default:
        return;
    }

    app->selected = row;
    height = (real32_t)i_row_height();
    top = (real32_t)row * height;
    view_viewport(app->list, &pos, &size);
    if (top < pos.y)
        view_scroll_y(app->list, top);
    else if (top + height > pos.y + size.height)
        view_scroll_y(app->list, top + height - size.height);
    view_update(app->list);
}

static void i_OnFilterChange(App *app, Event *e)
{
    const EvText *p = event_params(e, EvText);

    bstd_sprintf(app->search, sizeof(app->search), "%s", p->text != NULL ? p->text : "");
    i_rebuild_rows(app);
    app->selected = CAL_NO_ROW;
    i_refresh_table(app);
}

static void i_OnMessage(App *app, Event *e)
{
    uint32_t row = app->selected;

    if (app->nrows == 0)
        i_set_status(app, "Your buddy list is empty.");
    else if (row < app->nrows)
        i_open_chat(app, app->rows[row]);
    else
        i_set_status(app, "Click a buddy to start a chat.");

    unref(e);
}

static uint32_t i_protocol_index(const char_t *protocol)
{
    uint32_t i;

    if (protocol == NULL)
        return 0;
    for (i = 0; protocol[i] != '\0'; i += 1)
    {
        if (tolower((unsigned char)protocol[i]) != "telegram"[i])
            return 0;
    }
    return i == 8 ? 1 : 0;
}

static const char_t *i_protocol_name(const char_t *protocol)
{
    return i_protocol_index(protocol) == 1 ? "Telegram" : "XMPP";
}

static void i_OnTest(Account *form, Event *e)
{
    const char_t *jid = edit_get_text(form->jid);
    const char_t *password = edit_get_text(form->password);
    const char_t *server = edit_get_text(form->server);
    char_t line[320];
    char_t identity[96];

    if (jid == NULL || jid[0] == '\0' || password == NULL || password[0] == '\0')
    {
        label_text(form->result, "Enter your chat address and password first.");
    }
    else if (cal_backend_xmpp_available() == FALSE)
    {
        label_text(form->result, "XMPP support is not available in this build.");
        i_account_log(form, "XMPP support is not available in this build.");
    }
    else
    {
        i_mask_identity(jid, identity, sizeof(identity));
        bstd_sprintf(line, sizeof(line), "Testing XMPP connection: %s, server %s", identity,
                     server != NULL && server[0] != '\0' ? server : "(default)");
        i_account_log(form, line);
        if (cal_backend_test_connection(jid, password, server) == TRUE)
        {
            label_text(form->result, "Connected.");
            i_account_log(form, "Test: connected.");
        }
        else
        {
            label_text(form->result, "Could not connect. Check the address, the password and your internet connection.");
            i_account_log(form, "Test: connection failed or timed out.");
        }
    }

    unref(e);
}

static void i_accounts_changed(App *app)
{
    uint32_t i;

    app->links = i_links(app);
    i_close_lost_chats(app);
    i_rebuild_rows(app);
    i_refresh_table(app);
    i_refresh_accounts_menu(app);
    i_show_status(app, app->status_note);
    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] != NULL)
            view_update(app->chats[i]->header);
    }
}

static bool_t i_connect_account(App *app, const uint32_t index)
{
    bool_t started = cal_backend_account_connect(app->backend, index);
    char_t label[96];
    char_t text[256];

    i_account_label(app, index, TRUE, label, sizeof(label));
    bstd_sprintf(text, sizeof(text), "%s: %s", label,
                 started == TRUE ? "connecting" : cal_backend_account_note(app->backend, index));
    i_set_status(app, text);
    i_accounts_changed(app);
    return started;
}

static void i_toggle_account(App *app, const uint32_t index)
{
    char_t label[96];
    char_t text[128];

    if (cal_backend_account_link(app->backend, index) != ekCAL_LINK_ONLINE)
    {
        i_connect_account(app, index);
        return;
    }
    cal_backend_account_disconnect(app->backend, index);
    i_account_label(app, index, TRUE, label, sizeof(label));
    bstd_sprintf(text, sizeof(text), "%s: switched off", label);
    i_set_status(app, text);
    i_accounts_changed(app);
}

static void i_OnAccountOk(Account *form, Event *e)
{
    const char_t *name_text = edit_get_text(form->name);
    const char_t *text = edit_get_text(form->status);
    const char_t *jid_text = edit_get_text(form->jid);
    const char_t *password_text = edit_get_text(form->password);
    const char_t *server_text = form->server != NULL ? edit_get_text(form->server) : "";
    CalAccount account;
    char_t name[64];
    char_t jid[128];
    char_t password[128];
    char_t server[128];
    uint32_t index = form->account;
    bool_t auto_connect = button_get_state(form->auto_connect) == ekGUI_ON;
    App *app = form->app;
    char_t line[320];
    char_t identity[96];

    bstd_sprintf(name, sizeof(name), "%s", name_text != NULL ? name_text : "");
    bstd_sprintf(jid, sizeof(jid), "%s", jid_text != NULL ? jid_text : "");
    bstd_sprintf(password, sizeof(password), "%s", password_text != NULL ? password_text : "");
    bstd_sprintf(server, sizeof(server), "%s", server_text != NULL ? server_text : "");

    if (name[0] == '\0')
        bstd_sprintf(name, sizeof(name), "%s", form->protocol);

    i_account_log(form, "=== Save clicked ===");
    bstd_sprintf(line, sizeof(line), "Account name: %s", name);
    i_account_log(form, line);
    bstd_sprintf(line, sizeof(line), "Protocol: %s", form->protocol);
    i_account_log(form, line);
    i_mask_identity(jid, identity, sizeof(identity));
    bstd_sprintf(line, sizeof(line), "Address: %s", identity);
    i_account_log(form, line);
    bstd_sprintf(line, sizeof(line), "Auto-connect: %s",
                 auto_connect == TRUE ? "yes" : "no");
    i_account_log(form, line);

    if (jid[0] == '\0' || password[0] == '\0')
    {
        label_text(form->result, "Enter your chat address and password first.");
        unref(e);
        return;
    }

    memset(&account, 0, sizeof(account));
    bstd_sprintf(account.name, sizeof(account.name), "%s", name);
    bstd_sprintf(account.protocol, sizeof(account.protocol), "%s", form->protocol);
    bstd_sprintf(account.jid, sizeof(account.jid), "%s", jid);
    bstd_sprintf(account.password, sizeof(account.password), "%s", password);
    bstd_sprintf(account.server, sizeof(account.server), "%s", server);
    account.auto_connect = auto_connect;

    if (index == PHIRAP_MAX_ACCOUNTS)
        index = cal_backend_account_add(app->backend, &account);
    else if (cal_backend_account_update(app->backend, index, &account) == FALSE)
        index = PHIRAP_MAX_ACCOUNTS;
    if (index == PHIRAP_MAX_ACCOUNTS)
    {
        label_text(form->result, "Could not save the account.");
        i_account_log(form, "Could not write account.json.");
        unref(e);
        return;
    }
    i_account_log(form, "Account saved.");
    cal_backend_set_status(app->backend, cal_backend_status(app->backend), text);
    i_connect_account(app, index);
    form->accepted = TRUE;
    window_stop_modal(form->window, 1);
    unref(e);
}

static void i_OnAccountCancel(Account *form, Event *e)
{
    form->accepted = FALSE;
    window_stop_modal(form->window, 0);
    unref(e);
}

static bool_t i_open_xmpp_form(App *app, Window *parent, const uint32_t account)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(2, 9);
    Layout *buttons = layout_create(3, 1);
    Label *name_label = i_new_label();
    Label *jid_label = i_new_label();
    Label *password_label = i_new_label();
    Label *server_label = i_new_label();
    Label *status_label = i_new_label();
    Label *result_label = i_new_label();
    Label *result = i_new_label();
    Edit *name = i_new_edit();
    Edit *jid = i_new_edit();
    Edit *password = i_new_edit();
    Edit *server = i_new_edit();
    Edit *status = i_new_edit();
    Button *auto_connect = i_new_check();
    Button *test = i_new_button();
    Button *save = i_new_button();
    Button *cancel = i_new_button();
    Panel *panel = panel_create();
    const CalAccount *source = cal_backend_account(app->backend, account);
    bool_t is_new = source == NULL ? TRUE : FALSE;
    CalAccount copy;
    uint32_t i;
    Account form;

    form.app = app;
    form.window = window;
    form.protocol = "XMPP";
    form.name = name;
    form.jid = jid;
    form.password = password;
    form.server = server;
    form.status = status;
    form.auto_connect = auto_connect;
    form.result = result;
    form.account = is_new == TRUE ? PHIRAP_MAX_ACCOUNTS : account;
    form.accepted = FALSE;

    memset(&copy, 0, sizeof(copy));
    if (source != NULL)
        copy = *source;
    if (copy.name[0] == '\0')
        bstd_sprintf(copy.name, sizeof(copy.name), "%s", "XMPP");

    window_title(window, is_new == TRUE ? "Add XMPP account" : "Edit XMPP account");
    label_text(name_label, "Account name:");
    label_text(jid_label, "Chat address:");
    label_text(password_label, "Password:");
    label_text(server_label, "Server (optional):");
    label_text(status_label, "Status:");
    label_text(result_label, "Result:");
    label_text(result, "Not tested");
    label_multiline(result, TRUE);
    label_width(result, 320 * i_scale);
    edit_text(name, copy.name);
    edit_text(jid, copy.jid);
    edit_text(password, copy.password);
    edit_text(server, copy.server);
    edit_text(status, cal_backend_status_text(app->backend));
    edit_phtext(jid, "name@server.com");
    edit_passmode(password, TRUE);
    button_state(auto_connect, is_new == TRUE || copy.auto_connect == TRUE ? ekGUI_ON : ekGUI_OFF);
    edit_width(name, 320 * i_scale);
    edit_width(jid, 320 * i_scale);
    edit_width(password, 320 * i_scale);
    edit_width(server, 320 * i_scale);
    edit_width(status, 320 * i_scale);
    button_text(auto_connect, "Connect automatically on startup");
    button_text(test, "Test Connection");
    button_text(save, "Save");
    button_text(cancel, "Cancel");
    button_OnClick(test, listener(&form, i_OnTest, Account));
    button_OnClick(save, listener(&form, i_OnAccountOk, Account));
    button_OnClick(cancel, listener(&form, i_OnAccountCancel, Account));

    layout_label(layout, name_label, 0, 0);
    layout_edit(layout, name, 1, 0);
    layout_label(layout, jid_label, 0, 1);
    layout_edit(layout, jid, 1, 1);
    layout_label(layout, password_label, 0, 2);
    layout_edit(layout, password, 1, 2);
    layout_label(layout, server_label, 0, 3);
    layout_edit(layout, server, 1, 3);
    layout_label(layout, status_label, 0, 4);
    layout_edit(layout, status, 1, 4);
    layout_label(layout, result_label, 0, 5);
    layout_label(layout, result, 1, 5);
    layout_button(layout, auto_connect, 1, 6);
    layout_layout(layout, buttons, 1, 7);
    layout_button(buttons, test, 0, 0);
    layout_button(buttons, save, 1, 0);
    layout_button(buttons, cancel, 2, 0);
    layout_hexpand(buttons, 0);
    layout_halign(buttons, 0, 0, ekLEFT);
    layout_hmargin(buttons, 0, 6);
    layout_hmargin(buttons, 1, 6);
    for (i = 0; i < 8; i += 1)
        layout_vmargin(layout, i, 8);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 500));
    window_panel(window, panel);
    i_window_size(window, 560, 440 + i_log_height(app));
    window_defbutton(window, save);
    window_modal(window, parent != NULL ? parent : app->window);
    i_release_log(app, window);
    window_destroy(&window);

    return form.accepted;
}

static void i_refresh_accounts_menu(App *app)
{
    uint32_t count = cal_backend_account_count(app->backend);
    uint32_t i;

    for (i = 0; i < PHIRAP_MAX_ACCOUNTS; i += 1)
    {
        MenuItem *item = app->account_items[i];

        if (item == NULL)
            continue;
        if (i < count)
        {
            char_t text[128];

            i_account_label(app, i, FALSE, text, sizeof(text));
            menuitem_text(item, text);
            menuitem_state(item, cal_backend_account_link(app->backend, i) == ekCAL_LINK_ONLINE
                                     ? ekGUI_ON : ekGUI_OFF);
        }
        menuitem_visible(item, i < count ? TRUE : FALSE);
    }
}

static void i_OnAccountItem(App *app, Event *e)
{
    const MenuItem *sender = event_sender(e, MenuItem);
    uint32_t count = cal_backend_account_count(app->backend);
    uint32_t i;

    for (i = 0; i < count; i += 1)
    {
        if (app->account_items[i] == sender)
        {
            i_toggle_account(app, i);
            break;
        }
    }
    unref(e);
}

static bool_t i_telegram_identity(const char_t *text, char_t *out, const uint32_t size)
{
    uint32_t n = 0;
    uint32_t digits = 0;
    const char_t *p = text;

    if (text == NULL || size < 2)
        return FALSE;
    while (*p == ' ')
        p += 1;
    if (strchr(p, ':') != NULL)
    {
        while (*p != '\0' && *p != ' ' && n + 1 < size)
            out[n++] = *p++;
        out[n] = '\0';
        return out[0] >= '0' && out[0] <= '9' ? TRUE : FALSE;
    }

    out[n++] = '+';
    if (*p == '+')
        p += 1;
    else if (p[0] == '0' && p[1] == '0')
        p += 2;
    if (*p == '0')
        return FALSE;
    for (; *p != '\0'; p += 1)
    {
        if (*p >= '0' && *p <= '9')
        {
            if (n + 1 >= size)
                return FALSE;
            out[n++] = *p;
            digits += 1;
        }
        else if (*p != ' ' && *p != '-' && *p != '(' && *p != ')' && *p != '.' && *p != '/')
        {
            return FALSE;
        }
    }
    out[n] = '\0';
    return digits >= 7 && digits <= 15 ? TRUE : FALSE;
}

static void i_login_show(TelegramLogin *form, const cal_login_state_t state, const char_t *note)
{
    cal_login_state_t before = form->shown;

    form->shown = state;
    bstd_sprintf(form->note, sizeof(form->note), "%s", note);
    label_text(form->info, note);
    if (state == ekCAL_LOGIN_WAITING)
    {
        button_text(form->next, "Please wait...");
        return;
    }

    button_text(form->next, state == ekCAL_LOGIN_CODE || state == ekCAL_LOGIN_PASSWORD
                                ? "Log In" : "Next");
    layout_show_row(form->layout, 1, state != ekCAL_LOGIN_CODE && state != ekCAL_LOGIN_PASSWORD);
    layout_show_row(form->layout, 2, state == ekCAL_LOGIN_CODE);
    layout_show_row(form->layout, 3, state == ekCAL_LOGIN_PASSWORD);
    if (before != state)
        layout_update(form->layout);

    if (state == ekCAL_LOGIN_CODE)
    {
        edit_text(form->code, "");
        window_focus(form->window, guicontrol(form->code));
    }
    else if (state == ekCAL_LOGIN_PASSWORD)
    {
        edit_text(form->password, "");
        window_focus(form->window, guicontrol(form->password));
    }
}

static void i_login_poll(TelegramLogin *form)
{
    cal_login_state_t state;
    char_t note[256];

    if (form->login == NULL || form->accepted == TRUE)
        return;
    state = cal_backend_login_state(form->login, note, sizeof(note));
    if (state == form->shown && strcmp(note, form->note) == 0)
        return;

    i_log(form->app, note);
    i_login_show(form, state, note);
    if (state == ekCAL_LOGIN_READY)
    {
        cal_backend_login_close(&form->login);
        form->accepted = TRUE;
        window_stop_modal(form->window, 1);
    }
    else if (state == ekCAL_LOGIN_FAILED)
    {
        cal_backend_login_close(&form->login);
    }
}

static void i_OnLoginNext(TelegramLogin *form, Event *e)
{
    unref(e);
    if (form->accepted == TRUE || form->shown == ekCAL_LOGIN_WAITING)
        return;

    if (form->shown == ekCAL_LOGIN_CODE)
    {
        const char_t *text = edit_get_text(form->code);
        char_t code[32];
        uint32_t n = 0;

        for (; text != NULL && *text != '\0' && n + 1 < sizeof(code); text += 1)
        {
            if (*text != ' ' && *text != '-')
                code[n++] = *text;
        }
        code[n] = '\0';
        if (cal_backend_login_send(form->login, code) == FALSE)
            label_text(form->info, "Please enter the code Telegram sent you.");
        else
            i_login_show(form, ekCAL_LOGIN_WAITING, "Checking...");
        return;
    }

    if (form->shown == ekCAL_LOGIN_PASSWORD)
    {
        if (cal_backend_login_send(form->login, edit_get_text(form->password)) == FALSE)
            label_text(form->info, "Please enter your Telegram password.");
        else
            i_login_show(form, ekCAL_LOGIN_WAITING, "Checking...");
        return;
    }

    if (form->fixed == FALSE
        && i_telegram_identity(edit_get_text(form->phone), form->identity,
                               sizeof(form->identity)) == FALSE)
    {
        label_text(form->info, "Please enter your number with the country code and without the first 0, like +66 81 234 5678.");
        return;
    }

    form->started = TRUE;
    form->login = cal_backend_login_start(form->app->backend, form->identity);
    if (form->login == NULL)
        i_login_show(form, ekCAL_LOGIN_FAILED, "Could not start the Telegram login.");
    else
        i_login_show(form, ekCAL_LOGIN_WAITING, "Contacting Telegram...");
}

static void i_OnLoginCancel(TelegramLogin *form, Event *e)
{
    window_stop_modal(form->window, 0);
    unref(e);
}

static void i_save_telegram_account(App *app, const char_t *identity)
{
    CalAccount account;
    uint32_t count = cal_backend_account_count(app->backend);
    uint32_t index;

    for (index = 0; index < count; index += 1)
    {
        const CalAccount *saved = cal_backend_account(app->backend, index);

        if (i_protocol_index(saved->protocol) == 1 && strcmp(saved->jid, identity) == 0)
        {
            account = *saved;
            account.password[0] = '\0';
            cal_backend_account_update(app->backend, index, &account);
            i_connect_account(app, index);
            return;
        }
    }

    memset(&account, 0, sizeof(account));
    bstd_sprintf(account.name, sizeof(account.name), "%s",
                 strchr(identity, ':') != NULL ? "Telegram bot" : identity);
    bstd_sprintf(account.protocol, sizeof(account.protocol), "%s", "Telegram");
    bstd_sprintf(account.jid, sizeof(account.jid), "%s", identity);
    account.auto_connect = TRUE;
    index = cal_backend_account_add(app->backend, &account);
    if (index != PHIRAP_MAX_ACCOUNTS)
        i_connect_account(app, index);
    else
        i_set_status(app, "Logged in, but the account could not be saved.");
}

static bool_t i_telegram_login(App *app, Window *parent, const uint32_t index)
{
    const CalAccount *account = cal_backend_account(app->backend, index);
    Window *window;
    Layout *layout;
    Layout *buttons;
    Label *phone_label;
    Label *code_label;
    Label *password_label;
    Button *cancel;
    Panel *panel;
    TelegramLogin form;

    if (cal_backend_telegram_available() == FALSE)
    {
        i_set_status(app, "Telegram support is not available in this build.");
        return FALSE;
    }
    if (cal_backend_telegram_configured() == FALSE)
    {
        i_set_status(app, "This build has no Telegram app key (telegram-app.json).");
        return FALSE;
    }

    window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    layout = layout_create(2, 5);
    buttons = layout_create(2, 1);
    phone_label = i_new_label();
    code_label = i_new_label();
    password_label = i_new_label();
    cancel = i_new_button();
    panel = panel_create();

    memset(&form, 0, sizeof(form));
    form.app = app;
    form.window = window;
    form.layout = layout;
    form.info = i_new_label();
    form.phone = i_new_edit();
    form.code = i_new_edit();
    form.password = i_new_edit();
    form.next = i_new_button();
    form.shown = ekCAL_LOGIN_IDLE;

    window_title(window, "Log in to Telegram");
    label_multiline(form.info, TRUE);
    label_width(form.info, 340 * i_scale);
    label_text(phone_label, "Phone number:");
    label_text(code_label, "Login code:");
    label_text(password_label, "Password:");
    edit_width(form.phone, 340 * i_scale);
    edit_width(form.code, 340 * i_scale);
    edit_width(form.password, 340 * i_scale);
    edit_phtext(form.phone, "+66 81 234 5678");
    edit_phtext(form.code, "12345");
    edit_passmode(form.password, TRUE);
    if (account != NULL)
    {
        form.fixed = TRUE;
        bstd_sprintf(form.identity, sizeof(form.identity), "%s", account->jid);
        edit_text(form.phone, strchr(account->jid, ':') != NULL ? "(bot)" : account->jid);
        edit_editable(form.phone, FALSE);
    }
    button_text(cancel, "Cancel");
    button_width(form.next, 130 * i_scale);
    button_width(cancel, 90 * i_scale);
    button_OnClick(form.next, listener(&form, i_OnLoginNext, TelegramLogin));
    button_OnClick(cancel, listener(&form, i_OnLoginCancel, TelegramLogin));

    layout_label(layout, form.info, 1, 0);
    layout_label(layout, phone_label, 0, 1);
    layout_edit(layout, form.phone, 1, 1);
    layout_label(layout, code_label, 0, 2);
    layout_edit(layout, form.code, 1, 2);
    layout_label(layout, password_label, 0, 3);
    layout_edit(layout, form.password, 1, 3);
    layout_button(buttons, form.next, 0, 0);
    layout_button(buttons, cancel, 1, 0);
    layout_hmargin(buttons, 0, 6);
    layout_layout(layout, buttons, 1, 4);
    layout_halign(layout, 1, 0, ekJUSTIFY);
    layout_halign(layout, 1, 4, ekRIGHT);
    layout_vsize(layout, 0, 64 * i_scale);
    layout_hsize(layout, 0, 110 * i_scale);
    layout_hmargin(layout, 0, 8);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 3, 12);
    layout_margin(layout, 14);

    i_login_show(&form, ekCAL_LOGIN_IDLE, account != NULL
                     ? "Click Next to log in again."
                     : "Enter your phone number with the country code. Telegram then sends you a code.");
    panel_layout(panel, i_layout_with_log(app, window, layout, 460));
    window_panel(window, panel);
    window_defbutton(window, form.next);
    i_log(app, "Telegram login opened.");

    app->login_form = &form;
    window_modal(window, parent != NULL ? parent : app->window);
    app->login_form = NULL;
    i_release_log(app, window);
    window_destroy(&window);
    cal_backend_login_close(&form.login);

    if (form.accepted == TRUE)
    {
        i_save_telegram_account(app, form.identity);
    }
    else
    {
        i_log(app, "Telegram login cancelled.");
        if (form.started == TRUE)
        {
            cal_backend_login_resume(app->backend);
            i_accounts_changed(app);
        }
    }
    return form.accepted;
}

static void i_OnTelegramEditSave(TelegramEdit *form, Event *e)
{
    App *app = form->app;
    const char_t *name = edit_get_text(form->name);
    CalAccount account = *cal_backend_account(app->backend, form->account);

    if (name != NULL && name[0] != '\0')
        bstd_sprintf(account.name, sizeof(account.name), "%s", name);
    account.auto_connect = button_get_state(form->auto_connect) == ekGUI_ON ? TRUE : FALSE;
    if (cal_backend_account_update(app->backend, form->account, &account) == FALSE)
    {
        label_text(form->result, "Could not save the account.");
        unref(e);
        return;
    }
    cal_backend_store(app->backend);
    i_accounts_changed(app);
    i_log(app, "Account saved.");
    form->accepted = TRUE;
    window_stop_modal(form->window, 1);
    unref(e);
}

static void i_OnTelegramEditLogin(TelegramEdit *form, Event *e)
{
    form->login_again = TRUE;
    window_stop_modal(form->window, 1);
    unref(e);
}

static void i_OnTelegramEditCancel(TelegramEdit *form, Event *e)
{
    window_stop_modal(form->window, 0);
    unref(e);
}

static bool_t i_edit_telegram(App *app, Window *parent, const uint32_t index)
{
    const CalAccount *account = cal_backend_account(app->backend, index);
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(2, 4);
    Layout *buttons = layout_create(3, 1);
    Label *name_label = i_new_label();
    Button *login = i_new_button();
    Button *save = i_new_button();
    Button *cancel = i_new_button();
    Panel *panel = panel_create();
    TelegramEdit form;

    memset(&form, 0, sizeof(form));
    form.app = app;
    form.window = window;
    form.account = index;
    form.name = i_new_edit();
    form.auto_connect = i_new_check();
    form.result = i_new_label();

    window_title(window, "Edit Telegram account");
    label_text(name_label, "Name:");
    edit_text(form.name, account->name);
    edit_width(form.name, 340 * i_scale);
    button_text(form.auto_connect, "Connect automatically on startup");
    button_state(form.auto_connect, account->auto_connect == TRUE ? ekGUI_ON : ekGUI_OFF);
    label_text(form.result, "");
    button_text(login, "Log In Again...");
    button_text(save, "Save");
    button_text(cancel, "Cancel");
    button_OnClick(login, listener(&form, i_OnTelegramEditLogin, TelegramEdit));
    button_OnClick(save, listener(&form, i_OnTelegramEditSave, TelegramEdit));
    button_OnClick(cancel, listener(&form, i_OnTelegramEditCancel, TelegramEdit));

    layout_label(layout, name_label, 0, 0);
    layout_edit(layout, form.name, 1, 0);
    layout_button(layout, form.auto_connect, 1, 1);
    layout_label(layout, form.result, 1, 2);
    layout_halign(layout, 1, 2, ekJUSTIFY);
    layout_button(buttons, login, 0, 0);
    layout_button(buttons, save, 1, 0);
    layout_button(buttons, cancel, 2, 0);
    layout_hmargin(buttons, 0, 6);
    layout_hmargin(buttons, 1, 6);
    layout_layout(layout, buttons, 1, 3);
    layout_hmargin(layout, 0, 8);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_vmargin(layout, 2, 8);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 420));
    window_panel(window, panel);
    window_defbutton(window, save);
    window_modal(window, parent != NULL ? parent : app->window);
    i_release_log(app, window);
    window_destroy(&window);

    if (form.login_again == TRUE)
        return i_telegram_login(app, parent, index);
    return form.accepted;
}

static void i_OnProtocolChoice(ProtocolForm *form, Event *e)
{
    const Button *sender = event_sender(e, Button);

    if (sender == form->telegram)
        form->protocol = "Telegram";
    else if (sender == form->xmpp)
        form->protocol = "XMPP";
    window_stop_modal(form->window, 1);
    unref(e);
}

static bool_t i_add_account(App *app, Window *parent)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(2, 4);
    Label *question = i_new_label();
    Label *telegram_text = i_new_label();
    Label *xmpp_text = i_new_label();
    Button *telegram = i_new_button();
    Button *xmpp = i_new_button();
    Button *cancel = i_new_button();
    Panel *panel = panel_create();
    ProtocolForm form;
    bool_t added = FALSE;

    form.window = window;
    form.telegram = telegram;
    form.xmpp = xmpp;
    form.protocol = NULL;

    window_title(window, "Add account");
    label_text(question, "Add:");
    label_text(telegram_text, "Log in with your phone number");
    label_text(xmpp_text, "Log in with your chat address, like name@server.com");
    button_text(telegram, "Telegram");
    button_text(xmpp, "XMPP");
    button_text(cancel, "Cancel");
    button_width(telegram, 110 * i_scale);
    button_width(xmpp, 110 * i_scale);
    button_OnClick(telegram, listener(&form, i_OnProtocolChoice, ProtocolForm));
    button_OnClick(xmpp, listener(&form, i_OnProtocolChoice, ProtocolForm));
    button_OnClick(cancel, listener(&form, i_OnProtocolChoice, ProtocolForm));

    layout_label(layout, question, 0, 0);
    layout_button(layout, telegram, 0, 1);
    layout_label(layout, telegram_text, 1, 1);
    layout_button(layout, xmpp, 0, 2);
    layout_label(layout, xmpp_text, 1, 2);
    layout_button(layout, cancel, 1, 3);
    layout_halign(layout, 1, 3, ekRIGHT);
    layout_hmargin(layout, 0, 10);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_vmargin(layout, 2, 14);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 440));
    window_panel(window, panel);
    window_modal(window, parent);
    i_release_log(app, window);
    window_destroy(&window);

    if (form.protocol != NULL)
    {
        if (i_protocol_index(form.protocol) == 1)
            added = i_telegram_login(app, parent, PHIRAP_MAX_ACCOUNTS);
        else
            added = i_open_xmpp_form(app, parent, PHIRAP_MAX_ACCOUNTS);
    }
    if (added == TRUE)
        i_accounts_changed(app);
    return added;
}

static void i_OnAddAccount(App *app, Event *e)
{
    i_add_account(app, app->window);
    unref(e);
}

static void i_manager_refresh(AccountManager *form)
{
    char_t text[200];

    form->count = cal_backend_account_count(form->app->backend);
    form->selected = PHIRAP_MAX_ACCOUNTS;
    tableview_deselect_all(form->table);
    tableview_update(form->table);
    bstd_sprintf(text, sizeof(text), "%u account(s) | Double-click a row to connect or disconnect",
                 (unsigned int)form->count);
    label_text(form->status, text);
}

static uint32_t i_manager_selected(const AccountManager *form)
{
    const ArrSt(uint32_t) *selected = tableview_selected(form->table);
    uint32_t row;

    if (form->selected < form->count)
        return form->selected;

    row = tableview_get_focus_row(form->table);
    if (row < form->count)
        return row;

    if (selected != NULL && arrst_size(selected, uint32_t) > 0)
    {
        row = *arrst_get_const(selected, 0, uint32_t);
        if (row < form->count)
            return row;
    }

    return PHIRAP_MAX_ACCOUNTS;
}

static void i_manager_focus_row(AccountManager *form, const uint32_t row)
{
    if (row >= form->count)
        return;

    form->selected = row;
    tableview_select(form->table, &row, 1);
    tableview_focus_row(form->table, row, ekCENTER);
    window_focus(form->window, guicontrol(form->table));
}

static void i_manager_activate(AccountManager *form, const uint32_t row)
{
    if (row >= form->count)
        return;
    i_toggle_account(form->app, row);
    i_manager_refresh(form);
}

static const char_t *i_link_text(const App *app, const uint32_t index)
{
    switch (cal_backend_account_link(app->backend, index))
    {
    case ekCAL_LINK_ONLINE:
        return "Connected";
    case ekCAL_LINK_CONNECTING:
        return cal_backend_account_note(app->backend, index);
    case ekCAL_LINK_OFF:
    default:
        return "Off";
    }
}

static void i_OnManagerTableData(AccountManager *form, Event *e)
{
    switch (event_type(e))
    {
    case ekGUI_EVENT_TBL_NROWS:
        *event_result(e, uint32_t) = form->count;
        break;

    case ekGUI_EVENT_TBL_CELL:
    {
        const EvTbPos *pos = event_params(e, EvTbPos);
        EvTbCell *cell = event_result(e, EvTbCell);

        cell->align = ekLEFT;
        cell->text = "";
        if (pos != NULL && pos->row < form->count)
        {
            const CalAccount *account = cal_backend_account(form->app->backend, pos->row);

            if (account == NULL)
                break;
            switch (pos->col)
            {
            case 0:
                cell->text = account->name;
                break;
            case 1:
                cell->text = i_protocol_name(account->protocol);
                break;
            case 2:
                cell->text = account->jid;
                break;
            case 3:
                cell->text = i_link_text(form->app, pos->row);
                break;
            case 4:
                cell->text = account->auto_connect == TRUE ? "Yes" : "No";
                break;
            default:
                break;
            }
        }
        break;
    }

    default:
        break;
    }
}

static void i_OnManagerSelect(AccountManager *form, Event *e)
{
    const EvTbSel *sel = event_params(e, EvTbSel);
    char_t text[160];

    if (sel != NULL && sel->sel != NULL && arrst_size(sel->sel, uint32_t) > 0)
    {
        uint32_t row = *arrst_get_const(sel->sel, 0, uint32_t);
        if (row < form->count)
        {
            form->selected = row;
            bstd_sprintf(text, sizeof(text), "Selected: %s | Double-click to connect or disconnect",
                         cal_backend_account(form->app->backend, row)->name);
            label_text(form->status, text);
        }
    }

    unref(e);
}

static void i_OnManagerRowClick(AccountManager *form, Event *e)
{
    static time_t last_click = 0;
    static uint32_t last_row = PHIRAP_MAX_ACCOUNTS;
    const EvTbRow *p = event_params(e, EvTbRow);
    char_t text[160];
    time_t now = time(NULL);

    if (p != NULL && p->row < form->count)
    {
        form->selected = p->row;
        bstd_sprintf(text, sizeof(text), "Selected: %s | Double-click to connect or disconnect",
                     cal_backend_account(form->app->backend, p->row)->name);
        label_text(form->status, text);
        if (last_row == p->row && now - last_click <= 1)
        {
            i_manager_activate(form, p->row);
            last_click = 0;
            last_row = PHIRAP_MAX_ACCOUNTS;
        }
        else
        {
            last_click = now;
            last_row = p->row;
        }
    }

    unref(e);
}

static void i_OnManagerAdd(AccountManager *form, Event *e)
{
    if (i_add_account(form->app, form->window) == TRUE)
        i_manager_refresh(form);
    unref(e);
}

static void i_OnManagerEdit(AccountManager *form, Event *e)
{
    uint32_t row = i_manager_selected(form);

    if (row == PHIRAP_MAX_ACCOUNTS)
    {
        label_text(form->status, "Select an account to edit.");
    }
    else
    {
        bool_t accepted;
        const CalAccount *account = cal_backend_account(form->app->backend, row);

        i_manager_focus_row(form, row);
        if (i_protocol_index(account->protocol) == 1)
            accepted = i_edit_telegram(form->app, form->window, row);
        else
            accepted = i_open_xmpp_form(form->app, form->window, row);
        if (accepted == TRUE)
            i_manager_refresh(form);
    }

    unref(e);
}

static void i_OnManagerDelete(AccountManager *form, Event *e)
{
    uint32_t row;

    label_text(form->status, "Deleting...");
    row = i_manager_selected(form);
    if (row == PHIRAP_MAX_ACCOUNTS && form->count == 1)
        row = 0;
    if (row == PHIRAP_MAX_ACCOUNTS)
    {
        label_text(form->status, "Select an account to delete.");
        unref(e);
        return;
    }
    else
    {
        char_t name[64];
        char_t text[96];

        i_manager_focus_row(form, row);
        bstd_sprintf(name, sizeof(name), "%s",
                     cal_backend_account(form->app->backend, row)->name);
        if (cal_backend_account_delete(form->app->backend, row) == FALSE)
        {
            label_text(form->status, "Could not delete account.");
            unref(e);
            return;
        }
        form->app->selected = CAL_NO_ROW;
        i_accounts_changed(form->app);
        i_manager_refresh(form);
        bstd_sprintf(text, sizeof(text), "Deleted %s.", name);
        label_text(form->status, text);
        i_set_status(form->app, "Account deleted");
    }

    unref(e);
}

static void i_OnManagerClose(AccountManager *form, Event *e)
{
    window_stop_modal(form->window, 0);
    unref(e);
}

static void i_OnManageAccounts(App *app, Event *e)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(4, 3);
    Layout *footer = layout_create(4, 1);
    TableView *table = i_new_table();
    Label *status = i_new_label();
    Button *add = i_new_button();
    Button *edit = i_new_button();
    Button *delete_button = i_new_button();
    Button *close = i_new_button();
    Panel *panel = panel_create();
    AccountManager form;

    form.app = app;
    form.window = window;
    form.table = table;
    form.status = status;
    form.count = 0;
    form.links = i_links(app);
    form.selected = PHIRAP_MAX_ACCOUNTS;

    window_title(window, "Manage accounts");
    tableview_OnData(table, listener(&form, i_OnManagerTableData, AccountManager));
    tableview_OnSelect(table, listener(&form, i_OnManagerSelect, AccountManager));
    tableview_OnRowClick(table, listener(&form, i_OnManagerRowClick, AccountManager));
    tableview_row_height(table, 26 * i_scale);
    tableview_header_resizable(table, TRUE);
    tableview_header_clickable(table, FALSE);
    tableview_multisel(table, FALSE, FALSE);
    tableview_add_column_text(table);
    tableview_header_title(table, 0, "Account");
    tableview_column_width(table, 0, 140 * i_scale);
    tableview_column_limits(table, 0, 80 * i_scale, 300 * i_scale);
    tableview_add_column_text(table);
    tableview_header_title(table, 1, "Protocol");
    tableview_column_width(table, 1, 90 * i_scale);
    tableview_column_limits(table, 1, 80 * i_scale, 180 * i_scale);
    tableview_add_column_text(table);
    tableview_header_title(table, 2, "Address");
    tableview_column_width(table, 2, 220 * i_scale);
    tableview_column_limits(table, 2, 120 * i_scale, 400 * i_scale);
    tableview_add_column_text(table);
    tableview_header_title(table, 3, "State");
    tableview_column_width(table, 3, 160 * i_scale);
    tableview_column_limits(table, 3, 100 * i_scale, 360 * i_scale);
    tableview_add_column_text(table);
    tableview_header_title(table, 4, "Auto-connect");
    tableview_column_width(table, 4, 120 * i_scale);
    tableview_column_limits(table, 4, 90 * i_scale, 180 * i_scale);
    tableview_size(table, s2df(750 * i_scale, 220 * i_scale));

    label_text(status, "");
    button_text(add, "Add Account...");
    button_text(edit, "Edit");
    button_text(delete_button, "Delete");
    button_text(close, "Close");
    button_width(add, 130 * i_scale);
    button_width(edit, 90 * i_scale);
    button_width(delete_button, 90 * i_scale);
    button_width(close, 90 * i_scale);
    button_OnClick(add, listener(&form, i_OnManagerAdd, AccountManager));
    button_OnClick(edit, listener(&form, i_OnManagerEdit, AccountManager));
    button_OnClick(delete_button, listener(&form, i_OnManagerDelete, AccountManager));
    button_OnClick(close, listener(&form, i_OnManagerClose, AccountManager));

    layout_tableview(layout, table, 0, 0);
    layout_label(layout, status, 0, 1);
    layout_layout(layout, footer, 0, 2);
    layout_button(footer, add, 0, 0);
    layout_button(footer, edit, 1, 0);
    layout_button(footer, delete_button, 2, 0);
    layout_button(footer, close, 3, 0);
    layout_hexpand(layout, 0);
    layout_vexpand(layout, 0);
    layout_hexpand(footer, 0);
    layout_halign(footer, 0, 0, ekLEFT);
    layout_halign(footer, 3, 0, ekRIGHT);
    layout_hmargin(footer, 0, 6);
    layout_hmargin(footer, 1, 6);
    layout_hmargin(footer, 2, 6);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 750));
    window_panel(window, panel);
    i_window_size(window, 830, 360 + i_log_height(app));
    window_defbutton(window, close);
    window_hotkey(window, ekKEY_SUPR, 0, listener(&form, i_OnManagerDelete, AccountManager));
    window_hotkey(window, ekKEY_BACK, 0, listener(&form, i_OnManagerDelete, AccountManager));
    i_manager_refresh(&form);

    app->manager = &form;
    window_modal(window, app->window);
    app->manager = NULL;
    i_release_log(app, window);
    window_destroy(&window);
    i_accounts_changed(app);

    unref(e);
}

static void i_OnBuddyOk(BuddyForm *form, Event *e)
{
    const char_t *name = edit_get_text(form->name);
    const char_t *handle = edit_get_text(form->handle);

    if (form->account_popup != NULL)
        form->account = popup_get_selected(form->account_popup);
    form->accepted = cal_backend_add_buddy(form->app->backend, form->account, name, handle);
    if (form->accepted == TRUE)
        cal_backend_store(form->app->backend);
    window_stop_modal(form->window, form->accepted == TRUE ? 1 : 0);
    unref(e);
}

static void i_OnBuddyCancel(BuddyForm *form, Event *e)
{
    form->accepted = FALSE;
    window_stop_modal(form->window, 0);
    unref(e);
}

static void i_OnAddBuddy(App *app, Event *e)
{
    uint32_t count = cal_backend_account_count(app->backend);
    Window *window;
    Layout *layout;
    Layout *buttons;
    Label *name_label;
    Label *handle_label;
    Edit *name;
    Edit *handle;
    Button *ok;
    Button *cancel;
    Panel *panel;
    BuddyForm form;
    uint32_t i;

    if (count == 0)
    {
        i_set_status(app, "Add an account first.");
        unref(e);
        return;
    }

    window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    layout = layout_create(2, 4);
    buttons = layout_create(2, 1);
    name_label = i_new_label();
    handle_label = i_new_label();
    name = i_new_edit();
    handle = i_new_edit();
    ok = i_new_button();
    cancel = i_new_button();
    panel = panel_create();

    form.app = app;
    form.window = window;
    form.name = name;
    form.handle = handle;
    form.account_popup = NULL;
    form.account = 0;
    form.accepted = FALSE;
    for (i = count; i > 0; i -= 1)
    {
        if (cal_backend_account_link(app->backend, i - 1) == ekCAL_LINK_ONLINE)
            form.account = i - 1;
    }

    window_title(window, "Add Buddy");
    label_text(name_label, "Name:");
    label_text(handle_label, "Address:");
    edit_phtext(name, "Buddy name");
    edit_phtext(handle, "user@example.org");
    edit_width(name, 300 * i_scale);
    edit_width(handle, 300 * i_scale);

    button_text(ok, "Add");
    button_text(cancel, "Cancel");
    button_OnClick(ok, listener(&form, i_OnBuddyOk, BuddyForm));
    button_OnClick(cancel, listener(&form, i_OnBuddyCancel, BuddyForm));

    layout_label(layout, name_label, 0, 0);
    layout_edit(layout, name, 1, 0);
    layout_label(layout, handle_label, 0, 1);
    layout_edit(layout, handle, 1, 1);
    if (count > 1)
    {
        Label *account_label = i_new_label();

        form.account_popup = popup_create();
        for (i = 0; i < count; i += 1)
        {
            char_t text[96];

            i_account_label(app, i, FALSE, text, sizeof(text));
            popup_add_elem(form.account_popup, text, NULL);
        }
        popup_selected(form.account_popup, form.account);
        label_text(account_label, "Account:");
        layout_label(layout, account_label, 0, 2);
        layout_popup(layout, form.account_popup, 1, 2);
        layout_vmargin(layout, 2, 8);
    }
    layout_layout(layout, buttons, 1, 3);
    layout_button(buttons, ok, 0, 0);
    layout_button(buttons, cancel, 1, 0);
    layout_hexpand(buttons, 0);
    layout_halign(buttons, 0, 0, ekRIGHT);
    layout_hmargin(buttons, 0, 6);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 380));
    window_panel(window, panel);
    window_defbutton(window, ok);

    window_modal(window, app->window);
    i_release_log(app, window);
    window_destroy(&window);

    i_rebuild_rows(app);
    i_refresh_table(app);
    if (form.accepted == TRUE)
        i_set_status(app, "Buddy added");
    else if (cal_backend_account_link(app->backend, form.account) != ekCAL_LINK_ONLINE)
        i_set_status(app, "Buddy not added: this account is not connected.");
    else
        i_set_status(app, "Buddy not added");
    unref(e);
}

static bool_t i_set_show_log(App *app, const bool_t show)
{
    bool_t saved;
    uint32_t i;

    app->show_log = show;
    saved = cal_settings_set_show_log(show);
    menuitem_state(app->show_log_item, show == TRUE ? ekGUI_ON : ekGUI_OFF);
    i_log(app, show == TRUE ? "Log shown." : "Log hidden.");

    for (i = 0; i < CAL_MAX_LOG_PANES; i += 1)
    {
        if (app->panes[i].view != NULL)
        {
            layout_show_row(app->panes[i].outer, 1, show);
            layout_update(app->panes[i].outer);
        }
    }
    return saved;
}

static void i_list_fonts(App *app)
{
    uint32_t i;

    if (app->list_font != NULL)
        font_destroy(&app->list_font);
    if (app->list_small != NULL)
        font_destroy(&app->list_small);
    app->list_font = i_large_font();
    app->list_small = font_system((font_regular_size() - 1) * i_scale, 0);
    for (i = 0; i < PHIRAP_MAX_BUDDIES; i += 1)
    {
        if (app->photos[i].image != NULL)
            image_destroy(&app->photos[i].image);
        app->photos[i].version = 0;
    }
}

static void i_OnTextSize(SettingsForm *form, Event *e)
{
    uint32_t size = popup_get_selected(form->text_size);

    if (size < 4 && size != cal_settings_text_size())
    {
        if (cal_settings_set_text_size(size) == TRUE)
        {
            i_set_text_size(size);
            i_list_fonts(form->app);
            i_refresh_table(form->app);
            label_text(form->result, "Saved. Restart Phirap to see the size everywhere.");
            i_log(form->app, "Text size changed.");
        }
        else
        {
            label_text(form->result, "Could not save the settings.");
        }
    }
    unref(e);
}

static void i_OnShowLog(SettingsForm *form, Event *e)
{
    bool_t show = button_get_state(form->show_log) == ekGUI_ON ? TRUE : FALSE;

    label_text(form->result, i_set_show_log(form->app, show) == TRUE
                                 ? "Saved." : "Could not save the settings.");
    unref(e);
}

static void i_OnShowLogItem(App *app, Event *e)
{
    if (i_set_show_log(app, app->show_log == TRUE ? FALSE : TRUE) == FALSE)
        i_set_status(app, "Could not save the settings.");
    unref(e);
}

static void i_OnSettingsClose(SettingsForm *form, Event *e)
{
    window_stop_modal(form->window, 1);
    unref(e);
}

static void i_OnSettings(App *app, Event *e)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 4);
    Layout *size_row = layout_create(2, 1);
    Label *size_label = i_new_label();
    PopUp *text_size = popup_create();
    Button *show_log = i_new_check();
    Label *result = i_new_label();
    Button *close = i_new_button();
    Panel *panel = panel_create();
    SettingsForm form;

    form.app = app;
    form.window = window;
    form.show_log = show_log;
    form.text_size = text_size;
    form.result = result;

    window_title(window, "Settings");
    button_text(show_log, "Show the log at the bottom of every window");
    button_state(show_log, app->show_log == TRUE ? ekGUI_ON : ekGUI_OFF);
    button_OnClick(show_log, listener(&form, i_OnShowLog, SettingsForm));
    label_text(size_label, "Text size:");
    popup_add_elem(text_size, "Normal", NULL);
    popup_add_elem(text_size, "Large", NULL);
    popup_add_elem(text_size, "Very large", NULL);
    popup_add_elem(text_size, "Huge", NULL);
    popup_selected(text_size, cal_settings_text_size());
    popup_OnSelect(text_size, listener(&form, i_OnTextSize, SettingsForm));
    label_text(result, "");
    button_text(close, "Close");
    button_OnClick(close, listener(&form, i_OnSettingsClose, SettingsForm));

    layout_label(size_row, size_label, 0, 0);
    layout_popup(size_row, text_size, 1, 0);
    layout_hmargin(size_row, 0, 8);
    layout_hexpand(size_row, 1);
    layout_layout(layout, size_row, 0, 0);
    layout_button(layout, show_log, 0, 1);
    layout_label(layout, result, 0, 2);
    layout_button(layout, close, 0, 3);
    layout_halign(layout, 0, 2, ekJUSTIFY);
    layout_halign(layout, 0, 3, ekRIGHT);
    layout_hsize(layout, 0, 440 * i_scale);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_vmargin(layout, 2, 8);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 440));
    window_panel(window, panel);
    window_defbutton(window, close);
    window_modal(window, app->window);
    i_release_log(app, window);
    window_destroy(&window);
    unref(e);
}

static void i_OnStatusPopup(App *app, Event *e)
{
    static const char_t *names[] = {"Available", "Away", "Busy", "Offline"};
    uint32_t index = popup_get_selected(app->status_popup);

    if (index < 4 && index != (uint32_t)cal_backend_status(app->backend))
        i_apply_status(app, (cal_status_t)index, names[index]);
    unref(e);
}

static void i_OnShowOffline(App *app, Event *e)
{
    app->show_offline = app->show_offline == TRUE ? FALSE : TRUE;
    menuitem_state(app->offline_item, app->show_offline == TRUE ? ekGUI_ON : ekGUI_OFF);
    i_rebuild_rows(app);
    app->selected = CAL_NO_ROW;
    i_refresh_table(app);
    unref(e);
}

static void i_OnAboutClose(About *about, Event *e)
{
    window_stop_modal(about->window, 1);
    unref(e);
}

static void i_OnAbout(App *app, Event *e)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 3);
    Label *title = i_new_label();
    Label *text = i_new_label();
    Button *ok = i_new_button();
    Panel *panel = panel_create();
    About about;

    about.window = window;

    window_title(window, "About Phirap");
    label_text(title, "Phirap Messenger");
    label_text(text, "A basic messenger with the classic Pidgin-style buddy list.\nBuilt with NAppGUI and a custom backend interface. No libpurple3, no GTK.");
    label_multiline(text, TRUE);
    button_text(ok, "Close");
    button_OnClick(ok, listener(&about, i_OnAboutClose, About));

    layout_label(layout, title, 0, 0);
    layout_label(layout, text, 0, 1);
    layout_button(layout, ok, 0, 2);
    layout_halign(layout, 0, 2, ekRIGHT);
    layout_vmargin(layout, 0, 6);
    layout_vmargin(layout, 1, 12);
    layout_margin(layout, 16);

    panel_layout(panel, layout);
    window_panel(window, panel);
    window_defbutton(window, ok);
    window_modal(window, app->window);
    window_destroy(&window);
    unref(e);
}

static void i_OnClose(App *app, Event *e)
{
    osapp_finish();
    unref(app);
    unref(e);
}

static void i_build_menu(App *app)
{
    Menu *menu = menu_create();
    MenuItem *buddies = menuitem_create();
    Menu *buddies_sub = menu_create();
    MenuItem *new_message = menuitem_create();
    MenuItem *add_buddy = menuitem_create();
    MenuItem *accounts = menuitem_create();
    Menu *accounts_sub = menu_create();
    MenuItem *add_account = menuitem_create();
    MenuItem *manage_accounts = menuitem_create();
    MenuItem *tools = menuitem_create();
    Menu *tools_sub = menu_create();
    MenuItem *settings = menuitem_create();
    MenuItem *help = menuitem_create();
    Menu *help_sub = menu_create();
    MenuItem *about = menuitem_create();
    uint32_t i;

    app->offline_item = menuitem_create();
    app->show_log_item = menuitem_create();

    menuitem_text(buddies, "Buddies");
    menuitem_text(new_message, "New Message...");
    menuitem_text(add_buddy, "Add Buddy...");
    menuitem_text(app->offline_item, "Show Offline Buddies");
    menuitem_state(app->offline_item, app->show_offline == TRUE ? ekGUI_ON : ekGUI_OFF);
    menuitem_OnClick(new_message, listener(app, i_OnMessage, App));
    menuitem_OnClick(add_buddy, listener(app, i_OnAddBuddy, App));
    menuitem_OnClick(app->offline_item, listener(app, i_OnShowOffline, App));
    menu_add_item(buddies_sub, new_message);
    menu_add_item(buddies_sub, add_buddy);
    menu_add_item(buddies_sub, menuitem_separator());
    menu_add_item(buddies_sub, app->offline_item);
#if !defined(__APPLE__)
    {
        MenuItem *quit = menuitem_create();
        menuitem_text(quit, "Quit");
        menuitem_OnClick(quit, listener(app, i_OnClose, App));
        menu_add_item(buddies_sub, menuitem_separator());
        menu_add_item(buddies_sub, quit);
    }
#endif
    menuitem_submenu(buddies, &buddies_sub);
    menu_add_item(menu, buddies);

    menuitem_text(accounts, "Accounts");
    for (i = 0; i < PHIRAP_MAX_ACCOUNTS; i += 1)
    {
        app->account_items[i] = menuitem_create();
        menuitem_text(app->account_items[i], "");
        menuitem_OnClick(app->account_items[i], listener(app, i_OnAccountItem, App));
        menu_add_item(accounts_sub, app->account_items[i]);
    }
    menuitem_text(add_account, "Add Account...");
    menuitem_text(manage_accounts, "Manage Accounts...");
    menuitem_OnClick(add_account, listener(app, i_OnAddAccount, App));
    menuitem_OnClick(manage_accounts, listener(app, i_OnManageAccounts, App));
    menu_add_item(accounts_sub, menuitem_separator());
    menu_add_item(accounts_sub, add_account);
    menu_add_item(accounts_sub, manage_accounts);
    menuitem_submenu(accounts, &accounts_sub);
    menu_add_item(menu, accounts);
    i_refresh_accounts_menu(app);

    menuitem_text(tools, "Tools");
    menuitem_text(settings, "Settings...");
    menuitem_text(app->show_log_item, "Show Log");
    menuitem_state(app->show_log_item, app->show_log == TRUE ? ekGUI_ON : ekGUI_OFF);
    menuitem_OnClick(settings, listener(app, i_OnSettings, App));
    menuitem_OnClick(app->show_log_item, listener(app, i_OnShowLogItem, App));
    menu_add_item(tools_sub, settings);
    menu_add_item(tools_sub, app->show_log_item);
    menuitem_submenu(tools, &tools_sub);
    menu_add_item(menu, tools);

    menuitem_text(help, "Help");
    menuitem_text(about, "About Phirap");
    menuitem_OnClick(about, listener(app, i_OnAbout, App));
    menu_add_item(help_sub, about);
    menuitem_submenu(help, &help_sub);
    menu_add_item(menu, help);

#if defined(__APPLE__)
    {
        Menu *app_menu = menu_create();
        MenuItem *apple = menuitem_create();
        MenuItem *about_item = menuitem_create();
        MenuItem *quit = menuitem_create();

        menuitem_text(about_item, "About Phirap");
        menuitem_OnClick(about_item, listener(app, i_OnAbout, App));
        menu_add_item(app_menu, about_item);
        menu_add_item(app_menu, menuitem_separator());
        menuitem_text(quit, "Quit Phirap");
        menuitem_OnClick(quit, listener(app, i_OnClose, App));
        menu_add_item(app_menu, quit);
        menuitem_text(apple, "");
        menuitem_submenu(apple, &app_menu);
        menu_ins_item(menu, 0, apple);
    }
#endif

    osapp_menubar(menu, app->window);
}

App *phirap_create(void)
{
    App *app = heap_new0(App);
    Layout *layout = layout_create(1, 4);
    Layout *toolbar = layout_create(2, 1);
    Button *add;
    Panel *panel;

    i_set_text_size(cal_settings_text_size());
    add = i_new_button();
    app->backend = cal_backend_create();
    app->show_offline = TRUE;
    app->show_log = cal_settings_show_log();
    i_log(app, "Phirap started.");
    i_log(app, cal_backend_xmpp_available() == TRUE
              ? "XMPP support: available." : "XMPP support: not in this build.");
    i_log(app, cal_backend_telegram_available() == TRUE
              ? "Telegram support: available." : "Telegram support: not in this build.");

    app->window = window_create(ekWINDOW_STDRES);
    app->list = view_custom(TRUE, TRUE);
    app->selected = CAL_NO_ROW;
    app->hover = CAL_NO_ROW;
    i_list_fonts(app);
    app->filter = i_new_edit();
    app->status = i_new_label();
    app->status_popup = popup_create();

    window_title(app->window, "Phirap Messenger");
    window_origin(app->window, v2df(180, 140));
    window_OnClose(app->window, listener(app, i_OnClose, App));

    button_text(add, "+");
    button_width(add, 32 * i_scale);
    button_tooltip(add, "Add a buddy");
    button_OnClick(add, listener(app, i_OnAddBuddy, App));
    popup_add_elem(app->status_popup, "● Available", NULL);
    popup_add_elem(app->status_popup, "◐ Away", NULL);
    popup_add_elem(app->status_popup, "⊖ Busy", NULL);
    popup_add_elem(app->status_popup, "○ Offline", NULL);
    popup_selected(app->status_popup, (uint32_t)cal_backend_status(app->backend));
    popup_OnSelect(app->status_popup, listener(app, i_OnStatusPopup, App));

    edit_phtext(app->filter, "Find a buddy...");
    edit_width(app->filter, 270 * i_scale);
    edit_OnFilter(app->filter, listener(app, i_OnFilterChange, App));

    view_OnDraw(app->list, listener(app, i_OnListDraw, App));
    view_OnMove(app->list, listener(app, i_OnListMove, App));
    view_OnExit(app->list, listener(app, i_OnListExit, App));
    view_OnClick(app->list, listener(app, i_OnListClick, App));
    view_OnKeyDown(app->list, listener(app, i_OnListKey, App));
    view_size(app->list, s2df(310 * i_scale, 260 * i_scale));
    view_scroll_visible(app->list, FALSE, TRUE);

    label_multiline(app->status, TRUE);
    label_width(app->status, 310 * i_scale);
    i_rebuild_rows(app);

    layout_edit(toolbar, app->filter, 0, 0);
    layout_button(toolbar, add, 1, 0);
    layout_hexpand(toolbar, 0);
    layout_hmargin(toolbar, 0, 6);

    layout_layout(layout, toolbar, 0, 0);
    layout_view(layout, app->list, 0, 1);
    layout_popup(layout, app->status_popup, 0, 2);
    layout_label(layout, app->status, 0, 3);
    layout_halign(layout, 0, 2, ekJUSTIFY);
    layout_halign(layout, 0, 3, ekJUSTIFY);
    layout_vexpand(layout, 1);
    layout_vsize(layout, 3, 40 * i_scale);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_vmargin(layout, 2, 6);
    layout_margin(layout, 10);

    panel = panel_create();
    panel_layout(panel, i_layout_with_log(app, app->window, layout, 310));
    window_panel(app->window, panel);
    i_window_size(app->window, 340, 560 + i_log_height(app));
    window_hotkey(app->window, ekKEY_N, ekMKEY_COMMAND, listener(app, i_OnMessage, App));
    i_build_menu(app);
    i_refresh_table(app);
    {
        uint32_t count = cal_backend_account_count(app->backend);
        uint32_t started = 0;
        uint32_t i;

        for (i = 0; i < count; i += 1)
        {
            if (cal_backend_account(app->backend, i)->auto_connect == TRUE)
            {
                i_connect_account(app, i);
                started += 1;
            }
        }
        if (started == 0)
            i_set_status(app, "Ready");
        else if (started > 1)
            i_show_status(app, "Connecting...");
    }

    window_show(app->window);

    return app;
}

void phirap_destroy(App **app)
{
    uint32_t i;

    cassert_no_null(app);
    cassert_no_null(*app);

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Chat *chat = (*app)->chats[i];
        if (chat != NULL)
        {
            window_destroy(&chat->window);
            heap_delete(&(*app)->chats[i], Chat);
        }
    }

    if ((*app)->rows != NULL)
        free((*app)->rows);

    window_destroy(&(*app)->window);
    for (i = 0; i < PHIRAP_MAX_BUDDIES; i += 1)
    {
        if ((*app)->photos[i].image != NULL)
            image_destroy(&(*app)->photos[i].image);
    }
    if (i_ui_font != NULL)
        font_destroy(&i_ui_font);
    font_destroy(&(*app)->list_font);
    font_destroy(&(*app)->list_small);
    cal_backend_store((*app)->backend);
    cal_backend_destroy(&(*app)->backend);
    heap_delete(app, App);
}

static void i_log_contacts(App *app)
{
    uint32_t accounts = cal_backend_account_count(app->backend);
    uint32_t total = cal_backend_buddy_count(app->backend);
    uint32_t counts[PHIRAP_MAX_ACCOUNTS];
    uint32_t i;

    memset(counts, 0, sizeof(counts));
    for (i = 0; i < total; i += 1)
    {
        uint32_t account = cal_backend_buddy_account(app->backend, i);

        if (account < PHIRAP_MAX_ACCOUNTS)
            counts[account] += 1;
    }
    for (i = 0; i < accounts; i += 1)
    {
        if (counts[i] != app->contacts[i])
        {
            char_t label[96];
            char_t line[160];

            i_account_label(app, i, TRUE, label, sizeof(label));
            bstd_sprintf(line, sizeof(line), "%s: %u contacts", label, (unsigned int)counts[i]);
            i_log(app, line);
            app->contacts[i] = counts[i];
        }
    }
}

void phirap_update(App *app, const real64_t prtime, const real64_t ctime)
{
    CalEvent event;
    uint32_t links;
    uint32_t i;
    bool_t changed = FALSE;

    if (app->login_form != NULL)
        i_login_poll(app->login_form);

    while (cal_backend_poll(app->backend, &event) == TRUE)
    {
        changed = TRUE;
        {
            const char_t *text = event.text;
            const CalBuddy *buddy = NULL;

            if (text[0] == '\0' && event.type == ekCAL_EVENT_MESSAGE)
                text = "Message received";
            if (event.type != ekCAL_EVENT_CONNECTION)
                buddy = cal_backend_buddy(app->backend, event.buddy);
            if (text[0] != '\0' && event.type != ekCAL_EVENT_CONTACTS)
            {
                char_t line[400];

                if (buddy != NULL)
                {
                    i_show_status(app, text);
                    bstd_sprintf(line, sizeof(line), "%s: %s", text, buddy->name);
                }
                else
                {
                    char_t label[96];

                    i_account_label(app, event.account, TRUE, label, sizeof(label));
                    bstd_sprintf(line, sizeof(line), "%s: %s", label, text);
                    i_show_status(app, line);
                }
                i_log(app, line);
            }
        }
    }

    if (changed == TRUE)
    {
        i_log_contacts(app);
        i_rebuild_rows(app);
        i_refresh_table(app);
        for (i = 0; i < CAL_MAX_CHATS; i += 1)
        {
            if (app->chats[i] != NULL)
                i_refresh_chat(app->chats[i]);
        }
        cal_backend_store(app->backend);
    }

    links = i_links(app);
    if (app->links != links)
        i_accounts_changed(app);
    if (app->manager != NULL && (changed == TRUE || app->manager->links != links))
    {
        app->manager->links = links;
        tableview_update(app->manager->table);
    }

    unref(prtime);
    unref(ctime);
}
