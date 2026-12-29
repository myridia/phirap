#include "phone.h"
#include "gui.h"

#include "backend.h"
#include "drop.h"
#include "emotions.h"
#include "keys.h"
#include "link.h"
#include "mp4.h"
#include "photo.h"
#include "process.h"
#include "spell.h"
#include "text.h"
#include "theme.h"
#include "tray.h"
#include "tray_icon.h"
#include "webp.h"

#include <nappgui.h>
#include <core/coreall.h>
#include <osbs/bfile.h>
#include <sewer/bstd.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CAL_MAX_CHATS 64
#define CAL_MAX_LOG_PANES (CAL_MAX_CHATS + 8)
#define CAL_LOG_SIZE 16384
#define CAL_LOG_HEIGHT 160
#define CAL_TEXT_LARGER 2
#define CAL_INPUT_LINES 2
#define CAL_DELETE_YES 1000
#define CAL_BAR_HEIGHT 28
#define CAL_TICKS_WIDTH 20
#define CAL_BAR_MENUS 3
#define CAL_BUDDY_ROW_HEIGHT 44
#define CAL_PHOTO_SIZE 36
#define CAL_PHOTO_MAX_BYTES 1048576
#define CAL_PHOTO_MAX_SIDE 4096
#define CAL_PICTURES 40
#define CAL_PICTURE_SIZE 300
#define CAL_PICTURE_MAX_BYTES 10485760
#define CAL_PICTURE_MAX_SIDE 9000
#define CAL_XMPP_PHOTO_SIDE 2560
#define CAL_POSTER_SIDE 1280
#define CAL_THUMBNAIL_SIDE 320
#define CAL_XMPP_PNG_BYTES 1048576
#define CAL_CAPTION_MAX 1000
#define CAL_WAITING 64
#define CAL_FILE_MAX_BYTES 2097152000u
#define CAL_NO_ROW UINT32_MAX
#define CAL_CHAT_WIDTH 480
#define CAL_COLUMN_WIDTH 84
#define CAL_APP_WIDTH 68
#define CAL_WRITING_PAUSE 5
#define CAL_WRITING_REPEAT 4
#define CAL_ATTEND_HOLD 15
#define CAL_ATTEND_IDLE 180
#define CAL_CODE_SIZE 300
#define CAL_BIRD_LIST 28
#define CAL_BIRD_TAB 20
#define CAL_TAB_HEIGHT 36
#define CAL_TAB_MIN 130
#define CAL_TAB_MAX 220
#define CAL_TAB_ARROW 28
#if defined(__MACOS__)
#define CAL_TAB_KEY ekMKEY_COMMAND
#define CAL_COPY_HINT "Text marked. Copy it with Cmd+C or a right-click."
#else
#define CAL_TAB_KEY ekMKEY_CONTROL
#define CAL_COPY_HINT "Text marked. Copy it with Ctrl+C or a right-click."
#endif
#define CAL_MAX_SPANS 96
#define CAL_MAX_WORD 250
#define CAL_LINK_SIZE 2048
#define CAL_BUBBLE_MARGIN 10
#define CAL_BUBBLE_PADDING 10
#define CAL_SCROLLBAR 16
#define CAL_EMOTION_COLUMNS 9
#define CAL_EMOTION_ROWS 6
#define CAL_EMOTION_CELL 48
#define CAL_EMOTION_SIZE 26

typedef struct _chat_t Chat;
typedef struct _chatbar_t ChatBar;
typedef struct _account_t Account;
typedef struct _accountmanager_t AccountManager;
typedef struct _buddyform_t BuddyForm;
typedef struct _about_t About;
typedef struct _logpane_t LogPane;
typedef struct _settingsform_t SettingsForm;
typedef struct _protocolform_t ProtocolForm;
typedef struct _telegramlogin_t TelegramLogin;
typedef struct _telegramedit_t TelegramEdit;
typedef struct _whatsapplink_t WhatsappLink;
typedef struct _emotionform_t EmotionForm;
typedef struct _photoform_t PhotoForm;

static void i_build_menu(App *app);
static Layout *i_layout_with_bar(ChatBar *bar, App *app, Chat *chat, Layout *content);
static void i_refresh_accounts_menu(App *app);
static const char_t *i_protocol_name(const char_t *protocol);
static uint32_t i_protocol_index(const char_t *protocol);
static void i_select_tab(App *app, Chat *chat);
static void i_focus_input(App *app, Chat *chat);
static void i_refresh_chat(Chat *chat);
static bool_t i_ask_delete(Chat *chat, const char_t *text);
static void i_show_notice(Chat *chat, const char_t *text);
static void i_restart_otr(Chat *chat, const bool_t encrypted);
static real32_t i_measure(const Font *font, const char_t *text, const uint32_t length);

typedef struct _span_t
{
    uint32_t start;
    uint32_t end;
    uint32_t style;
    const char_t *url;
    uint32_t url_length;
} Span;

typedef struct _run_t
{
    real32_t x;
    real32_t y;
    real32_t width;
    uint32_t start;
    uint32_t length;
    uint32_t style;
    bool_t link;
} Run;

typedef struct _bubble_t
{
    real32_t x;
    real32_t y;
    real32_t width;
    real32_t height;
    real32_t text_top;
    real32_t image_width;
    real32_t image_height;
    uint32_t first;
    uint32_t count;
    bool_t image;
    bool_t file;
    bool_t whole;
} Bubble;

typedef struct _place_t
{
    uint32_t message;
    uint32_t offset;
    const char_t *text;
} Place;

struct _chatbar_t
{
    App *app;
    Chat *chat;
    View *view;
    uint32_t hover;
};

struct _chat_t
{
    App *app;
    ChatBar bar;
    Window *window;
    bool_t tabbed;
    bool_t behind;
    Button *send;
    View *header;
    TextView *text;
    View *rich;
    Panel *body;
    Menu *menu;
    Bubble *bubbles;
    uint32_t bubble_count;
    Run *runs;
    uint32_t run_count;
    uint32_t run_size;
    real32_t rich_width;
    real32_t rich_height;
    real32_t line_height;
    real32_t shown_width;
    char_t *dropped;
    S2Df opened;
    real32_t scale;
    bool_t resize;
    Place mark_from;
    Place mark_to;
    V2Df mark_down;
    bool_t marked;
    bool_t marking;
    bool_t mark_ready;
    bool_t mark_done;
    Place menu_place;
    char_t menu_link[CAL_LINK_SIZE];
    char_t hover_link[CAL_LINK_SIZE];
    Edit *input;
    Label *writer;
    char_t writer_text[160];
    bool_t tidy;
    uint32_t typed;
    uint64_t typed_at;
    uint64_t writing_at;
    uint32_t index;
    uint32_t account;
    uint32_t rendered;
    uint32_t image_version;
    char_t handle[128];
};

typedef struct _tabspace_t
{
    real32_t full;
    real32_t left;
    real32_t width;
    uint32_t count;
    bool_t arrows;
} TabSpace;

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
    PopUp *style;
    PopUp *chats;
    PopUp *column;
    PopUp *theme;
    Button *spelling[CAL_SPELL_LANGUAGES];
    Button *tray;
    Button *apps;
    Button *writing;
    Cell *restart;
    bool_t restart_now;
    Label *result;
};

struct _protocolform_t
{
    Window *window;
    Button *telegram;
    Button *whatsapp;
    Button *xmpp;
    const char_t *protocol;
};

struct _telegramlogin_t
{
    App *app;
    Window *window;
    Layout *layout;
    Label *info;
    PopUp *country;
    Edit *phone;
    Edit *code;
    Edit *password;
    Button *next;
    CalLogin *login;
    cal_login_state_t shown;
    char_t identity[128];
    char_t warned[128];
    char_t note[256];
    bool_t started;
    bool_t fixed;
    bool_t accepted;
};

struct _whatsapplink_t
{
    App *app;
    Window *window;
    View *view;
    Label *info;
    Cell *again;
    CalPairing *pairing;
    cal_login_state_t shown;
    uint32_t version;
    char_t note[256];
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

struct _photoform_t
{
    Window *window;
    Edit *caption;
    Label *result;
    char_t *text;
};

typedef struct _picture_t
{
    char_t *path;
    Image *image;
    uint32_t width;
    uint32_t used;
} Picture;

typedef struct _photo_t
{
    Image *image;
    uint32_t version;
} Photo;

typedef struct _waiting_t
{
    uint32_t account;
    uint32_t count;
    char_t handle[128];
} Waiting;

struct _app_t
{
    Window *window;
    V2Df place;
    Waiting waiting[CAL_WAITING];
    uint32_t nwaiting;
    View *list;
    Font *list_font;
    Font *list_small;
    uint32_t column;
    Image *bird_list;
    Image *bird_tab;
    Font *rich_fonts[4];
    bool_t rich;
    bool_t restart;
    S2Df opened;
    real32_t scale;
    Chat *copy_chat;
    uint32_t selected;
    uint32_t hover;
    Photo photos[PHIRAP_MAX_BUDDIES];
    Picture pictures[CAL_PICTURES];
    uint32_t picture_clock;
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
    Window *tab_window;
    View *tab_bar;
    ChatBar tab_menu;
    Layout *tab_pages;
    Chat *tabs[CAL_MAX_CHATS];
    uint32_t ntabs;
    Chat *tab_chat;
    Chat *tab_closing;
    uint32_t tab_first;
    uint32_t tab_hover;
    bool_t tab_hover_close;
    S2Df tab_opened;
    real32_t tab_scale;
    TelegramLogin *login_form;
    WhatsappLink *link_form;
    bool_t apps;
    bool_t writing;
    const Chat *seen_chat;
    uint64_t active_at;
    uint64_t attend_at;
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
static const char_t *i_BAR_MENUS[CAL_BAR_MENUS] = {"Conversation", "Edit", "Options"};
static Font *i_ui_font = NULL;

static void i_set_text_size(const uint32_t size)
{
    i_scale = i_SCALES[size < 4 ? size : 0];
    if (i_ui_font != NULL)
        font_destroy(&i_ui_font);
    if (i_scale > 1.f)
        i_ui_font = font_system(font_regular_size() * i_scale, 0);
}

static color_t i_page_color(void)
{
    return gui_alt_color(color_rgb(255, 255, 255), color_rgb(36, 36, 40));
}

static color_t i_soft_color(void)
{
    return gui_alt_color(color_rgb(95, 95, 100), color_rgb(175, 175, 182));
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

static bool_t i_good_size(const uint32_t width, const uint32_t height)
{
    return width >= 200 && width <= 10000 && height >= 200 && height <= 10000 ? TRUE : FALSE;
}

static void i_saved_size(Window *window, const uint32_t width, const uint32_t height)
{
    S2Df screen = gui_resolution();
    S2Df size = s2df((real32_t)width * i_scale, (real32_t)height * i_scale);

    if (screen.width > 0 && size.width > screen.width * 0.95f)
        size.width = screen.width * 0.95f;
    if (screen.height > 0 && size.height > screen.height * 0.9f)
        size.height = screen.height * 0.9f;
    window_client_size(window, size);
}

static bool_t i_changed_size(const Window *window, const S2Df opened, const real32_t scale,
                             uint32_t *width, uint32_t *height)
{
    S2Df size;

    if (window == NULL || scale <= 0 || window_get_maximize(window) == TRUE)
        return FALSE;
    size = window_get_client_size(window);
    if (size.width < opened.width + 2 && size.width > opened.width - 2
        && size.height < opened.height + 2 && size.height > opened.height - 2)
        return FALSE;
    *width = (uint32_t)(size.width / scale + 0.5f);
    *height = (uint32_t)(size.height / scale + 0.5f);
    return i_good_size(*width, *height);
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

static void i_free_chat(App *app, Chat **chat)
{
    uint32_t width = 0;
    uint32_t height = 0;

    if (app->copy_chat == *chat)
        app->copy_chat = NULL;
    if (app->focus_chat == *chat)
        app->focus_chat = NULL;
    if (app->tab_closing == *chat)
        app->tab_closing = NULL;
    if ((*chat)->menu != NULL)
        menu_destroy(&(*chat)->menu);
    if ((*chat)->tabbed == FALSE)
    {
        if (i_changed_size((*chat)->window, (*chat)->opened, (*chat)->scale, &width, &height) == TRUE)
        {
            cal_backend_set_chat_size(app->backend, i_chat_index(app, *chat), width, height);
            cal_settings_set_window_size(ekCAL_WINDOW_CHAT, width, height);
        }
        window_destroy(&(*chat)->window);
    }
    free((*chat)->bubbles);
    free((*chat)->runs);
    cal_text_free(&(*chat)->dropped);
    heap_delete(chat, Chat);
}

static void i_close_tabs(App *app)
{
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t i;

    if (app->tab_window == NULL)
        return;
    for (i = 0; i < app->ntabs; i += 1)
    {
        if (app->tabs[i]->menu != NULL)
            menu_destroy(&app->tabs[i]->menu);
    }
    if (i_changed_size(app->tab_window, app->tab_opened, app->tab_scale, &width, &height) == TRUE)
        cal_settings_set_window_size(ekCAL_WINDOW_TABS, width, height);
    i_release_log(app, app->tab_window);
    window_destroy(&app->tab_window);
    app->tab_bar = NULL;
    app->tab_pages = NULL;
    app->tab_chat = NULL;
    app->tab_first = 0;
    app->ntabs = 0;
    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] != NULL && app->chats[i]->tabbed == TRUE)
            i_free_chat(app, &app->chats[i]);
    }
}

static void i_remove_tab(App *app, Chat **chat)
{
    uint32_t tab = 0;

    while (tab < app->ntabs && app->tabs[tab] != *chat)
        tab += 1;
    if (tab == app->ntabs)
        return;
    if (app->ntabs == 1)
    {
        i_close_tabs(app);
        return;
    }
    if (app->tab_chat == *chat)
        i_select_tab(app, app->tabs[tab + 1 < app->ntabs ? tab + 1 : tab - 1]);
    layout_remove_row(app->tab_pages, tab + 1);
    app->ntabs -= 1;
    memmove(&app->tabs[tab], &app->tabs[tab + 1], (app->ntabs - tab) * sizeof(Chat *));
    app->tab_hover = CAL_NO_ROW;
    layout_update(app->tab_pages);
    i_free_chat(app, chat);
    view_update(app->tab_bar);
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
            if (chat->tabbed == TRUE)
            {
                i_remove_tab(app, &app->chats[i]);
                return;
            }
            i_release_log(app, chat->window);
            i_free_chat(app, &app->chats[i]);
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

static uint32_t i_waiting_count(const App *app, const uint32_t account, const char_t *handle)
{
    uint32_t i;

    for (i = 0; i < app->nwaiting; i += 1)
    {
        if (app->waiting[i].account == account && strcmp(app->waiting[i].handle, handle) == 0)
            return app->waiting[i].count;
    }
    return 0;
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
                && cal_backend_buddy_status(app->backend, i) == ekCAL_OFFLINE
                && i_waiting_count(app, buddy->account, buddy->handle) == 0)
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

static bool_t i_photo_is_complete(const byte_t *data, const uint32_t size, const uint32_t max_side,
                                  const uint32_t tail)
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
        for (i = tail < size ? size - tail : 0; i + 1 < size; i += 1)
        {
            if (data[i] == 0xFF && data[i + 1] == 0xD9)
                ended = TRUE;
        }
    }
    return ended == TRUE && width > 0 && height > 0 && width <= max_side && height <= max_side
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
        && i_photo_is_complete(buffer_data(buffer), buffer_size(buffer), CAL_PHOTO_MAX_SIDE, 64) == TRUE)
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

static Image *i_load_picture(const char_t *path, const bool_t own, const real32_t max_width,
                             const real32_t max_height, uint32_t *width, uint32_t *height)
{
    Buffer *buffer = NULL;
    Image *image = NULL;

    *width = 0;
    *height = 0;
    if (path == NULL || path[0] == '\0' || hfile_exists(path, NULL) == FALSE)
        return NULL;
    buffer = hfile_buffer(path, NULL);
    if (buffer == NULL)
        return NULL;
    if (buffer_size(buffer) <= CAL_PICTURE_MAX_BYTES
        && i_photo_is_complete(buffer_data(buffer), buffer_size(buffer),
                               own == TRUE ? CAL_PICTURE_MAX_SIDE : CAL_PHOTO_MAX_SIDE,
                               own == TRUE ? buffer_size(buffer) / 2 : 64) == TRUE)
        image = image_from_data(buffer_data(buffer), buffer_size(buffer));
    buffer_destroy(&buffer);
    if (image == NULL)
        return NULL;

    *width = image_width(image);
    *height = image_height(image);
    if (*width == 0 || *height == 0)
    {
        image_destroy(&image);
        return NULL;
    }
    if ((real32_t)*width > max_width || (real32_t)*height > max_height)
    {
        real32_t scale_x = max_width / (real32_t)*width;
        real32_t scale_y = max_height / (real32_t)*height;
        real32_t scale = scale_x < scale_y ? scale_x : scale_y;
        uint32_t new_width = (uint32_t)((real32_t)*width * scale);
        uint32_t new_height = (uint32_t)((real32_t)*height * scale);
        Image *smaller = image_scale(image, new_width > 0 ? new_width : 1,
                                     new_height > 0 ? new_height : 1);

        image_destroy(&image);
        image = smaller;
    }
    return image;
}

static void i_free_picture(Picture *picture)
{
    if (picture->image != NULL)
        image_destroy(&picture->image);
    cal_text_free(&picture->path);
    memset(picture, 0, sizeof(*picture));
}

static const Image *i_picture(App *app, const CalMessage *message, const real32_t width,
                              const real32_t height)
{
    Picture *oldest = &app->pictures[0];
    uint32_t real_width;
    uint32_t real_height;
    uint32_t i;

    app->picture_clock += 1;
    for (i = 0; i < CAL_PICTURES; i += 1)
    {
        Picture *picture = &app->pictures[i];

        if (picture->path != NULL && picture->width == (uint32_t)width
            && strcmp(picture->path, message->image) == 0)
        {
            picture->used = app->picture_clock;
            return picture->image;
        }
        if (picture->used < oldest->used)
            oldest = picture;
    }
    i_free_picture(oldest);
    oldest->path = cal_text_copy(message->image);
    oldest->width = (uint32_t)width;
    oldest->used = app->picture_clock;
    oldest->image = i_load_picture(message->image, message->own, width, height, &real_width,
                                   &real_height);
    return oldest->image;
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

static void i_when_text(const uint64_t when, char_t *out, const uint32_t size)
{
    static const char_t *days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday",
                                   "Friday", "Saturday"};
    static const char_t *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const time_t now = time(NULL);
    const time_t before = now - 86400;
    const time_t then = (time_t)when;
    const struct tm *local;
    struct tm today;
    struct tm yesterday;
    struct tm day;

    out[0] = '\0';
    if (when == 0)
        return;
    local = localtime(&now);
    if (local == NULL)
        return;
    today = *local;
    local = localtime(&before);
    if (local == NULL)
        return;
    yesterday = *local;
    local = localtime(&then);
    if (local == NULL)
        return;
    day = *local;
    if (day.tm_year == today.tm_year && day.tm_yday == today.tm_yday)
        bstd_sprintf(out, size, "%02d:%02d", day.tm_hour, day.tm_min);
    else if (day.tm_year == yesterday.tm_year && day.tm_yday == yesterday.tm_yday)
        bstd_sprintf(out, size, "Yesterday");
    else if (then < now && now - then < 6 * 86400)
        bstd_sprintf(out, size, "%s", days[day.tm_wday % 7]);
    else if (day.tm_year == today.tm_year)
        bstd_sprintf(out, size, "%d %s", day.tm_mday, months[day.tm_mon % 12]);
    else
        bstd_sprintf(out, size, "%s %d", months[day.tm_mon % 12], day.tm_year + 1900);
}

static void i_seen_text(const App *app, const uint32_t index, const CalBuddy *buddy, char_t *out,
                        const uint32_t size)
{
    const CalAccount *account = cal_backend_account(app->backend,
                                                    cal_backend_buddy_account(app->backend, index));

    out[0] = '\0';
    if (account != NULL && i_protocol_index(account->protocol) == 0
        && cal_backend_buddy_status(app->backend, index) != ekCAL_OFFLINE)
        bstd_sprintf(out, size, "Online");
    else if (buddy->seen == ekCAL_SEEN_ONLINE && buddy->last_seen > (uint64_t)time(NULL))
        bstd_sprintf(out, size, "Online");
    else if (buddy->seen == ekCAL_SEEN_ONLINE || buddy->seen == ekCAL_SEEN_TIME)
        i_when_text(buddy->last_seen, out, size);
    else if (buddy->seen == ekCAL_SEEN_RECENTLY)
        bstd_sprintf(out, size, "Recently");
    else if (buddy->seen == ekCAL_SEEN_WEEK)
        bstd_sprintf(out, size, "Last week");
    else if (buddy->seen == ekCAL_SEEN_MONTH)
        bstd_sprintf(out, size, "Last month");
}

static void i_first_line(const char_t *text, char_t *out, const uint32_t size)
{
    uint32_t n = 0;

    while (text[n] != '\0' && text[n] != '\r' && text[n] != '\n' && n + 1 < size)
    {
        out[n] = text[n];
        n += 1;
    }
    while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80)
        n -= 1;
    out[n] = '\0';
}

static void i_column_text(App *app, const uint32_t index, const CalBuddy *buddy, char_t *out,
                          const uint32_t size)
{
    out[0] = '\0';
    if (app->column == ekCAL_COLUMN_CHAT)
    {
        i_when_text(buddy->last_chat, out, size);
    }
    else if (app->column == ekCAL_COLUMN_SEEN)
    {
        i_seen_text(app, index, buddy, out, size);
    }
    else if (app->column == ekCAL_COLUMN_MESSAGE)
    {
        const uint32_t count = cal_backend_message_count(app->backend, index);
        const CalMessage *message = count > 0
                                        ? cal_backend_message(app->backend, index, count - 1) : NULL;

        if (message != NULL && message->text != NULL && size > 8)
        {
            const uint32_t start = message->own == TRUE ? 5 : 0;

            if (start > 0)
                bstd_sprintf(out, size, "You: ");
            i_first_line(message->text, out + start, size - start);
        }
    }
    else if (app->column == ekCAL_COLUMN_ACCOUNT)
    {
        i_account_label(app, cal_backend_buddy_account(app->backend, index), FALSE, out, size);
    }
}

static void i_list_tooltip(App *app)
{
    char_t when[64];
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
    i_seen_text(app, app->rows[app->hover], buddy, when, sizeof(when));
    if (when[0] != '\0' && n < sizeof(text))
        n += bstd_sprintf(text + n, sizeof(text) - n, "\nLast seen: %s", when);
    i_when_text(buddy->last_chat, when, sizeof(when));
    if (when[0] != '\0' && n < sizeof(text))
    {
        bstd_sprintf(text + n, sizeof(text) - n, "\nLast chat: %s", when);
    }
    else if (count > 0 && n < sizeof(text))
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
    draw_fill_color(ctx, i_page_color());
    draw_circle(ctx, ekFILL, x, y, radius + 2);
    draw_fill_color(ctx, i_status_color(status));
    draw_circle(ctx, ekFILL, x, y, radius);
    if (status == ekCAL_OFFLINE)
    {
        draw_fill_color(ctx, i_page_color());
        draw_circle(ctx, ekFILL, x, y, radius * 0.55f);
    }
    else if (status == ekCAL_BUSY)
    {
        draw_fill_color(ctx, color_rgb(255, 255, 255));
        draw_rect(ctx, ekFILL, x - radius * 0.55f, y - radius * 0.17f,
                  radius * 1.1f, radius * 0.34f);
    }
}

static void i_draw_waiting(const App *app, DCtx *ctx, const uint32_t count, const real32_t x,
                           const real32_t y)
{
    const real32_t bird = CAL_BIRD_LIST * i_scale;
    const real32_t half = (count > 99 ? 15 : count > 9 ? 11 : 8) * i_scale;
    const real32_t radius = 8 * i_scale;
    const real32_t count_x = x + 11 * i_scale;
    const real32_t count_y = y - 10 * i_scale;
    char_t text[8];
    real32_t width;
    real32_t height;

    draw_image(ctx, app->bird_list, x - bird / 2, y - bird / 2);
    if (count < 2)
        return;
    if (count > 99)
        bstd_sprintf(text, sizeof(text), "99+");
    else
        bstd_sprintf(text, sizeof(text), "%u", (unsigned int)count);
    draw_fill_color(ctx, color_rgb(215, 40, 40));
    draw_rndrect(ctx, ekFILL, count_x - half, count_y - radius, 2 * half, 2 * radius, radius);
    font_extents(app->list_small, text, -1, &width, &height);
    draw_font(ctx, app->list_small);
    draw_text_color(ctx, color_rgb(255, 255, 255));
    draw_text_width(ctx, -1);
    draw_text(ctx, text, count_x - width / 2, count_y);
}

static color_t i_app_color(const uint32_t protocol)
{
    if (protocol == 2)
        return color_rgb(30, 160, 90);
    return protocol == 1 ? color_rgb(42, 145, 210) : color_rgb(205, 125, 45);
}

static void i_OnListDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    const real32_t height = (real32_t)i_row_height();
    const real32_t photo_size = (real32_t)i_photo_size();
    const real32_t photo_x = 6;
    const real32_t text_x = photo_x + photo_size + 10;
    const bool_t wide = app->column == ekCAL_COLUMN_MESSAGE || app->column == ekCAL_COLUMN_ACCOUNT
                            ? TRUE : FALSE;
    const real32_t column_width = wide == TRUE ? p->width * 0.38f : CAL_COLUMN_WIDTH * i_scale;
    const real32_t app_width = CAL_APP_WIDTH * i_scale;
    const real32_t app_x = p->width - CAL_SCROLLBAR - 4 - app_width;
    const bool_t apps = app->apps == TRUE && app_x - text_x > 80 * i_scale ? TRUE : FALSE;
    const real32_t column_x = (apps == TRUE ? app_x - 8 : p->width - CAL_SCROLLBAR - 4) - column_width;
    const bool_t column = app->column != ekCAL_COLUMN_NONE && column_x - text_x > 80 * i_scale
                              ? TRUE : FALSE;
    const real32_t limit = column == TRUE ? column_x : apps == TRUE ? app_x : p->width;
    uint32_t row = p->y > 0 ? (uint32_t)(p->y / height) : 0;

    draw_fill_color(p->ctx, i_page_color());
    draw_rect(p->ctx, ekFILL, p->x, p->y, p->width, p->height);
    draw_text_align(p->ctx, ekLEFT, ekCENTER);
    draw_text_trim(p->ctx, ekELLIPEND);

    for (; row < app->nrows && (real32_t)row * height < p->y + p->height; row += 1)
    {
        const CalBuddy *buddy = i_row_buddy(app, row);
        const Image *photo;
        cal_status_t status;
        real32_t y = (real32_t)row * height;
        real32_t photo_y = y + (height - photo_size) / 2;
        char_t status_text[128];
        char_t *line_end;
        real32_t text_width = limit - text_x - 8;
        const real32_t bird_x = limit - (column == TRUE || apps == TRUE ? 0 : CAL_SCROLLBAR) - 26 * i_scale;
        uint32_t waiting;

        if (buddy == NULL)
            continue;
        waiting = i_waiting_count(app, buddy->account, buddy->handle);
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
        if (waiting > 0)
        {
            text_width = bird_x - 16 * i_scale - text_x;
            i_draw_waiting(app, p->ctx, waiting, bird_x, y + height / 2);
        }
        if (apps == TRUE)
        {
            const CalAccount *account = cal_backend_account(
                app->backend, cal_backend_buddy_account(app->backend, app->rows[row]));

            if (account != NULL)
            {
                draw_text_width(p->ctx, app_width);
                draw_font(p->ctx, app->list_small);
                draw_text_color(p->ctx, i_app_color(i_protocol_index(account->protocol)));
                draw_text(p->ctx, i_protocol_name(account->protocol), app_x, y + height / 2);
            }
        }
        if (column == TRUE)
        {
            char_t column_text[160];

            i_column_text(app, app->rows[row], buddy, column_text, sizeof(column_text));
            draw_text_width(p->ctx, column_width);
            draw_font(p->ctx, app->list_small);
            draw_text_color(p->ctx, i_soft_color());
            draw_text(p->ctx, column_text, column_x, y + height / 2);
        }
        draw_text_width(p->ctx, text_width > 12 ? text_width : 12);
        draw_font(p->ctx, waiting > 0 ? app->rich_fonts[1] : app->list_font);
        draw_text_color(p->ctx, gui_label_color());
        draw_text(p->ctx, buddy->name[0] != '\0' ? buddy->name : buddy->handle, text_x,
                  status_text[0] != '\0' ? y + height * 0.32f : y + height / 2);
        if (status_text[0] != '\0')
        {
            draw_font(p->ctx, app->list_small);
            draw_text_color(p->ctx, i_soft_color());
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

static const char_t *i_otr_label(const cal_otr_state_t state)
{
    return state == ekCAL_OTR_ON ? "🔒 Encrypted"
           : state == ekCAL_OTR_ENDED ? "🔓 Encryption ended" : "🔓 Not encrypted";
}

static real32_t i_lock_width(Chat *chat)
{
    const App *app = chat->app;
    const uint32_t index = i_chat_index(chat->app, chat);
    char_t key[CAL_OTR_KEY_SIZE];
    const char_t *label;

    if (index >= PHIRAP_MAX_BUDDIES
        || cal_backend_otr_key(app->backend, cal_backend_buddy_account(app->backend, index), key) == FALSE)
        return 0;
    label = i_otr_label(cal_backend_otr_state(app->backend, index));
    return i_measure(app->list_small, label, (uint32_t)strlen(label)) + 20 * i_scale;
}

static void i_OnHeaderClick(Chat *chat, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    const real32_t lock = i_lock_width(chat);
    S2Df size;

    view_get_size(chat->header, &size);
    if (lock > 0 && p->x >= size.width - lock)
    {
        if (cal_backend_otr_state(chat->app->backend, i_chat_index(chat->app, chat)) == ekCAL_OTR_ON)
            i_set_status(chat->app, "This conversation is encrypted (OTR).");
        else
            i_restart_otr(chat, TRUE);
    }
    i_focus_input(chat->app, chat);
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
    const cal_otr_state_t otr = cal_backend_otr_state(app->backend, index);
    const real32_t lock = i_lock_width(chat);
    char_t line[192];
    char_t *line_end;
    S2Df size;

    view_get_size(chat->header, &size);
    draw_fill_color(p->ctx, i_page_color());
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
    draw_text_width(p->ctx, size.width > text_x + lock + 20 ? size.width - text_x - lock - 8 : 12);
    draw_font(p->ctx, app->list_font);
    draw_text_color(p->ctx, gui_label_color());
    draw_text(p->ctx, buddy->name[0] != '\0' ? buddy->name : buddy->handle, text_x,
              size.height * 0.32f);
    draw_font(p->ctx, app->list_small);
    draw_text_color(p->ctx, i_soft_color());
    draw_text(p->ctx, line, text_x, size.height * 0.72f);
    if (lock == 0)
        return;
    draw_text_width(p->ctx, lock);
    if (otr == ekCAL_OTR_ON)
        draw_text_color(p->ctx, gui_alt_color(color_rgb(20, 125, 60), color_rgb(100, 210, 135)));
    else if (otr == ekCAL_OTR_ENDED)
        draw_text_color(p->ctx, gui_alt_color(color_rgb(185, 40, 30), color_rgb(250, 130, 115)));
    else
        draw_text_color(p->ctx, i_soft_color());
    draw_text(p->ctx, i_otr_label(otr), size.width - lock + 8 * i_scale, size.height / 2);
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
    textview_color(view, i_soft_color());
    textview_printf(view, "   %s\n", message->time);
    textview_bfspace(view, 0);
    textview_fsize(view, i_large_size());
    textview_color(view, gui_label_color());
    textview_writef(view, message->text);
    textview_writef(view, "\n");
}

static bool_t i_is_space(const char_t c)
{
    return (unsigned char)c <= ' ' ? TRUE : FALSE;
}

static bool_t i_inside_letter(const char_t c)
{
    return ((unsigned char)c & 0xC0) == 0x80 ? TRUE : FALSE;
}

static uint32_t i_mark_spans(const CalMessage *message, Span *spans)
{
    const uint32_t size = (uint32_t)strlen(message->text);
    const char_t *p = message->marks;
    uint32_t n = 0;

    while (p != NULL && *p != '\0' && n < CAL_MAX_SPANS)
    {
        const uint32_t line = (uint32_t)strcspn(p, "\n");
        unsigned int start = 0;
        unsigned int length = 0;
        int used = 0;
        char kind = ' ';

        if (sscanf(p, "%c %u %u%n", &kind, &start, &length, &used) == 3 && used > 0
            && length > 0 && start < size && length <= size - start
            && i_inside_letter(message->text[start]) == FALSE
            && i_inside_letter(message->text[start + length]) == FALSE)
        {
            Span *span = &spans[n];

            memset(span, 0, sizeof(*span));
            span->start = start;
            span->end = start + length;
            if (kind == 'b')
                span->style = 1;
            else if (kind == 'i')
                span->style = 2;
            else if (kind == 'a' && line > (uint32_t)used + 1)
            {
                span->url = p + used + 1;
                span->url_length = line - (uint32_t)used - 1;
            }
            if (span->style != 0 || span->url != NULL)
                n += 1;
        }
        p += line;
        if (*p == '\n')
            p += 1;
    }
    return n;
}

static bool_t i_link_start(const char_t *text)
{
    static const char_t *starts[] = {"https://", "http://", "www."};
    uint32_t i;

    for (i = 0; i < 3; i += 1)
    {
        uint32_t n = 0;

        while (starts[i][n] != '\0' && tolower((unsigned char)text[n]) == starts[i][n])
            n += 1;
        if (starts[i][n] == '\0' && i_is_space(text[n]) == FALSE)
            return TRUE;
    }
    return FALSE;
}

static uint32_t i_spans(const CalMessage *message, Span *spans)
{
    const char_t *text = message->text;
    uint32_t n = i_mark_spans(message, spans);
    uint32_t i = 0;

    while (text[i] != '\0' && n < CAL_MAX_SPANS)
    {
        uint32_t end = i;
        uint32_t j;
        bool_t known = FALSE;

        if ((i > 0 && i_is_space(text[i - 1]) == FALSE && strchr("(<\"'[", text[i - 1]) == NULL)
            || i_link_start(text + i) == FALSE)
        {
            i += 1;
            continue;
        }
        while (i_is_space(text[end]) == FALSE && strchr("<>\"", text[end]) == NULL)
            end += 1;
        while (end > i + 1 && strchr(".,;:!?'])", text[end - 1]) != NULL)
        {
            if (text[end - 1] == ')' && memchr(text + i, '(', end - i) != NULL)
                break;
            end -= 1;
        }
        for (j = 0; j < n; j += 1)
        {
            if (spans[j].url != NULL && spans[j].start < end && spans[j].end > i)
                known = TRUE;
        }
        if (known == FALSE)
        {
            memset(&spans[n], 0, sizeof(spans[n]));
            spans[n].start = i;
            spans[n].end = end;
            spans[n].url = text + i;
            spans[n].url_length = end - i;
            n += 1;
        }
        i = end;
    }
    return n;
}

static real32_t i_measure(const Font *font, const char_t *text, const uint32_t length)
{
    char_t word[CAL_MAX_WORD + 1];
    real32_t width = 0;
    real32_t height = 0;

    memcpy(word, text, length);
    word[length] = '\0';
    font_extents(font, word, -1, &width, &height);
    return width;
}

static uint32_t i_fit(const Font *font, const char_t *text, const uint32_t size,
                      const real32_t limit, real32_t *width)
{
    uint32_t length = size;

    *width = i_measure(font, text, length);
    while (*width > limit)
    {
        uint32_t shorter = (uint32_t)((real32_t)length * limit / *width);

        if (shorter >= length)
            shorter = length - 1;
        while (shorter > 0 && i_inside_letter(text[shorter]) == TRUE)
            shorter -= 1;
        if (shorter == 0)
        {
            shorter = 1;
            while (shorter < length && i_inside_letter(text[shorter]) == TRUE)
                shorter += 1;
            *width = i_measure(font, text, shorter);
            return shorter;
        }
        length = shorter;
        *width = i_measure(font, text, length);
    }
    return length;
}

static bool_t i_add_run(Chat *chat, const Run *run)
{
    if (chat->run_count >= chat->run_size)
    {
        uint32_t size = chat->run_size == 0 ? 256 : chat->run_size * 2;
        Run *runs = (Run *)realloc(chat->runs, size * sizeof(Run));

        if (runs == NULL)
            return FALSE;
        chat->runs = runs;
        chat->run_size = size;
    }
    chat->runs[chat->run_count] = *run;
    chat->run_count += 1;
    return TRUE;
}

static void i_layout_words(Chat *chat, const char_t *text, const Span *spans, const uint32_t nspans,
                           const uint32_t start, const real32_t limit, real32_t *width,
                           real32_t *height)
{
    Font *const *fonts = chat->app->rich_fonts;
    const real32_t space = i_measure(fonts[0], "a a", 3) - i_measure(fonts[0], "aa", 2);
    real32_t x = 0;
    real32_t y = 0;
    uint32_t pos = start;

    *width = 0;
    while (text[pos] != '\0')
    {
        uint32_t next = UINT32_MAX;
        uint32_t length = 0;
        uint32_t i;
        Run run;

        if (text[pos] == '\n')
        {
            x = 0;
            y += chat->line_height;
        }
        else if (text[pos] == ' ' || text[pos] == '\t')
        {
            x += space;
        }
        if (i_is_space(text[pos]) == TRUE)
        {
            pos += 1;
            continue;
        }

        memset(&run, 0, sizeof(run));
        for (i = 0; i < nspans; i += 1)
        {
            if (spans[i].start > pos)
            {
                if (spans[i].start < next)
                    next = spans[i].start;
            }
            else if (spans[i].end > pos)
            {
                run.style |= spans[i].style;
                if (spans[i].url != NULL)
                    run.link = TRUE;
                if (spans[i].end < next)
                    next = spans[i].end;
            }
        }
        while (i_is_space(text[pos + length]) == FALSE && pos + length < next && length < CAL_MAX_WORD)
            length += 1;
        while (length > 1 && i_inside_letter(text[pos + length]) == TRUE)
            length -= 1;

        run.width = i_measure(fonts[run.style], text + pos, length);
        if (x > 0 && x + run.width > limit)
        {
            x = 0;
            y += chat->line_height;
        }
        if (run.width > limit)
            length = i_fit(fonts[run.style], text + pos, length, limit, &run.width);
        run.x = x;
        run.y = y;
        run.start = pos;
        run.length = length;
        if (i_add_run(chat, &run) == FALSE)
            break;
        x += run.width;
        if (x > *width)
            *width = x;
        pos += length;
    }
    *height = y + chat->line_height;
}

static real32_t i_text_limit(const real32_t width)
{
    real32_t limit = (width - CAL_SCROLLBAR - 2 * CAL_BUBBLE_MARGIN) * 0.78f
                     - 2 * CAL_BUBBLE_PADDING * i_scale;

    return limit > 60 ? limit : 60;
}

static bool_t i_is_file(const CalMessage *message)
{
    return (message->file != NULL && message->file[0] != '\0')
                   || (message->remote != NULL && message->remote[0] != '\0')
               ? TRUE : FALSE;
}

static bool_t i_sent_here(const CalMessage *message)
{
    return message->own == TRUE && (message->remote == NULL || message->remote[0] == '\0') ? TRUE : FALSE;
}

static bool_t i_file_ready(const CalMessage *message)
{
    return message->file != NULL && message->file[0] != '\0' && hfile_exists(message->file, NULL) == TRUE
               ? TRUE : FALSE;
}

static void i_size_text(const uint64_t bytes, char_t *out, const uint32_t size)
{
    if (bytes >= 1048576)
        bstd_sprintf(out, size, "%.1f MB", (double)bytes / 1048576.0);
    else
        bstd_sprintf(out, size, "%u KB", (unsigned)((bytes + 1023) / 1024));
}

static void i_file_note(const CalMessage *message, char_t *out, const uint32_t size)
{
    char_t bytes[32];

    if (message->progress == PHIRAP_PROGRESS_FAILED)
        bstd_sprintf(out, size, "%s", i_sent_here(message) == TRUE ? "Not sent" : "Failed. Click to try again");
    else if (message->progress > 0)
        bstd_sprintf(out, size, "%s %u %%", i_sent_here(message) == TRUE ? "Sending" : "Downloading",
                     (unsigned)message->progress);
    else if (i_file_ready(message) == TRUE)
        bstd_sprintf(out, size, "%s", "Click to open");
    else if (i_sent_here(message) == TRUE)
        bstd_sprintf(out, size, "%s", "File moved or deleted");
    else
    {
        i_size_text(message->size, bytes, sizeof(bytes));
        bstd_sprintf(out, size, "Click to download (%s)", bytes);
    }
}

static uint32_t i_caption_start(const char_t *text)
{
    const uint32_t length = (uint32_t)strlen(PHIRAP_PHOTO_LABEL);

    if (strncmp(text, PHIRAP_PHOTO_LABEL, length) != 0)
        return 0;
    return text[length] == ':' && text[length + 1] == ' ' ? length + 2 : length;
}

static void i_image_size(const CalMessage *message, const real32_t limit, Bubble *bubble)
{
    const real32_t largest = CAL_PICTURE_SIZE * i_scale;
    const real32_t max_width = limit < largest ? limit : largest;
    real32_t scale;
    real32_t scale_y;

    bubble->image = FALSE;
    bubble->image_width = 0;
    bubble->image_height = 0;
    if (message->image == NULL || message->image[0] == '\0' || message->image_width == 0
        || message->image_height == 0 || hfile_exists(message->image, NULL) == FALSE)
        return;
    scale = max_width / (real32_t)message->image_width;
    scale_y = largest / (real32_t)message->image_height;
    if (scale_y < scale)
        scale = scale_y;
    if (scale > 1)
        scale = 1;
    bubble->image = TRUE;
    bubble->image_width = (real32_t)message->image_width * scale;
    bubble->image_height = (real32_t)message->image_height * scale;
}

static void i_need_runs(Chat *chat, const uint32_t index, const CalMessage *message)
{
    Bubble *bubble = &chat->bubbles[index];
    real32_t width = 0;
    real32_t height = 0;

    if (bubble->whole == FALSE || bubble->count > 0)
        return;
    bubble->first = chat->run_count;
    i_layout_words(chat, message->text, NULL, 0, 0, i_text_limit(chat->rich_width) * 2, &width, &height);
    bubble->count = chat->run_count - bubble->first;
}

static bool_t i_find_place(const Chat *chat, Place *place)
{
    const uint32_t count = cal_backend_message_count(chat->app->backend, chat->index);
    const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, place->message);
    uint32_t size;
    uint32_t i;

    for (i = 0; i < count && (message == NULL || message->text != place->text); i += 1)
    {
        message = cal_backend_message(chat->app->backend, chat->index, i);
        place->message = i;
    }
    if (message == NULL || message->text != place->text)
        return FALSE;
    size = (uint32_t)strlen(message->text);
    if (place->offset > size)
        place->offset = size;
    return TRUE;
}

static bool_t i_marked(const Chat *chat, Place *from, Place *to)
{
    if (chat->marked == FALSE)
        return FALSE;
    *from = chat->mark_from;
    *to = chat->mark_to;
    if (i_find_place(chat, from) == FALSE || i_find_place(chat, to) == FALSE)
        return FALSE;
    if (from->message > to->message || (from->message == to->message && from->offset > to->offset))
    {
        const Place place = *from;

        *from = *to;
        *to = place;
    }
    return from->message != to->message || from->offset != to->offset ? TRUE : FALSE;
}

static void i_layout_rich(Chat *chat, const real32_t width)
{
    App *app = chat->app;
    const uint32_t count = cal_backend_message_count(app->backend, chat->index);
    const real32_t padding = CAL_BUBBLE_PADDING * i_scale;
    const real32_t limit = i_text_limit(width);
    real32_t y = CAL_BUBBLE_MARGIN;
    real32_t time_width = 0;
    real32_t time_height = 0;
    real32_t unused = 0;
    real32_t note_width = 0;
    real32_t note_height = 0;
    Bubble *bubbles;
    uint32_t i;
    S2Df size;

    chat->resize = FALSE;
    chat->bubble_count = 0;
    chat->run_count = 0;
    if (width < 2)
        return;
    bubbles = (Bubble *)realloc(chat->bubbles, (count + 1) * sizeof(Bubble));
    if (bubbles == NULL)
        return;
    chat->bubbles = bubbles;
    chat->rich_width = width;
    font_extents(app->rich_fonts[0], "Ag", -1, &unused, &chat->line_height);
    font_extents(app->list_small, "00:00", -1, &time_width, &time_height);
    font_extents(app->rich_fonts[0], "Click to download (0000.0 MB)", -1, &note_width, &note_height);

    for (i = 0; i < count; i += 1)
    {
        const CalMessage *message = cal_backend_message(app->backend, chat->index, i);
        Bubble *bubble = &bubbles[i];
        Span spans[CAL_MAX_SPANS];
        uint32_t nspans = i_spans(message, spans);
        real32_t text_width = 0;
        real32_t text_height = 0;

        bubble->first = chat->run_count;
        bubble->whole = FALSE;
        i_image_size(message, limit, bubble);
        bubble->text_top = padding * 0.75f;
        if (bubble->image == TRUE)
        {
            uint32_t start = i_caption_start(message->text);

            bubble->text_top += bubble->image_height + padding * 0.5f;
            if (message->text[start] != '\0')
                i_layout_words(chat, message->text, spans, nspans, start, limit, &text_width,
                               &text_height);
            text_height += bubble->image_height + padding * 0.5f;
            if (bubble->image_width > text_width)
                text_width = bubble->image_width;
        }
        else
        {
            if (nspans == 0)
                font_extents(app->rich_fonts[0], message->text, limit, &text_width, &text_height);
            if (nspans > 0 || text_width > limit + 1)
                i_layout_words(chat, message->text, spans, nspans, 0, limit, &text_width,
                               &text_height);
            else
                bubble->whole = TRUE;
        }
        bubble->count = chat->run_count - bubble->first;
        bubble->file = i_is_file(message);
        if (bubble->file == TRUE)
        {
            text_height += note_height + padding * 0.5f;
            if (note_width > text_width)
                text_width = note_width;
        }
        if (message->own == TRUE && text_width < time_width + CAL_TICKS_WIDTH * i_scale)
            text_width = time_width + CAL_TICKS_WIDTH * i_scale;
        bubble->width = (text_width > time_width ? text_width : time_width) + 2 * padding;
        bubble->height = text_height + time_height + padding * 1.5f;
        bubble->x = message->own == TRUE
                        ? width - CAL_SCROLLBAR - CAL_BUBBLE_MARGIN - bubble->width
                        : (real32_t)CAL_BUBBLE_MARGIN;
        bubble->y = y;
        y += bubble->height + 8 * i_scale;
    }
    chat->bubble_count = count;
    chat->rich_height = y + 2;
    view_content_size(chat->rich, s2df(1, chat->rich_height), s2df(10, chat->line_height));
    view_get_size(chat->rich, &size);
    if (chat->marking == FALSE)
        view_scroll_y(chat->rich, chat->rich_height > size.height ? chat->rich_height - size.height : 0);
    view_update(chat->rich);
}

static void i_draw_mark(const Chat *chat, DCtx *ctx, const Bubble *bubble, const char_t *text,
                        const uint32_t from, const uint32_t to)
{
    const uint32_t size = (uint32_t)strlen(text);
    const uint32_t last = bubble->first + bubble->count;
    const real32_t text_x = bubble->x + CAL_BUBBLE_PADDING * i_scale;
    const real32_t text_y = bubble->y + bubble->text_top;
    uint32_t i;

    for (i = bubble->first; i < last; i += 1)
    {
        const Run *run = &chat->runs[i];
        const Font *font = chat->app->rich_fonts[run->style];
        const uint32_t end = run->start + run->length;
        real32_t left = run->x;
        real32_t right = run->x + run->width;

        if (end > size)
            break;
        if (from >= end || to <= run->start)
            continue;
        if (from > run->start)
            left += i_measure(font, text + run->start, from - run->start);
        if (to < end)
            right = run->x + i_measure(font, text + run->start, to - run->start);
        else if (i + 1 < last && run[1].y == run->y && to > run[1].start)
            right = run[1].x;
        draw_rect(ctx, ekFILL, text_x + left, text_y + run->y, right - left, chat->line_height);
    }
}

static void i_draw_ticks(DCtx *ctx, const real32_t right, const real32_t middle, const uint32_t receipt,
                         const color_t color)
{
    const uint32_t count = receipt >= PHIRAP_RECEIPT_DELIVERED ? 2 : 1;
    uint32_t i;

    draw_line_color(ctx, receipt == PHIRAP_RECEIPT_READ ? color_rgb(130, 255, 160) : color);
    draw_line_width(ctx, 1.8f * i_scale);
    for (i = 0; i < count; i += 1)
    {
        const real32_t x = right - (10 + 5 * (real32_t)i) * i_scale;

        draw_line(ctx, x, middle, x + 3.5f * i_scale, middle + 3.5f * i_scale);
        draw_line(ctx, x + 3.5f * i_scale, middle + 3.5f * i_scale, x + 10 * i_scale,
                  middle - 4 * i_scale);
    }
}

static void i_draw_bubble(Chat *chat, DCtx *ctx, const Bubble *bubble, const CalMessage *message,
                          const uint32_t from, const uint32_t to)
{
    const App *app = chat->app;
    const real32_t padding = CAL_BUBBLE_PADDING * i_scale;
    const real32_t text_x = bubble->x + padding;
    const real32_t text_y = bubble->y + bubble->text_top;
    const bool_t own = message->own;
    const color_t color = own == TRUE ? color_rgb(255, 255, 255)
                                      : gui_alt_color(color_rgb(20, 20, 22), color_rgb(238, 238, 240));
    const color_t link = own == TRUE ? color_rgb(255, 255, 255)
                                     : gui_alt_color(color_rgb(10, 90, 200), color_rgb(130, 190, 255));
    const color_t time = own == TRUE ? color_rgb(222, 234, 255)
                                     : gui_alt_color(color_rgb(95, 95, 100), color_rgb(180, 180, 186));
    const color_t mark = own == TRUE ? color_rgb(4, 44, 112)
                                     : gui_alt_color(color_rgb(160, 200, 255), color_rgb(40, 84, 160));
    const uint32_t size = (uint32_t)strlen(message->text);
    uint32_t i;

    draw_fill_color(ctx, from < to && bubble->count == 0 ? mark : own == TRUE ? gui_alt_color(color_rgb(10, 100, 220), color_rgb(30, 96, 200))
                                     : gui_alt_color(color_rgb(233, 233, 236), color_rgb(58, 58, 63)));
    draw_rndrect(ctx, ekFILL, bubble->x, bubble->y, bubble->width, bubble->height, 14 * i_scale);
    if (from < to)
    {
        draw_fill_color(ctx, mark);
        i_draw_mark(chat, ctx, bubble, message->text, from, to);
    }

    if (bubble->image == TRUE)
    {
        const Image *image = i_picture(chat->app, message, bubble->image_width, bubble->image_height);

        if (image != NULL)
        {
            draw_image(ctx, image, text_x, bubble->y + padding * 0.75f);
        }
        else
        {
            draw_text_width(ctx, -1);
            draw_font(ctx, app->list_small);
            draw_text_color(ctx, time);
            draw_text_align(ctx, ekLEFT, ekTOP);
            draw_text(ctx, "Photo cannot be shown", text_x, bubble->y + padding * 0.75f);
        }
    }

    draw_text_align(ctx, ekLEFT, ekTOP);
    draw_text_halign(ctx, ekLEFT);
    draw_text_trim(ctx, ekELLIPNONE);
    draw_text_color(ctx, color);
    if (bubble->whole == TRUE)
    {
        draw_font(ctx, app->rich_fonts[0]);
        draw_text_width(ctx, i_text_limit(chat->rich_width));
        draw_text(ctx, message->text, text_x, text_y);
    }
    draw_text_width(ctx, -1);
    for (i = bubble->first; bubble->whole == FALSE && i < bubble->first + bubble->count; i += 1)
    {
        const Run *run = &chat->runs[i];
        char_t word[CAL_MAX_WORD + 1];

        if (run->start > size || run->length > size - run->start)
            break;
        memcpy(word, message->text + run->start, run->length);
        word[run->length] = '\0';
        draw_font(ctx, app->rich_fonts[run->style]);
        draw_text_color(ctx, run->link == TRUE ? link : color);
        draw_text(ctx, word, text_x + run->x, text_y + run->y);
        if (run->link == TRUE)
        {
            draw_fill_color(ctx, link);
            draw_rect(ctx, ekFILL, text_x + run->x, text_y + run->y + chat->line_height - 1,
                      run->width, 1);
        }
    }

    if (bubble->file == TRUE)
    {
        char_t note[96];

        i_file_note(message, note, sizeof(note));
        draw_font(ctx, app->rich_fonts[1]);
        draw_text_color(ctx, link);
        draw_text_align(ctx, ekLEFT, ekBOTTOM);
        draw_text(ctx, note, text_x,
                  bubble->y + bubble->height - padding * 0.75f - font_height(app->list_small));
    }

    draw_font(ctx, app->list_small);
    draw_text_color(ctx, time);
    draw_text_align(ctx, ekRIGHT, ekBOTTOM);
    if (own == TRUE && message->receipt > 0)
    {
        draw_text(ctx, message->time, bubble->x + bubble->width - padding - CAL_TICKS_WIDTH * i_scale,
                  bubble->y + bubble->height - padding * 0.4f);
        i_draw_ticks(ctx, bubble->x + bubble->width - padding,
                     bubble->y + bubble->height - padding * 0.4f - font_height(app->list_small) / 2,
                     message->receipt, time);
    }
    else
    {
        draw_text(ctx, message->time, bubble->x + bubble->width - padding,
                  bubble->y + bubble->height - padding * 0.4f);
    }
}

static void i_OnRichDraw(Chat *chat, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    const uint32_t index = i_chat_index(chat->app, chat);
    Place from;
    Place to;
    bool_t marked;
    uint32_t i;

    draw_fill_color(p->ctx, i_page_color());
    draw_rect(p->ctx, ekFILL, p->x, p->y, p->width, p->height);
    if (index >= PHIRAP_MAX_BUDDIES)
        return;
    if (p->width > chat->rich_width + 1 || p->width < chat->rich_width - 1)
        chat->resize = TRUE;
    chat->shown_width = p->width;
    marked = i_marked(chat, &from, &to);
    for (i = 0; i < chat->bubble_count; i += 1)
    {
        const Bubble *bubble = &chat->bubbles[i];
        const CalMessage *message;

        if (bubble->y + bubble->height < p->y)
            continue;
        if (bubble->y > p->y + p->height)
            break;
        message = cal_backend_message(chat->app->backend, index, i);
        if (message == NULL)
            continue;
        if (marked == TRUE && i >= from.message && i <= to.message)
        {
            i_need_runs(chat, i, message);
            i_draw_bubble(chat, p->ctx, bubble, message, i == from.message ? from.offset : 0,
                          i == to.message ? to.offset : UINT32_MAX);
        }
        else
        {
            i_draw_bubble(chat, p->ctx, bubble, message, 0, 0);
        }
    }
}

static void i_OnRichSize(Chat *chat, Event *e)
{
    const EvSize *p = event_params(e, EvSize);

    chat->shown_width = p->width;
    if (chat->app->rich == TRUE && i_chat_index(chat->app, chat) < PHIRAP_MAX_BUDDIES)
        i_layout_rich(chat, p->width);
}

static uint32_t i_bubble_at(const Chat *chat, const real32_t x, const real32_t y)
{
    uint32_t i;

    for (i = 0; i < chat->bubble_count; i += 1)
    {
        const Bubble *bubble = &chat->bubbles[i];

        if (x >= bubble->x && x < bubble->x + bubble->width && y >= bubble->y
            && y < bubble->y + bubble->height)
            return i;
    }
    return CAL_NO_ROW;
}

static void i_link_at(const Chat *chat, const uint32_t index, const real32_t x, const real32_t y,
                      char_t *link)
{
    const CalMessage *message;
    const Bubble *bubble;
    Span spans[CAL_MAX_SPANS];
    uint32_t nspans;
    uint32_t i;
    uint32_t j;
    real32_t text_x;
    real32_t text_y;

    link[0] = '\0';
    if (index >= chat->bubble_count || chat->bubbles[index].count == 0)
        return;
    message = cal_backend_message(chat->app->backend, chat->index, index);
    if (message == NULL)
        return;
    bubble = &chat->bubbles[index];
    text_x = x - bubble->x - CAL_BUBBLE_PADDING * i_scale;
    text_y = y - bubble->y - bubble->text_top;
    for (i = bubble->first; i < bubble->first + bubble->count; i += 1)
    {
        const Run *run = &chat->runs[i];

        if (run->link == FALSE || text_x < run->x || text_x >= run->x + run->width
            || text_y < run->y || text_y >= run->y + chat->line_height)
            continue;
        nspans = i_spans(message, spans);
        for (j = 0; j < nspans; j += 1)
        {
            if (spans[j].url != NULL && spans[j].start <= run->start && spans[j].end > run->start)
            {
                cal_link_clean(spans[j].url, spans[j].url_length, link, CAL_LINK_SIZE);
                return;
            }
        }
    }
}

static uint32_t i_letter_at(const Font *font, const char_t *text, const uint32_t length,
                            const real32_t x)
{
    real32_t before = 0;
    uint32_t pos = 0;

    while (pos < length)
    {
        uint32_t next = pos + 1;
        real32_t after;

        while (next < length && i_inside_letter(text[next]) == TRUE)
            next += 1;
        after = i_measure(font, text, next);
        if (x < (before + after) / 2)
            break;
        before = after;
        pos = next;
    }
    return pos;
}

static bool_t i_place_at(Chat *chat, const real32_t x, const real32_t y, Place *place)
{
    const CalMessage *message;
    const Bubble *bubble;
    const Run *last;
    real32_t text_x;
    real32_t text_y;
    uint32_t index = 0;
    uint32_t size;
    uint32_t i;
    bool_t found = FALSE;

    while (index + 1 < chat->bubble_count && y >= chat->bubbles[index + 1].y)
        index += 1;
    message = index < chat->bubble_count
                  ? cal_backend_message(chat->app->backend, chat->index, index) : NULL;
    if (message == NULL)
        return FALSE;
    i_need_runs(chat, index, message);
    bubble = &chat->bubbles[index];
    size = (uint32_t)strlen(message->text);
    place->message = index;
    place->offset = 0;
    place->text = message->text;
    if (y < bubble->y)
        return TRUE;
    if (bubble->count == 0)
    {
        place->offset = y < bubble->y + bubble->height / 2 ? 0 : size;
        return TRUE;
    }
    text_x = x - bubble->x - CAL_BUBBLE_PADDING * i_scale;
    text_y = y - bubble->y - bubble->text_top;
    last = &chat->runs[bubble->first + bubble->count - 1];
    if (text_y >= last->y + chat->line_height)
        place->offset = size;
    if (text_y < 0 || text_y >= last->y + chat->line_height)
        return TRUE;
    for (i = bubble->first; i < bubble->first + bubble->count; i += 1)
    {
        const Run *run = &chat->runs[i];

        if (run->y > text_y || run->start + run->length > size)
            break;
        if (text_y < run->y + chat->line_height && text_x < run->x)
        {
            if (found == FALSE)
                place->offset = run->start;
            break;
        }
        place->offset = run->start + run->length;
        if (text_y < run->y + chat->line_height)
        {
            found = TRUE;
            if (text_x < run->x + run->width)
            {
                place->offset = run->start + i_letter_at(chat->app->rich_fonts[run->style],
                                                         message->text + run->start, run->length,
                                                         text_x - run->x);
                break;
            }
        }
    }
    return TRUE;
}

static void i_rich_hover(Chat *chat, const char_t *link)
{
    if (strcmp(chat->hover_link, link) == 0)
        return;
    bstd_sprintf(chat->hover_link, sizeof(chat->hover_link), "%s", link);
    view_tooltip(chat->rich, link[0] != '\0' ? chat->hover_link : NULL);
    window_cursor(chat->window, link[0] != '\0' ? ekGUI_CURSOR_HAND : ekGUI_CURSOR_ARROW, NULL, 0, 0);
}

static void i_OnRichMove(Chat *chat, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    char_t link[CAL_LINK_SIZE];

    chat->app->active_at = (uint64_t)time(NULL);
    i_link_at(chat, i_bubble_at(chat, p->x, p->y), p->x, p->y, link);
    i_rich_hover(chat, link);
}

static void i_OnRichExit(Chat *chat, Event *e)
{
    i_rich_hover(chat, "");
    unref(e);
}

static void i_open_link(Chat *chat, const char_t *link)
{
    i_set_status(chat->app, cal_link_open(link) == TRUE ? "Link opened in the browser."
                                                        : "The link could not be opened.");
}

static void i_OnCopyIdle(App *app, Event *e)
{
    if (app->copy_chat != NULL && app->rich == TRUE)
        textview_copy(app->copy_chat->text);
    app->copy_chat = NULL;
    unref(e);
}

static void i_copy_text(Chat *chat, const char_t *text)
{
    textview_clear(chat->text);
    textview_writef(chat->text, text);
    textview_select(chat->text, 0, -1);
    chat->app->copy_chat = chat;
    gui_OnIdle(listener(chat->app, i_OnCopyIdle, App));
    i_set_status(chat->app, "Copied.");
}

static char_t *i_text_between(const Chat *chat, const Place *from, const Place *to, const bool_t names,
                              const bool_t dates)
{
    char_t *text;
    size_t size = 1;
    size_t length = 0;
    uint32_t i;

    for (i = from->message; i <= to->message; i += 1)
    {
        const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, i);

        if (message != NULL)
            size += strlen(message->text) + sizeof(message->sender) + sizeof(message->time) + 32;
    }
    text = (char_t *)malloc(size);
    if (text == NULL)
        return NULL;
    for (i = from->message; i <= to->message; i += 1)
    {
        const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, i);
        size_t start = i == from->message ? from->offset : 0;
        size_t end;

        if (message == NULL)
            continue;
        end = i == to->message ? to->offset : strlen(message->text);
        if (names == TRUE)
        {
            const time_t when = (time_t)message->sent;
            const struct tm *local = dates == TRUE && when > 0 ? localtime(&when) : NULL;
            char_t day[16];

            if (start == strlen(message->text) || end == 0)
                continue;
            day[0] = '\0';
            if (local != NULL)
                strftime(day, sizeof(day), "%Y-%m-%d ", local);
            length += bstd_sprintf(text + length, (uint32_t)(size - length), "%s(%s%s) %s: ",
                                   length > 0 ? "\n" : "", day, message->time,
                                   message->own == TRUE ? "Me" : message->sender);
        }
        memcpy(text + length, message->text + start, end - start);
        length += end - start;
    }
    text[length] = '\0';
    return text;
}

static void i_copy_marked(Chat *chat)
{
    Place from;
    Place to;
    char_t *text;

    if (i_marked(chat, &from, &to) == FALSE)
        return;
    text = i_text_between(chat, &from, &to, from.message != to.message ? TRUE : FALSE, FALSE);
    if (text != NULL && text[0] != '\0')
    {
        i_copy_text(chat, text);
        i_focus_input(chat->app, chat);
    }
    cal_text_free(&text);
}

static void i_OnCopyMarked(Chat *chat, Event *e)
{
    if (chat->app->rich == TRUE)
        i_copy_marked(chat);
    unref(e);
}

static void i_mark_all(Chat *chat)
{
    const uint32_t count = cal_backend_message_count(chat->app->backend, chat->index);
    const CalMessage *first = cal_backend_message(chat->app->backend, chat->index, 0);
    const CalMessage *last = count > 0
                                 ? cal_backend_message(chat->app->backend, chat->index, count - 1) : NULL;

    if (first == NULL || last == NULL)
        return;
    chat->mark_from.message = 0;
    chat->mark_from.offset = 0;
    chat->mark_from.text = first->text;
    chat->mark_to.message = count - 1;
    chat->mark_to.offset = (uint32_t)strlen(last->text);
    chat->mark_to.text = last->text;
    chat->marked = TRUE;
    view_update(chat->rich);
}

static void i_OnMarkAll(Chat *chat, Event *e)
{
    if (chat->app->rich == TRUE)
        i_mark_all(chat);
    unref(e);
}

static void i_OnRichDown(Chat *chat, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);

    chat->mark_done = FALSE;
    if (p->button != ekGUI_MOUSE_LEFT)
        return;
    chat->marking = FALSE;
    if (chat->marked == TRUE)
        view_update(chat->rich);
    chat->marked = FALSE;
    chat->mark_down = v2df(p->x, p->y);
    chat->mark_ready = i_place_at(chat, p->x, p->y, &chat->mark_from);
}

static void i_OnRichDrag(Chat *chat, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    const real32_t step = 2 * chat->line_height;
    const real32_t dx = p->x - chat->mark_down.x;
    const real32_t dy = p->y - chat->mark_down.y;
    V2Df pos;
    S2Df size;

    chat->app->active_at = (uint64_t)time(NULL);
    if (p->button != ekGUI_MOUSE_LEFT || chat->mark_ready == FALSE)
        return;
    if (chat->marking == FALSE && dx > -4 && dx < 4 && dy > -4 && dy < 4)
        return;
    chat->marking = TRUE;
    if (i_place_at(chat, p->x, p->y, &chat->mark_to) == TRUE)
        chat->marked = TRUE;
    view_viewport(chat->rich, &pos, &size);
    if (p->ly < 0 && pos.y > 0)
    {
        view_scroll_y(chat->rich, pos.y > step ? pos.y - step : 0);
    }
    else if (p->ly > size.height && pos.y + size.height < chat->rich_height)
    {
        const real32_t bottom = chat->rich_height - size.height;

        view_scroll_y(chat->rich, pos.y + step < bottom ? pos.y + step : bottom);
    }
    view_update(chat->rich);
}

static void i_OnRichUp(Chat *chat, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    Place from;
    Place to;

    if (p->button != ekGUI_MOUSE_LEFT)
        return;
    chat->mark_done = chat->marking;
    chat->marking = FALSE;
    chat->mark_ready = FALSE;
    if (chat->mark_done == TRUE && i_marked(chat, &from, &to) == TRUE)
        i_set_status(chat->app, CAL_COPY_HINT);
}

static void i_OnCopyMessage(Chat *chat, Event *e)
{
    Place place = chat->menu_place;

    if (chat->app->rich == TRUE && i_find_place(chat, &place) == TRUE)
        i_copy_text(chat, place.text);
    unref(e);
}

static bool_t i_marked_messages(const Chat *chat, Place *from, Place *to)
{
    if (i_marked(chat, from, to) == FALSE)
        return FALSE;
    if (from->message != to->message)
    {
        if (from->offset == strlen(from->text))
            from->message += 1;
        if (to->offset == 0)
            to->message -= 1;
    }
    return from->message <= to->message ? TRUE : FALSE;
}

static void i_delete_messages(Chat *chat, const Place *from, const Place *to)
{
    App *app = chat->app;
    Place first;
    Place last;
    const CalMessage *message = cal_backend_message(app->backend, chat->index, from->message);
    const CalMessage *end = cal_backend_message(app->backend, chat->index, to->message);
    uint32_t count = to->message - from->message + 1;
    char_t text[320];

    if (message == NULL || end == NULL)
        return;
    memset(&first, 0, sizeof(first));
    first.message = from->message;
    first.text = message->text;
    last = first;
    last.message = to->message;
    last.text = end->text;
    if (count == 1)
        bstd_sprintf(text, sizeof(text), "%s", "Delete this message from Phirap?");
    else
        bstd_sprintf(text, sizeof(text), "Delete these %u messages from Phirap?", (unsigned)count);
    bstd_sprintf(text + strlen(text), (uint32_t)(sizeof(text) - strlen(text)), "%s",
                 "\n\nThis cannot be undone. The other person and your phone keep their copy.");
    if (i_ask_delete(chat, text) == FALSE)
        return;
    if (i_find_place(chat, &first) == FALSE || i_find_place(chat, &last) == FALSE
        || last.message < first.message || last.message - first.message + 1 != count)
    {
        i_set_status(app, "The chat has changed. Nothing was deleted.");
        return;
    }
    count = last.message - first.message + 1;
    chat->marked = FALSE;
    if (cal_backend_delete_messages(app->backend, chat->index, first.message, count) == TRUE)
        i_set_status(app, count == 1 ? "Message deleted." : "Messages deleted.");
    else
        i_set_status(app, "The change could not be saved.");
    chat->marking = TRUE;
    i_refresh_chat(chat);
    chat->marking = FALSE;
    view_update(app->list);
}

static void i_OnDeleteMessage(Chat *chat, Event *e)
{
    Place place = chat->menu_place;

    if (chat->app->rich == TRUE && i_find_place(chat, &place) == TRUE)
        i_delete_messages(chat, &place, &place);
    unref(e);
}

static void i_OnRevokeMessage(Chat *chat, Event *e)
{
    App *app = chat->app;
    Place place = chat->menu_place;
    const char_t *problem;

    unref(e);
    if (app->rich == FALSE || i_find_place(chat, &place) == FALSE)
        return;
    problem = cal_backend_revoke_problem(app->backend, chat->index, place.message);
    if (problem != NULL)
    {
        i_show_notice(chat, problem);
        return;
    }
    if (i_ask_delete(chat, "Delete this message for everyone in this chat?\n\n"
                           "It is removed here, on your phone and for the others. They may have read it "
                           "already, and WhatsApp shows them that a message was deleted.") == FALSE)
        return;
    if (i_find_place(chat, &place) == TRUE
        && cal_backend_revoke(app->backend, chat->index, place.message) == TRUE)
        i_set_status(app, "Deleting the message for everyone...");
    else
        i_set_status(app, "The message could not be deleted for everyone.");
}

static void i_delete_marked(Chat *chat)
{
    Place from;
    Place to;

    if (chat->app->rich == TRUE && i_marked_messages(chat, &from, &to) == TRUE)
        i_delete_messages(chat, &from, &to);
}

static void i_OnDeleteMarked(Chat *chat, Event *e)
{
    i_delete_marked(chat);
    unref(e);
}

static void i_OnRichKey(Chat *chat, Event *e)
{
    const EvKey *p = event_params(e, EvKey);

    if (p->modifiers == 0 && p->key == ekKEY_SUPR)
        i_delete_marked(chat);
    else if (p->modifiers == CAL_TAB_KEY && p->key == ekKEY_C)
        i_copy_marked(chat);
    else if (p->modifiers == CAL_TAB_KEY && p->key == ekKEY_A)
        i_mark_all(chat);
}

static void i_OnCopyLink(Chat *chat, Event *e)
{
    if (chat->menu_link[0] != '\0' && chat->app->rich == TRUE)
        i_copy_text(chat, chat->menu_link);
    unref(e);
}

static void i_OnOpenLink(Chat *chat, Event *e)
{
    if (chat->menu_link[0] != '\0')
        i_open_link(chat, chat->menu_link);
    unref(e);
}

static void i_show_picture(Chat *chat, const CalMessage *message)
{
    S2Df screen = gui_resolution();
    uint32_t width;
    uint32_t height;
    Image *image = i_load_picture(message->image, message->own,
                                  screen.width > 0 ? screen.width * 0.85f : 1000,
                                  screen.height > 0 ? screen.height * 0.8f : 700, &width, &height);
    Window *window;
    Layout *layout;
    Panel *panel;
    ImageView *view;

    if (image == NULL)
    {
        i_set_status(chat->app, "This photo cannot be shown.");
        return;
    }
    window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    layout = layout_create(1, 1);
    panel = panel_create();
    view = imageview_create();
    window_title(window, "Photo");
    imageview_size(view, s2df((real32_t)image_width(image), (real32_t)image_height(image)));
    imageview_scale(view, ekGUI_SCALE_NONE);
    imageview_image(view, image);
    layout_imageview(layout, view, 0, 0);
    panel_layout(panel, layout);
    window_panel(window, panel);
    window_modal(window, chat->window);
    window_destroy(&window);
    image_destroy(&image);
}

static bool_t i_ends_with(const char_t *path, const char_t **endings, const uint32_t count)
{
    const char_t *dot = strrchr(path, '.');
    uint32_t i;

    for (i = 0; dot != NULL && i < count; i += 1)
    {
        uint32_t n = 0;

        while (dot[n + 1] != '\0' && tolower((unsigned char)dot[n + 1]) == endings[i][n])
            n += 1;
        if (dot[n + 1] == '\0' && endings[i][n] == '\0')
            return TRUE;
    }
    return FALSE;
}

static void i_open_file(Chat *chat, const char_t *path)
{
    static const char_t *safe[] = {"mp4", "m4v", "mov", "webm", "mkv", "avi", "3gp", "mp3", "ogg",
                                   "oga", "opus", "m4a", "wav", "flac", "aac", "jpg", "jpeg", "png",
                                   "gif", "webp", "pdf", "txt", "csv", "odt", "ods", "odp", "docx",
                                   "xlsx", "pptx"};
    char_t *folder;
    char_t *last;

    if (i_ends_with(path, safe, sizeof(safe) / sizeof(safe[0])) == TRUE)
    {
        i_set_status(chat->app, cal_link_open_file(path) == TRUE ? "File opened."
                                                                 : "The file could not be opened.");
        return;
    }
    folder = cal_text_copy(path);
    if (folder == NULL)
        return;
    last = strrchr(folder, '/');
    if (last == NULL)
        last = strrchr(folder, '\\');
    if (last != NULL && last != folder)
    {
        *last = '\0';
        i_set_status(chat->app, cal_link_open_file(folder) == TRUE
                                    ? "The folder with the file was opened."
                                    : "The folder could not be opened.");
    }
    cal_text_free(&folder);
}

static void i_use_file(Chat *chat, const uint32_t index)
{
    const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, index);

    if (message == NULL)
        return;
    if (i_file_ready(message) == TRUE)
        i_open_file(chat, message->file);
    else if (i_sent_here(message) == TRUE)
        i_set_status(chat->app, "This file was moved or deleted.");
    else if (cal_backend_fetch_file(chat->app->backend, chat->index, index) == TRUE)
        i_set_status(chat->app, "Downloading the file...");
    else
        i_set_status(chat->app, "The file cannot be downloaded. Is this account connected?");
    view_update(chat->rich);
}

static void i_OnRichClick(Chat *chat, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    const uint32_t index = i_bubble_at(chat, p->x, p->y);
    char_t link[CAL_LINK_SIZE];
    Place from;
    Place to;

    if (p->button == ekGUI_MOUSE_LEFT && chat->mark_done == TRUE)
    {
        chat->mark_done = FALSE;
        return;
    }
    i_link_at(chat, index, p->x, p->y, link);
    if (p->button == ekGUI_MOUSE_LEFT && link[0] != '\0')
    {
        i_open_link(chat, link);
    }
    else if (p->button == ekGUI_MOUSE_LEFT && index != CAL_NO_ROW
             && chat->bubbles[index].image == TRUE
             && p->y < chat->bubbles[index].y + chat->bubbles[index].text_top)
    {
        const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, index);

        if (message != NULL)
            i_show_picture(chat, message);
    }
    else if (p->button == ekGUI_MOUSE_LEFT && index != CAL_NO_ROW
             && chat->bubbles[index].file == TRUE)
    {
        i_use_file(chat, index);
    }
    else if (p->button == ekGUI_MOUSE_RIGHT && chat->bubble_count > 0)
    {
        MenuItem *item;
        R2Df frame = window_control_frame(chat->window, guicontrol(chat->rich));
        bool_t own = FALSE;

        if (chat->menu != NULL)
            menu_destroy(&chat->menu);
        chat->menu = menu_create();
        memset(&chat->menu_place, 0, sizeof(chat->menu_place));
        if (index != CAL_NO_ROW)
        {
            const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, index);

            chat->menu_place.message = index;
            chat->menu_place.text = message != NULL ? message->text : NULL;
            own = message != NULL ? message->own : FALSE;
        }
        bstd_sprintf(chat->menu_link, sizeof(chat->menu_link), "%s", link);
        if (i_marked(chat, &from, &to) == TRUE)
        {
            item = menuitem_create();
            menuitem_text(item, "Copy Marked Text");
            menuitem_OnClick(item, listener(chat, i_OnCopyMarked, Chat));
            menu_add_item(chat->menu, item);
        }
        if (index != CAL_NO_ROW)
        {
            item = menuitem_create();
            menuitem_text(item, "Copy Message");
            menuitem_OnClick(item, listener(chat, i_OnCopyMessage, Chat));
            menu_add_item(chat->menu, item);
        }
        item = menuitem_create();
        menuitem_text(item, "Mark Whole Chat");
        menuitem_OnClick(item, listener(chat, i_OnMarkAll, Chat));
        menu_add_item(chat->menu, item);
        if (link[0] != '\0')
        {
            item = menuitem_create();
            menuitem_text(item, "Open Link");
            menuitem_OnClick(item, listener(chat, i_OnOpenLink, Chat));
            menu_add_item(chat->menu, item);
            item = menuitem_create();
            menuitem_text(item, "Copy Link");
            menuitem_OnClick(item, listener(chat, i_OnCopyLink, Chat));
            menu_add_item(chat->menu, item);
        }
        menu_add_item(chat->menu, menuitem_separator());
        if (index != CAL_NO_ROW)
        {
            item = menuitem_create();
            menuitem_text(item, "Delete Message...");
            menuitem_OnClick(item, listener(chat, i_OnDeleteMessage, Chat));
            menu_add_item(chat->menu, item);
            if (own == TRUE && cal_backend_can_send_photo(chat->app->backend, chat->index) == TRUE)
            {
                item = menuitem_create();
                menuitem_text(item, "Delete for Everyone...");
                menuitem_OnClick(item, listener(chat, i_OnRevokeMessage, Chat));
                menu_add_item(chat->menu, item);
            }
        }
        if (i_marked_messages(chat, &from, &to) == TRUE && (from.message != to.message || index == CAL_NO_ROW))
        {
            item = menuitem_create();
            menuitem_text(item, "Delete Marked Messages...");
            menuitem_OnClick(item, listener(chat, i_OnDeleteMarked, Chat));
            menu_add_item(chat->menu, item);
        }
        menu_launch(chat->menu, chat->window, v2df(frame.pos.x + p->lx, frame.pos.y + p->ly));
    }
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
    if (chat->tabbed == TRUE && chat->app->tab_chat != chat && count != chat->rendered)
        chat->behind = TRUE;

    if (chat->app->rich == TRUE)
    {
        const CalBuddy *buddy = cal_backend_buddy(chat->app->backend, index);

        if (count != chat->rendered || buddy->image_version != chat->image_version)
            i_layout_rich(chat, chat->shown_width);
        else
            view_update(chat->rich);
        chat->image_version = buddy->image_version;
        chat->rendered = count;
        return;
    }
    if (count < chat->rendered)
    {
        textview_clear(chat->text);
        chat->rendered = 0;
    }
    for (i = chat->rendered; i < count; i += 1)
    {
        const CalMessage *message = cal_backend_message(chat->app->backend, chat->index, i);
        if (message != NULL)
            i_write_message(chat->text, message);
    }

    chat->rendered = count;
    textview_scroll_caret(chat->text);
}

static void i_write_chats(App *app)
{
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Chat *chat = app->chats[i];

        if (chat == NULL)
            continue;
        i_rich_hover(chat, "");
        chat->marked = FALSE;
        textview_clear(chat->text);
        chat->rendered = 0;
        if (chat->tabbed == FALSE || app->tab_chat == chat)
        {
            panel_visible_layout(chat->body, app->rich == TRUE ? 1 : 0);
            panel_update(chat->body);
        }
        i_refresh_chat(chat);
    }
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

    draw_fill_color(p->ctx, i_page_color());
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
    char_t *text;
    size_t length = current != NULL ? strlen(current) : 0;
    bool_t space = length > 0 && (unsigned char)current[length - 1] > ' '
                           && (unsigned char)current[length - 1] < 0x80
                       ? TRUE : FALSE;

    text = cal_text_format("%s%s%s", current != NULL ? current : "", space == TRUE ? " " : "",
                           emotion);
    if (text == NULL)
        return;
    edit_text(chat->input, text);
    cal_text_free(&text);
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

static void i_OnPhotoSend(PhotoForm *form, Event *e)
{
    const char_t *text = edit_get_text(form->caption);
    uint32_t letters = 0;
    uint32_t i;

    for (i = 0; text != NULL && text[i] != '\0'; i += 1)
    {
        if (i_inside_letter(text[i]) == FALSE)
            letters += 1;
    }
    if (letters > CAL_CAPTION_MAX)
    {
        label_text(form->result, "The text is too long. Please make it shorter.");
    }
    else
    {
        form->text = cal_text_copy(text != NULL ? text : "");
        window_stop_modal(form->window, 1);
    }
    unref(e);
}

static void i_OnPhotoCancel(PhotoForm *form, Event *e)
{
    window_stop_modal(form->window, 0);
    unref(e);
}

static char_t *i_ask_caption(Chat *chat, const Image *image, const char_t *info)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 4);
    Layout *buttons = layout_create(2, 1);
    Panel *panel = panel_create();
    Button *send = i_new_button();
    Button *cancel = i_new_button();
    PhotoForm form;

    form.window = window;
    form.caption = i_new_edit();
    form.result = i_new_label();
    form.text = NULL;

    window_title(window, image != NULL ? "Send Photo" : "Send File");
    if (image != NULL)
    {
        ImageView *view = imageview_create();

        imageview_size(view, s2df(420 * i_scale, 340 * i_scale));
        imageview_scale(view, ekGUI_SCALE_NONE);
        imageview_image(view, image);
        layout_imageview(layout, view, 0, 0);
    }
    else
    {
        Label *label = i_new_label();

        label_multiline(label, TRUE);
        label_width(label, 420 * i_scale);
        label_text(label, info);
        layout_label(layout, label, 0, 0);
        layout_hsize(layout, 0, 420 * i_scale);
    }
    edit_phtext(form.caption, "Add a text (optional)");
    label_text(form.result, "");
    button_text(send, "Send");
    button_OnClick(send, listener(&form, i_OnPhotoSend, PhotoForm));
    button_text(cancel, "Cancel");
    button_OnClick(cancel, listener(&form, i_OnPhotoCancel, PhotoForm));

    layout_button(buttons, cancel, 0, 0);
    layout_button(buttons, send, 1, 0);
    layout_hmargin(buttons, 0, 8);
    layout_edit(layout, form.caption, 0, 1);
    layout_label(layout, form.result, 0, 2);
    layout_layout(layout, buttons, 0, 3);
    layout_halign(layout, 0, 2, ekJUSTIFY);
    layout_halign(layout, 0, 3, ekRIGHT);
    layout_vmargin(layout, 0, 10);
    layout_vmargin(layout, 1, 6);
    layout_vmargin(layout, 2, 6);
    layout_margin(layout, 14);
    panel_layout(panel, layout);
    window_panel(window, panel);
    window_defbutton(window, send);
    window_focus(window, guicontrol(form.caption));
    window_modal(window, chat->window);
    window_destroy(&window);
    return form.text;
}

static void i_OnNoticeClose(Window *window, Event *e)
{
    window_stop_modal(window, 1);
    unref(e);
}

static void i_show_notice(Chat *chat, const char_t *text)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 2);
    Panel *panel = panel_create();
    Label *label = i_new_label();
    Button *close = i_new_button();

    window_title(window, "Phirap");
    label_multiline(label, TRUE);
    label_width(label, 360 * i_scale);
    label_text(label, text);
    button_text(close, "OK");
    button_OnClick(close, listener(window, i_OnNoticeClose, Window));
    layout_label(layout, label, 0, 0);
    layout_button(layout, close, 0, 1);
    layout_halign(layout, 0, 1, ekRIGHT);
    layout_vmargin(layout, 0, 14);
    layout_margin(layout, 16);
    panel_layout(panel, layout);
    window_panel(window, panel);
    window_defbutton(window, close);
    window_modal(window, chat->window);
    window_destroy(&window);
    i_set_status(chat->app, text);
}

static void i_OnDeleteYes(Window *window, Event *e)
{
    window_stop_modal(window, CAL_DELETE_YES);
    unref(e);
}

static bool_t i_ask_delete(Chat *chat, const char_t *text)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 2);
    Layout *buttons = layout_create(2, 1);
    Panel *panel = panel_create();
    Label *label = i_new_label();
    Button *yes = i_new_button();
    Button *cancel = i_new_button();
    uint32_t answer;

    window_title(window, "Delete");
    label_multiline(label, TRUE);
    label_width(label, 360 * i_scale);
    label_text(label, text);
    button_text(yes, "Delete");
    button_text(cancel, "Cancel");
    button_width(yes, 100 * i_scale);
    button_width(cancel, 100 * i_scale);
    button_OnClick(yes, listener(window, i_OnDeleteYes, Window));
    button_OnClick(cancel, listener(window, i_OnNoticeClose, Window));
    layout_label(layout, label, 0, 0);
    layout_button(buttons, yes, 0, 0);
    layout_button(buttons, cancel, 1, 0);
    layout_hmargin(buttons, 0, 8);
    layout_layout(layout, buttons, 0, 1);
    layout_halign(layout, 0, 1, ekRIGHT);
    layout_vmargin(layout, 0, 14);
    layout_margin(layout, 16);
    panel_layout(panel, layout);
    window_panel(window, panel);
    window_defbutton(window, cancel);
    window_focus(window, guicontrol(cancel));
    answer = window_modal(window, chat->window);
    window_destroy(&window);
    return answer == CAL_DELETE_YES ? TRUE : FALSE;
}

static char_t *i_usable_photo(const char_t *path)
{
    Buffer *buffer = NULL;
    file_type_t type = ekOTHERFILE;
    char_t converted[1200];
    char_t *result = NULL;
    Image *image = NULL;

    if (hfile_exists(path, &type) == FALSE || type == ekDIRECTORY)
        return NULL;
    buffer = hfile_buffer(path, NULL);
    if (buffer == NULL)
        return NULL;
    if (cal_webp_check(buffer_data(buffer), buffer_size(buffer)) == FALSE)
    {
        result = cal_text_copy(path);
    }
    else if (buffer_size(buffer) <= CAL_PICTURE_MAX_BYTES)
    {
        image = cal_webp_image(buffer_data(buffer), buffer_size(buffer), CAL_PICTURE_MAX_SIDE);
        if (image != NULL && image_codec(image, ekJPG) == TRUE
            && cal_backend_sent_photo_path(converted, sizeof(converted)) == TRUE
            && image_to_file(image, converted, NULL) == TRUE)
            result = cal_text_copy(converted);
        if (image != NULL)
            image_destroy(&image);
    }
    buffer_destroy(&buffer);
    return result;
}

static bool_t i_is_xmpp_chat(Chat *chat)
{
    const Backend *backend = chat->app->backend;
    const uint32_t index = i_chat_index(chat->app, chat);
    const CalAccount *account = NULL;

    if (index < PHIRAP_MAX_BUDDIES)
        account = cal_backend_account(backend, cal_backend_buddy_account(backend, index));
    return account != NULL && i_protocol_index(account->protocol) == 0 ? TRUE : FALSE;
}

static char_t *i_reduced_photo(const char_t *path, uint32_t *width, uint32_t *height)
{
    Buffer *buffer = hfile_buffer(path, NULL);
    Image *image = NULL;
    Image *upright = NULL;
    char_t target[1200];
    char_t *result = NULL;

    if (buffer == NULL)
        return NULL;
    if (buffer_size(buffer) <= CAL_PICTURE_MAX_BYTES
        && i_photo_is_complete(buffer_data(buffer), buffer_size(buffer), CAL_PICTURE_MAX_SIDE,
                               buffer_size(buffer) / 2) == TRUE)
    {
        if (buffer_data(buffer)[0] == 0x89 && buffer_size(buffer) <= CAL_XMPP_PNG_BYTES
            && *width <= CAL_XMPP_PHOTO_SIDE && *height <= CAL_XMPP_PHOTO_SIDE)
            result = cal_text_copy(path);
        else
            image = image_from_data(buffer_data(buffer), buffer_size(buffer));
    }
    if (image != NULL)
    {
        upright = cal_photo_upright(image, cal_photo_orientation(buffer_data(buffer), buffer_size(buffer)),
                                    CAL_XMPP_PHOTO_SIDE);
        image_destroy(&image);
    }
    buffer_destroy(&buffer);
    if (upright != NULL)
    {
        if (image_codec(upright, ekJPG) == TRUE
            && cal_backend_sent_photo_path(target, sizeof(target)) == TRUE
            && image_to_file(upright, target, NULL) == TRUE)
        {
            *width = image_width(upright);
            *height = image_height(upright);
            result = cal_text_copy(target);
        }
        image_destroy(&upright);
    }
    return result;
}

static void i_offer_photo(Chat *chat, const char_t *chosen)
{
    char_t *path = i_usable_photo(chosen);
    char_t *caption = NULL;
    uint32_t width = 0;
    uint32_t height = 0;
    Image *image = i_load_picture(path, TRUE, 420 * i_scale, 340 * i_scale, &width, &height);

    if (image == NULL)
    {
        i_show_notice(chat, "This file cannot be sent as a photo. "
                            "Choose a JPG, PNG or WebP picture of up to 10 MB.");
    }
    else if (width + height > 10000 || width > height * 20 || height > width * 20)
    {
        i_show_notice(chat, "This picture is too large, too long or too narrow to be sent as a photo.");
    }
    else
    {
        caption = i_ask_caption(chat, image, "");
        if (caption != NULL && i_is_xmpp_chat(chat) == TRUE)
        {
            char_t *reduced = i_reduced_photo(path, &width, &height);

            cal_text_free(&path);
            path = reduced;
        }
        if (caption != NULL && path == NULL)
        {
            i_show_notice(chat, "The photo could not be prepared for sending.");
        }
        else if (caption != NULL)
        {
            if (cal_backend_send_photo(chat->app->backend, i_chat_index(chat->app, chat), path,
                                       width, height, caption) == TRUE)
            {
                cal_backend_store(chat->app->backend);
                i_refresh_chat(chat);
                i_set_status(chat->app, "Photo sent");
            }
            else
            {
                i_show_notice(chat, "The photo could not be sent. Is this account connected?");
            }
        }
    }
    if (image != NULL)
        image_destroy(&image);
    cal_text_free(&caption);
    cal_text_free(&path);
    i_focus_input(chat->app, chat);
}

static byte_t *i_video_frame(const char_t *path, uint32_t *size)
{
    CalProcess *process = cal_process_video_frame(path);
    byte_t *data = NULL;
    uint32_t used = 0;
    uint32_t room = 0;
    bool_t more = process != NULL ? TRUE : FALSE;
    bool_t failed = FALSE;

    *size = 0;
    while (more == TRUE)
    {
        unsigned int count = 0;

        if (room - used < 65536)
        {
            byte_t *larger = room < CAL_PICTURE_MAX_BYTES ? (byte_t *)realloc(data, room + 1048576) : NULL;

            if (larger != NULL)
            {
                data = larger;
                room += 1048576;
            }
            else
            {
                failed = TRUE;
                used = 0;
                if (data == NULL)
                    break;
            }
        }
        if (cal_process_read(process, data + used, 65536, &count) == 0 || count == 0)
            more = FALSE;
        used += count;
    }
    cal_process_finish(&process);
    if (used == 0 || failed == TRUE)
    {
        free(data);
        return NULL;
    }
    *size = used;
    return data;
}

static char_t *i_save_poster(const Image *image, const uint32_t orientation, const uint32_t side)
{
    Image *upright = cal_photo_upright(image, orientation, side);
    char_t target[1200];
    char_t *result = NULL;

    if (upright == NULL)
        return NULL;
    if (image_codec(upright, ekJPG) == TRUE
        && cal_backend_sent_photo_path(target, sizeof(target)) == TRUE
        && image_to_file(upright, target, NULL) == TRUE)
        result = cal_text_copy(target);
    image_destroy(&upright);
    return result;
}

static void i_video_poster(const char_t *path, char_t **poster, char_t **thumbnail)
{
    uint32_t size = 0;
    byte_t *data = cal_mp4_cover(path, &size);

    if (data != NULL && i_photo_is_complete(data, size, CAL_PICTURE_MAX_SIDE, size / 2) == FALSE)
    {
        free(data);
        data = NULL;
    }
    if (data == NULL)
        data = i_video_frame(path, &size);
    if (data != NULL && size <= CAL_PICTURE_MAX_BYTES
        && i_photo_is_complete(data, size, CAL_PICTURE_MAX_SIDE, size / 2) == TRUE)
    {
        Image *image = image_from_data(data, size);

        if (image != NULL)
        {
            const uint32_t orientation = cal_photo_orientation(data, size);

            *poster = i_save_poster(image, orientation, CAL_POSTER_SIDE);
            *thumbnail = i_save_poster(image, orientation, CAL_THUMBNAIL_SIDE);
            image_destroy(&image);
        }
    }
    free(data);
}

static void i_offer_file(Chat *chat, const char_t *path)
{
    static const char_t *photos[] = {"jpg", "jpeg", "png", "webp"};
    static const char_t *videos[] = {"mp4", "m4v", "mov"};
    const char_t *name = strrchr(path, '/');
    file_type_t type = ekOTHERFILE;
    uint64_t size = 0;
    char_t bytes[32];
    char_t *info;
    char_t *caption;
    CalFile file;

    if (cal_backend_otr_state(chat->app->backend, i_chat_index(chat->app, chat)) != ekCAL_OTR_OFF)
    {
        i_show_notice(chat, "Files cannot be sent in an encrypted conversation: OTR encrypts only text, "
                            "and the file would be readable on the server.");
        return;
    }
    if (bfile_lstat(path, &type, &size, NULL, NULL) == FALSE || type == ekDIRECTORY || size == 0)
    {
        i_show_notice(chat, "This cannot be sent. Choose a file that is not empty; "
                            "folders have to be packed into a ZIP file first.");
        return;
    }
    if (size <= CAL_PICTURE_MAX_BYTES && i_ends_with(path, photos, 4) == TRUE)
    {
        i_offer_photo(chat, path);
        return;
    }
    if (size > CAL_FILE_MAX_BYTES)
    {
        i_show_notice(chat, "This file is too large. Files can have up to 2 GB.");
        return;
    }

    memset(&file, 0, sizeof(file));
    file.path = path;
    file.size = size;
    if (i_ends_with(path, videos, 3) == TRUE)
        file.video = cal_mp4_info(path, &file.seconds, &file.width, &file.height);
    if (name == NULL)
        name = strrchr(path, '\\');
    i_size_text(size, bytes, sizeof(bytes));
    info = cal_text_format("%s %s\n%s", file.video == TRUE ? "🎬" : "📄",
                           name != NULL ? name + 1 : path, bytes);
    caption = i_ask_caption(chat, NULL, info != NULL ? info : path);
    cal_text_free(&info);
    if (caption != NULL)
    {
        char_t *poster = NULL;
        char_t *thumbnail = NULL;

        if (file.video == TRUE && i_is_xmpp_chat(chat) == FALSE)
            i_video_poster(path, &poster, &thumbnail);
        file.caption = caption;
        file.poster = poster;
        file.thumbnail = thumbnail;
        if (cal_backend_send_file(chat->app->backend, i_chat_index(chat->app, chat), &file) == TRUE)
        {
            cal_backend_store(chat->app->backend);
            i_refresh_chat(chat);
            i_set_status(chat->app, "Sending the file...");
        }
        else
        {
            i_show_notice(chat, "The file could not be sent. Is this account connected?");
        }
        cal_text_free(&thumbnail);
        cal_text_free(&poster);
        cal_text_free(&caption);
    }
    i_focus_input(chat->app, chat);
}

static void i_OnChatPhoto(Chat *chat, Event *e)
{
    const char_t *chosen = comwin_open_file(chat->window, "Choose a file", NULL, 0, NULL, NULL);
    char_t *path = cal_text_copy(chosen);

    if (path != NULL && path[0] != '\0')
        i_offer_file(chat, path);
    cal_text_free(&path);
    unref(e);
}

static void i_OnDropIdle(App *app, Event *e)
{
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Chat *chat = app->chats[i];

        if (chat != NULL && chat->dropped != NULL)
        {
            char_t *path = chat->dropped;

            chat->dropped = NULL;
            if (cal_backend_can_send_photo(app->backend, i_chat_index(app, chat)) == FALSE)
                i_show_notice(chat, "This build of Phirap cannot send files in this chat.");
            else if (path[0] != '\0')
                i_offer_file(chat, path);
            else
                i_show_notice(chat, "Only files from this computer can be dropped here. "
                                    "Save it first, then drop the file.");
            cal_text_free(&path);
            break;
        }
    }
    unref(e);
}

static void i_OnDrop(void *data, const char *path)
{
    Chat *chat = (Chat *)data;

    cal_text_free(&chat->dropped);
    chat->dropped = cal_text_copy(path);
    gui_OnIdle(listener(chat->app, i_OnDropIdle, App));
}

static char_t *i_trimmed(const char_t *text)
{
    const char_t *start = text != NULL ? text : "";
    char_t *copy;
    size_t length;

    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')
        start += 1;
    copy = cal_text_copy(start);
    if (copy == NULL)
        return NULL;
    length = strlen(copy);
    while (length > 0 && strchr(" \t\r\n", copy[length - 1]) != NULL)
        length -= 1;
    copy[length] = '\0';
    return copy;
}

static void i_OnTidyInput(App *app, Event *e)
{
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Chat *chat = app->chats[i];
        const char_t *current;
        char_t *text;

        if (chat == NULL || chat->tidy == FALSE)
            continue;
        chat->tidy = FALSE;
        current = edit_get_text(chat->input);
        text = i_trimmed(current);
        if (text != NULL && current != NULL && strcmp(text, current) != 0)
        {
            edit_text(chat->input, text);
            edit_select(chat->input, -1, -1);
        }
        cal_text_free(&text);
    }
    unref(e);
}

static void i_OnChatSend(Chat *chat, Event *e)
{
    char_t *text;
    uint32_t index = i_chat_index(chat->app, chat);

    if (cal_keys_shift_enter() != 0)
    {
        unref(e);
        return;
    }
    chat->tidy = TRUE;
    gui_OnIdle(listener(chat->app, i_OnTidyInput, App));
    if (index >= PHIRAP_MAX_BUDDIES)
    {
        i_set_status(chat->app, "That buddy is no longer available.");
        unref(e);
        return;
    }

    text = i_trimmed(edit_get_text(chat->input));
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
            else if (cal_backend_otr_state(chat->app->backend, index) == ekCAL_OTR_ENDED)
                i_show_notice(chat, "Not sent: the contact has ended the encryption.\n\n"
                                    "Choose Encrypt Again or Continue Without Encryption "
                                    "in the Conversation menu, then send the message again.");
            else
                i_set_status(chat->app, "Message could not be sent.");
        }
    }

    cal_text_free(&text);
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

static void i_raise_window(Window *window)
{
    V2Df origin = window_get_origin(window);

    window_hide(window);
    window_show(window);
    if (origin.x != 0 || origin.y != 0)
        window_origin(window, origin);
}

static void i_chat_title(App *app, Chat *chat, char_t *title, const uint32_t size)
{
    const uint32_t index = i_chat_index(app, chat);
    const CalBuddy *buddy = cal_backend_buddy(app->backend, index);
    const CalAccount *account;

    title[0] = '\0';
    if (buddy == NULL)
        return;
    account = cal_backend_account(app->backend, cal_backend_buddy_account(app->backend, index));
    bstd_sprintf(title, size, "%s - %s", buddy->name[0] != '\0' ? buddy->name : buddy->handle,
                 i_protocol_name(account != NULL ? account->protocol : NULL));
}

static bool_t i_is_waiting(const App *app, const Chat *chat)
{
    return i_waiting_count(app, chat->account, chat->handle) > 0 ? TRUE : FALSE;
}

static uint32_t i_selected_tab(const App *app)
{
    uint32_t i;

    for (i = 0; i < app->ntabs; i += 1)
    {
        if (app->tabs[i] == app->tab_chat)
            return i;
    }
    return 0;
}

static void i_select_tab(App *app, Chat *chat)
{
    char_t title[320];
    uint32_t tab;

    if (app->tab_chat != chat)
    {
        if (app->tab_chat != NULL)
        {
            i_rich_hover(app->tab_chat, "");
            layout_show_row(app->tab_pages, i_selected_tab(app) + 1, FALSE);
        }
        app->tab_chat = chat;
        tab = i_selected_tab(app);
        layout_show_row(app->tab_pages, tab + 1, TRUE);
        layout_vexpand(app->tab_pages, tab + 1);
        panel_visible_layout(chat->body, app->rich == TRUE ? 1 : 0);
        layout_update(app->tab_pages);
        window_defbutton(app->tab_window, chat->send);
        i_chat_title(app, chat, title, sizeof(title));
        window_title(app->tab_window, title);
        if (chat->behind == TRUE)
        {
            chat->behind = FALSE;
            chat->resize = TRUE;
            textview_scroll_caret(chat->text);
        }
        view_update(app->tab_bar);
    }
    i_focus_input(app, chat);
}

static void i_add_tab(App *app, Chat *chat, Panel *page)
{
    const uint32_t row = app->ntabs + 1;

    if (app->tab_chat != NULL)
        layout_show_row(app->tab_pages, i_selected_tab(app) + 1, FALSE);
    layout_insert_row(app->tab_pages, row);
    layout_vexpand(app->tab_pages, row);
    layout_panel(app->tab_pages, page, 0, row);
    app->tabs[app->ntabs] = chat;
    app->ntabs += 1;
    i_select_tab(app, chat);
}

static void i_step_tab(App *app, const bool_t forward)
{
    const uint32_t tab = i_selected_tab(app);

    if (app->ntabs < 2)
        return;
    if (forward == TRUE)
        i_select_tab(app, app->tabs[(tab + 1) % app->ntabs]);
    else
        i_select_tab(app, app->tabs[(tab + app->ntabs - 1) % app->ntabs]);
}

static void i_tab_space(App *app, TabSpace *space)
{
    const real32_t least = CAL_TAB_MIN * i_scale;
    const real32_t most = CAL_TAB_MAX * i_scale;
    const uint32_t selected = i_selected_tab(app);
    S2Df size;

    view_get_size(app->tab_bar, &size);
    space->full = size.width;
    space->arrows = (real32_t)app->ntabs * least > size.width ? TRUE : FALSE;
    space->left = space->arrows == TRUE ? CAL_TAB_ARROW * i_scale : 0;
    space->count = app->ntabs;
    if (space->arrows == TRUE)
    {
        const real32_t room = size.width - 2 * space->left;

        space->count = room > least ? (uint32_t)(room / least) : 1;
        if (space->count > app->ntabs)
            space->count = app->ntabs;
    }
    space->width = (size.width - 2 * space->left) / (real32_t)(space->count > 0 ? space->count : 1);
    if (space->width > most)
        space->width = most;
    if (app->tab_first + space->count > app->ntabs)
        app->tab_first = app->ntabs - space->count;
    if (selected < app->tab_first)
        app->tab_first = selected;
    else if (selected >= app->tab_first + space->count)
        app->tab_first = selected + 1 - space->count;
}

static uint32_t i_tab_at(App *app, const real32_t x, bool_t *on_close)
{
    TabSpace space;
    uint32_t tab;
    real32_t inside;

    *on_close = FALSE;
    i_tab_space(app, &space);
    if (x < space.left || space.width <= 0)
        return CAL_NO_ROW;
    tab = (uint32_t)((x - space.left) / space.width);
    if (tab >= space.count)
        return CAL_NO_ROW;
    inside = x - space.left - (real32_t)tab * space.width;
    if (inside >= space.width - CAL_TAB_ARROW * i_scale)
        *on_close = TRUE;
    return app->tab_first + tab;
}

static void i_draw_tab(App *app, DCtx *ctx, const uint32_t tab, const real32_t x, const real32_t width)
{
    Chat *chat = app->tabs[tab];
    const uint32_t index = i_chat_index(app, chat);
    const CalBuddy *buddy = cal_backend_buddy(app->backend, index);
    const real32_t height = CAL_TAB_HEIGHT * i_scale;
    const real32_t middle = height / 2;
    const real32_t cross = 4 * i_scale;
    const real32_t cross_x = x + width - CAL_TAB_ARROW * i_scale / 2;
    const real32_t text_x = x + 26 * i_scale;
    const bool_t waiting = i_is_waiting(app, chat);
    real32_t text_width = x + width - CAL_TAB_ARROW * i_scale - text_x;

    if (chat == app->tab_chat || tab == app->tab_hover)
    {
        draw_fill_color(ctx, chat == app->tab_chat ? color_rgba(70, 130, 220, 90)
                                                   : color_rgba(128, 128, 128, 50));
        draw_rndrect(ctx, ekFILL, x + 1, 2, width - 2, height - 4, 6 * i_scale);
    }
    if (buddy == NULL)
        return;
    i_draw_status(ctx, cal_backend_buddy_status(app->backend, index), x + 14 * i_scale, middle,
                  5 * i_scale);
    if (waiting == TRUE)
    {
        text_width -= (CAL_BIRD_TAB + 4) * i_scale;
        draw_image(ctx, app->bird_tab, x + width - (CAL_TAB_ARROW + CAL_BIRD_TAB) * i_scale,
                   middle - CAL_BIRD_TAB * i_scale / 2);
    }
    draw_font(ctx, waiting == TRUE ? app->rich_fonts[1] : app->list_font);
    draw_text_color(ctx, gui_label_color());
    draw_text_width(ctx, text_width > 12 ? text_width : 12);
    draw_text(ctx, buddy->name[0] != '\0' ? buddy->name : buddy->handle, text_x, middle);
    if (tab == app->tab_hover && app->tab_hover_close == TRUE)
    {
        draw_fill_color(ctx, color_rgba(128, 128, 128, 110));
        draw_circle(ctx, ekFILL, cross_x, middle, 10 * i_scale);
    }
    draw_line_color(ctx, i_soft_color());
    draw_line_width(ctx, 1.6f * i_scale);
    draw_line(ctx, cross_x - cross, middle - cross, cross_x + cross, middle + cross);
    draw_line(ctx, cross_x - cross, middle + cross, cross_x + cross, middle - cross);
}

static void i_draw_tab_arrow(const App *app, DCtx *ctx, const real32_t x, const bool_t forward,
                             const uint32_t from, const uint32_t to)
{
    const real32_t middle = CAL_TAB_HEIGHT * i_scale / 2;
    const real32_t size = 5 * i_scale;
    const real32_t tip = forward == TRUE ? x + size / 2 : x - size / 2;
    const real32_t back = forward == TRUE ? x - size / 2 : x + size / 2;
    uint32_t i;

    draw_line_color(ctx, i_soft_color());
    draw_line_width(ctx, 2 * i_scale);
    draw_line(ctx, back, middle - size, tip, middle);
    draw_line(ctx, tip, middle, back, middle + size);
    for (i = from; i < to; i += 1)
    {
        if (i_is_waiting(app, app->tabs[i]) == TRUE)
        {
            draw_fill_color(ctx, color_rgb(225, 45, 45));
            draw_circle(ctx, ekFILL, x, 7 * i_scale, 4 * i_scale);
            break;
        }
    }
}

static void i_OnTabDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    TabSpace space;
    uint32_t i;

    draw_fill_color(p->ctx, i_page_color());
    draw_rect(p->ctx, ekFILL, 0, 0, p->width, p->height);
    if (app->ntabs == 0)
        return;
    i_tab_space(app, &space);
    draw_text_align(p->ctx, ekLEFT, ekCENTER);
    draw_text_trim(p->ctx, ekELLIPEND);
    for (i = 0; i < space.count; i += 1)
        i_draw_tab(app, p->ctx, app->tab_first + i, space.left + (real32_t)i * space.width, space.width);
    if (space.arrows == TRUE)
    {
        i_draw_tab_arrow(app, p->ctx, space.left / 2, FALSE, 0, app->tab_first);
        i_draw_tab_arrow(app, p->ctx, space.full - space.left / 2, TRUE,
                         app->tab_first + space.count, app->ntabs);
    }
}

static void i_tab_hover(App *app, const uint32_t tab, const bool_t on_close)
{
    const CalBuddy *buddy = NULL;

    if (tab == app->tab_hover && on_close == app->tab_hover_close)
        return;
    app->tab_hover = tab;
    app->tab_hover_close = on_close;
    if (tab < app->ntabs)
        buddy = cal_backend_buddy(app->backend, i_chat_index(app, app->tabs[tab]));
    if (buddy == NULL)
        view_tooltip(app->tab_bar, NULL);
    else if (on_close == TRUE)
        view_tooltip(app->tab_bar, "Close this chat");
    else
        view_tooltip(app->tab_bar, buddy->name[0] != '\0' ? buddy->name : buddy->handle);
    view_update(app->tab_bar);
}

static void i_OnTabMove(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    bool_t on_close;
    const uint32_t tab = i_tab_at(app, p->x, &on_close);

    i_tab_hover(app, tab, on_close);
}

static void i_OnTabExit(App *app, Event *e)
{
    i_tab_hover(app, CAL_NO_ROW, FALSE);
    unref(e);
}

static void i_OnTabCloseIdle(App *app, Event *e)
{
    Chat *chat = app->tab_closing;

    app->tab_closing = NULL;
    if (chat != NULL)
        i_remove_chat(app, chat);
    if (app->tab_chat != NULL)
        i_focus_input(app, app->tab_chat);
    unref(e);
}

static void i_close_tab_later(App *app, Chat *chat)
{
    if (chat == NULL || app->tab_closing != NULL)
        return;
    app->tab_closing = chat;
    gui_OnIdle(listener(app, i_OnTabCloseIdle, App));
}

static void i_OnTabClick(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    bool_t on_close;
    const uint32_t tab = i_tab_at(app, p->x, &on_close);

    if (tab < app->ntabs)
    {
        if (p->button == ekGUI_MOUSE_MIDDLE || (p->button == ekGUI_MOUSE_LEFT && on_close == TRUE))
            i_close_tab_later(app, app->tabs[tab]);
        else if (p->button == ekGUI_MOUSE_LEFT)
            i_select_tab(app, app->tabs[tab]);
        return;
    }
    if (p->button == ekGUI_MOUSE_LEFT && app->tab_chat != NULL)
    {
        TabSpace space;
        const uint32_t selected = i_selected_tab(app);

        i_tab_space(app, &space);
        if (space.arrows == TRUE && p->x < space.left && selected > 0)
            i_select_tab(app, app->tabs[selected - 1]);
        else if (space.arrows == TRUE && p->x >= space.full - space.left && selected + 1 < app->ntabs)
            i_select_tab(app, app->tabs[selected + 1]);
        else
            i_focus_input(app, app->tab_chat);
    }
}

static void i_OnTabCloseKey(App *app, Event *e)
{
    i_close_tab_later(app, app->tab_chat);
    unref(e);
}

static void i_OnTabNextKey(App *app, Event *e)
{
    i_step_tab(app, TRUE);
    unref(e);
}

static void i_OnTabPreviousKey(App *app, Event *e)
{
    i_step_tab(app, FALSE);
    unref(e);
}

static void i_OnTabsClose(App *app, Event *e)
{
    i_close_tabs(app);
    unref(e);
}

static void i_OnTabDrop(void *data, const char *path)
{
    App *app = (App *)data;

    if (app->tab_chat != NULL)
        i_OnDrop(app->tab_chat, path);
}

static void i_create_tab_window(App *app)
{
    Panel *panel = panel_create();
    uint32_t width = 0;
    uint32_t height = 0;

    app->tab_window = window_create(ekWINDOW_STDRES);
    app->tab_bar = view_create();
    app->tab_pages = layout_create(1, 1);
    app->tab_chat = NULL;
    app->tab_first = 0;
    app->tab_hover = CAL_NO_ROW;
    app->tab_hover_close = FALSE;
    app->ntabs = 0;
    view_size(app->tab_bar, s2df(CAL_CHAT_WIDTH * i_scale, CAL_TAB_HEIGHT * i_scale));
    view_OnDraw(app->tab_bar, listener(app, i_OnTabDraw, App));
    view_OnMove(app->tab_bar, listener(app, i_OnTabMove, App));
    view_OnExit(app->tab_bar, listener(app, i_OnTabExit, App));
    view_OnClick(app->tab_bar, listener(app, i_OnTabClick, App));
    layout_view(app->tab_pages, app->tab_bar, 0, 0);
    layout_tabstop(app->tab_pages, 0, 0, FALSE);
    panel_layout(panel, i_layout_with_log(app, app->tab_window,
                                          i_layout_with_bar(&app->tab_menu, app, NULL, app->tab_pages),
                                          CAL_CHAT_WIDTH));
    window_panel(app->tab_window, panel);
    window_origin(app->tab_window, i_chat_origin(app));
    window_OnClose(app->tab_window, listener(app, i_OnTabsClose, App));
    window_hotkey(app->tab_window, ekKEY_W, CAL_TAB_KEY, listener(app, i_OnTabCloseKey, App));
    window_hotkey(app->tab_window, ekKEY_PAGEDOWN, CAL_TAB_KEY, listener(app, i_OnTabNextKey, App));
    window_hotkey(app->tab_window, ekKEY_PAGEUP, CAL_TAB_KEY, listener(app, i_OnTabPreviousKey, App));
    app->tab_scale = i_scale;
    if (cal_settings_window_size(ekCAL_WINDOW_TABS, &width, &height) == TRUE)
        i_saved_size(app->tab_window, width, height);
    else
        i_window_size(app->tab_window, CAL_CHAT_WIDTH + 24, 640 + CAL_TAB_HEIGHT);
    cal_drop_enable(view_native(app->tab_bar), i_OnTabDrop, app);
}

static void i_open_chat(App *app, const uint32_t index)
{
    Font *font;
    Chat *chat;
    Panel *panel;
    Layout *layout;
    Layout *plain;
    Layout *rich;
    Layout *toolbar;
    Layout *bottom;
    Button *emotion;
    Button *send;
    char_t title[320];
    const bool_t photos = cal_backend_can_send_photo(app->backend, index);
    uint32_t width = 0;
    uint32_t height = 0;
    bool_t tabbed;
    uint32_t slot = CAL_MAX_CHATS;
    uint32_t i;
    const CalBuddy *buddy = cal_backend_buddy(app->backend, index);

    if (buddy == NULL)
        return;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] == NULL)
        {
            if (slot == CAL_MAX_CHATS)
                slot = i;
            continue;
        }
        if (i_chat_index(app, app->chats[i]) != index)
            continue;
        i_raise_window(app->chats[i]->window);
        if (app->chats[i]->tabbed == TRUE)
            i_select_tab(app, app->chats[i]);
        else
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
    tabbed = cal_settings_tabs();
    if (tabbed == TRUE && app->tab_window == NULL)
        i_create_tab_window(app);
    chat->tabbed = tabbed;
    chat->window = tabbed == TRUE ? app->tab_window : window_create(ekWINDOW_STDRES);
    chat->header = view_create();
    view_size(chat->header, s2df(CAL_CHAT_WIDTH * i_scale, (real32_t)i_row_height() + 8));
    view_OnDraw(chat->header, listener(chat, i_OnChatHeader, Chat));
    view_OnClick(chat->header, listener(chat, i_OnHeaderClick, Chat));
    chat->text = i_new_textview();
    chat->rich = view_custom(TRUE, TRUE);
    chat->body = panel_create();
    chat->input = i_new_multiline();
    chat->writer = i_new_label();
    label_text(chat->writer, "");
    label_color(chat->writer, i_soft_color());
    emotion = i_new_button();
    send = i_new_button();

    chat->send = send;
    if (tabbed == FALSE)
    {
        i_chat_title(app, chat, title, sizeof(title));
        window_title(chat->window, title);
        window_origin(chat->window, i_chat_origin(app));
        window_OnClose(chat->window, listener(chat, i_OnChatClose, Chat));
    }

    textview_size(chat->text, s2df(CAL_CHAT_WIDTH * i_scale, 280 * i_scale));
    view_size(chat->rich, s2df(CAL_CHAT_WIDTH * i_scale, 280 * i_scale));
    view_scroll_visible(chat->rich, FALSE, TRUE);
    view_OnDraw(chat->rich, listener(chat, i_OnRichDraw, Chat));
    view_OnSize(chat->rich, listener(chat, i_OnRichSize, Chat));
    view_OnMove(chat->rich, listener(chat, i_OnRichMove, Chat));
    view_OnExit(chat->rich, listener(chat, i_OnRichExit, Chat));
    view_OnClick(chat->rich, listener(chat, i_OnRichClick, Chat));
    view_OnDown(chat->rich, listener(chat, i_OnRichDown, Chat));
    view_OnDrag(chat->rich, listener(chat, i_OnRichDrag, Chat));
    view_OnUp(chat->rich, listener(chat, i_OnRichUp, Chat));
    view_OnKeyDown(chat->rich, listener(chat, i_OnRichKey, Chat));
    font = i_large_font();
    textview_fsize(chat->text, i_large_size());
    textview_editable(chat->text, FALSE);
    textview_wrap(chat->text, TRUE);
    edit_font(chat->input, font);
    edit_height(chat->input, font_height(font) * CAL_INPUT_LINES + 14);
    button_font(emotion, font);
    font_destroy(&font);
    edit_phtext(chat->input, "Type a message");
    button_text(emotion, "🙂 Emotions");
    button_width(emotion, 150 * i_scale);
    button_OnClick(emotion, listener(chat, i_OnChatEmotion, Chat));
    button_text(send, "Send");
    button_width(send, 80 * i_scale);
    button_OnClick(send, listener(chat, i_OnChatSend, Chat));

    layout = layout_create(1, 4);
    toolbar = layout_create(photos == TRUE ? 3 : 2, 1);
    bottom = layout_create(2, 1);
    layout_view(layout, chat->header, 0, 0);
    plain = layout_create(1, 1);
    rich = layout_create(1, 1);
    layout_textview(plain, chat->text, 0, 0);
    layout_view(rich, chat->rich, 0, 0);
    panel_layout(chat->body, plain);
    panel_layout(chat->body, rich);
    panel_visible_layout(chat->body, app->rich == TRUE ? 1 : 0);
    layout_panel(layout, chat->body, 0, 1);
    layout_layout(layout, toolbar, 0, 2);
    layout_layout(layout, bottom, 0, 3);
    layout_vmargin(layout, 0, 6);
    layout_button(toolbar, emotion, 0, 0);
    if (photos == TRUE)
    {
        Button *photo = i_new_button();

        font = i_large_font();
        button_font(photo, font);
        font_destroy(&font);
        button_text(photo, "📎 Attach");
        button_width(photo, 120 * i_scale);
        button_OnClick(photo, listener(chat, i_OnChatPhoto, Chat));
        layout_button(toolbar, photo, 1, 0);
        layout_halign(toolbar, 1, 0, ekLEFT);
        layout_hmargin(toolbar, 0, 6);
    }
    else
    {
        layout_halign(toolbar, 0, 0, ekLEFT);
    }
    layout_label(toolbar, chat->writer, photos == TRUE ? 2 : 1, 0);
    layout_halign(toolbar, photos == TRUE ? 2 : 1, 0, ekJUSTIFY);
    layout_hmargin(toolbar, photos == TRUE ? 1 : 0, 10);
    layout_hexpand(toolbar, photos == TRUE ? 2 : 1);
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
    if (tabbed == TRUE)
    {
        const bool_t first = app->ntabs == 0 ? TRUE : FALSE;

        panel_layout(panel, layout);
        app->chats[slot] = chat;
        i_add_tab(app, chat, panel);
        cal_drop_refresh(view_native(chat->rich));
        cal_spell_enable(view_native(chat->rich));
        i_refresh_chat(chat);
        if (first == TRUE)
        {
            app->tab_opened = window_get_client_size(app->tab_window);
            window_show(app->tab_window);
        }
        else
        {
            i_raise_window(app->tab_window);
        }
        i_focus_input(app, chat);
        return;
    }

    panel_layout(panel, i_layout_with_log(app, chat->window,
                                          i_layout_with_bar(&chat->bar, app, chat, layout),
                                          CAL_CHAT_WIDTH));
    window_panel(chat->window, panel);
    window_defbutton(chat->window, send);
    if (photos == TRUE)
        cal_drop_enable(view_native(chat->rich), i_OnDrop, chat);
    cal_spell_enable(view_native(chat->rich));
    chat->scale = i_scale;
    if (i_good_size(buddy->chat_width, buddy->chat_height) == TRUE)
        i_saved_size(chat->window, buddy->chat_width, buddy->chat_height);
    else if (cal_settings_window_size(ekCAL_WINDOW_CHAT, &width, &height) == TRUE)
        i_saved_size(chat->window, width, height);
    else
        i_window_size(chat->window, CAL_CHAT_WIDTH + 24, 640);
    chat->opened = window_get_client_size(chat->window);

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
    if (p->key == ekKEY_RETURN || p->key == ekKEY_NUMRET)
    {
        if (row < app->nrows)
            i_open_chat(app, app->rows[row]);
        return;
    }
    if (p->key == ekKEY_UP)
    {
        row = row == CAL_NO_ROW || row == 0 ? 0 : row - 1;
    }
    else if (p->key == ekKEY_DOWN)
    {
        row = row == CAL_NO_ROW ? 0 : row + 1;
        if (row >= app->nrows)
            row = app->nrows - 1;
    }
    else if (p->key == ekKEY_HOME)
    {
        row = 0;
    }
    else if (p->key == ekKEY_END)
    {
        row = app->nrows - 1;
    }
    else
    {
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
    static const char_t *names[] = {"telegram", "whatsapp"};
    uint32_t i;
    uint32_t j;

    if (protocol == NULL)
        return 0;
    for (j = 0; j < 2; j += 1)
    {
        for (i = 0; protocol[i] != '\0' && tolower((unsigned char)protocol[i]) == names[j][i]; i += 1)
        {
        }
        if (protocol[i] == '\0' && names[j][i] == '\0')
            return j + 1;
    }
    return 0;
}

static const char_t *i_protocol_name(const char_t *protocol)
{
    static const char_t *names[] = {"XMPP", "Telegram", "WhatsApp"};

    return names[i_protocol_index(protocol)];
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
    if (app->tab_window != NULL)
        view_update(app->tab_bar);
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

static cal_phone_t i_telegram_identity(TelegramLogin *form, const char_t *text, char_t *hint,
                                       const uint32_t size)
{
    const uint32_t selected = popup_get_selected(form->country);
    uint32_t country = selected == 0 || selected == UINT32_MAX ? CAL_NO_COUNTRY : selected - 1;
    cal_phone_t result;
    uint32_t n = 0;

    while (*text == ' ')
        text += 1;
    if (strchr(text, ':') != NULL)
    {
        while (*text != '\0' && *text != ' ' && n + 1 < sizeof(form->identity))
            form->identity[n++] = *text++;
        form->identity[n] = '\0';
        if (form->identity[0] >= '0' && form->identity[0] <= '9')
        {
            bstd_sprintf(hint, size, "%s", "This is a bot token. Click Next to log in as the bot.");
            return ekCAL_PHONE_GOOD;
        }
        bstd_sprintf(hint, size, "%s", "This is not a phone number. Use only digits, like 081 234 5678.");
        return ekCAL_PHONE_WRONG;
    }

    result = cal_phone_read(text, &country, form->identity, sizeof(form->identity), hint, size);
    if (country != CAL_NO_COUNTRY && country + 1 != selected)
        popup_selected(form->country, country + 1);
    return result;
}

static void i_phone_changed(TelegramLogin *form, const char_t *text)
{
    char_t hint[256];

    if (form->fixed == TRUE || form->accepted == TRUE
        || (form->shown != ekCAL_LOGIN_IDLE && form->shown != ekCAL_LOGIN_FAILED))
        return;
    form->warned[0] = '\0';
    i_telegram_identity(form, text != NULL ? text : "", hint, sizeof(hint));
    label_text(form->info, hint);
}

static void i_OnPhoneText(TelegramLogin *form, Event *e)
{
    const EvText *p = event_params(e, EvText);

    i_phone_changed(form, p->text);
}

static void i_OnPhoneCountry(TelegramLogin *form, Event *e)
{
    const char_t *text = edit_get_text(form->phone);
    const uint32_t selected = popup_get_selected(form->country);

    i_phone_changed(form, text);
    if (popup_get_selected(form->country) != selected)
        label_text(form->info, "Your number starts with the code of another country. "
                               "Delete the + and the country code first, or keep this country.");
    unref(e);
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
    layout_show_row(form->layout, 1, form->fixed == FALSE && state != ekCAL_LOGIN_CODE
                                         && state != ekCAL_LOGIN_PASSWORD);
    layout_show_row(form->layout, 2, state != ekCAL_LOGIN_CODE && state != ekCAL_LOGIN_PASSWORD);
    layout_show_row(form->layout, 3, state == ekCAL_LOGIN_CODE);
    layout_show_row(form->layout, 4, state == ekCAL_LOGIN_PASSWORD);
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

    if (form->fixed == FALSE)
    {
        char_t hint[256];
        const cal_phone_t result = i_telegram_identity(form, edit_get_text(form->phone), hint,
                                                       sizeof(hint));

        if (result == ekCAL_PHONE_EMPTY || result == ekCAL_PHONE_WRONG)
        {
            label_text(form->info, hint);
            window_focus(form->window, guicontrol(form->phone));
            return;
        }
        if (result == ekCAL_PHONE_UNUSUAL && strcmp(form->warned, form->identity) != 0)
        {
            bstd_sprintf(form->warned, sizeof(form->warned), "%s", form->identity);
            bstd_sprintf(hint, sizeof(hint),
                         "%s has an unusual length for this country. Is a digit missing, or one too many? "
                         "If the number is right, click Next again.", form->identity);
            label_text(form->info, hint);
            window_focus(form->window, guicontrol(form->phone));
            return;
        }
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
    Label *country_label;
    Label *phone_label;
    Label *code_label;
    Label *password_label;
    Button *cancel;
    Panel *panel;
    TelegramLogin form;
    uint32_t i;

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
    layout = layout_create(2, 6);
    buttons = layout_create(2, 1);
    country_label = i_new_label();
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
    form.country = popup_create();
    form.phone = i_new_edit();
    form.code = i_new_edit();
    form.password = i_new_edit();
    form.next = i_new_button();
    form.shown = ekCAL_LOGIN_IDLE;

    window_title(window, "Log in to Telegram");
    label_multiline(form.info, TRUE);
    label_width(form.info, 340 * i_scale);
    label_text(country_label, "Country:");
    popup_add_elem(form.country, "Choose your country...", NULL);
    for (i = 0; i < cal_phone_countries(); i += 1)
        popup_add_elem(form.country, cal_phone_country(i), NULL);
    popup_list_height(form.country, 12);
    popup_selected(form.country, 0);
    label_text(phone_label, "Phone number:");
    label_text(code_label, "Login code:");
    label_text(password_label, "Password:");
    edit_width(form.phone, 340 * i_scale);
    edit_width(form.code, 340 * i_scale);
    edit_width(form.password, 340 * i_scale);
    edit_phtext(form.phone, "081 234 5678");
    edit_phtext(form.code, "12345");
    edit_passmode(form.password, TRUE);
    if (account != NULL)
    {
        form.fixed = TRUE;
        bstd_sprintf(form.identity, sizeof(form.identity), "%s", account->jid);
        edit_text(form.phone, strchr(account->jid, ':') != NULL ? "(bot)" : account->jid);
        edit_editable(form.phone, FALSE);
    }
    popup_OnSelect(form.country, listener(&form, i_OnPhoneCountry, TelegramLogin));
    edit_OnFilter(form.phone, listener(&form, i_OnPhoneText, TelegramLogin));
    button_text(cancel, "Cancel");
    button_width(form.next, 130 * i_scale);
    button_width(cancel, 90 * i_scale);
    button_OnClick(form.next, listener(&form, i_OnLoginNext, TelegramLogin));
    button_OnClick(cancel, listener(&form, i_OnLoginCancel, TelegramLogin));

    layout_label(layout, form.info, 1, 0);
    layout_label(layout, country_label, 0, 1);
    layout_popup(layout, form.country, 1, 1);
    layout_label(layout, phone_label, 0, 2);
    layout_edit(layout, form.phone, 1, 2);
    layout_label(layout, code_label, 0, 3);
    layout_edit(layout, form.code, 1, 3);
    layout_label(layout, password_label, 0, 4);
    layout_edit(layout, form.password, 1, 4);
    layout_button(buttons, form.next, 0, 0);
    layout_button(buttons, cancel, 1, 0);
    layout_hmargin(buttons, 0, 6);
    layout_layout(layout, buttons, 1, 5);
    layout_halign(layout, 1, 0, ekJUSTIFY);
    layout_halign(layout, 1, 5, ekRIGHT);
    layout_vsize(layout, 0, 64 * i_scale);
    layout_hsize(layout, 0, 110 * i_scale);
    layout_hmargin(layout, 0, 8);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 6);
    layout_vmargin(layout, 4, 12);
    layout_margin(layout, 14);

    i_login_show(&form, ekCAL_LOGIN_IDLE, account != NULL
                     ? "Click Next to log in again."
                     : "Choose your country and enter your phone number. Telegram then sends you a code.");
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

static void i_OnCodeDraw(WhatsappLink *form, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    const CalPairing *pairing = form->pairing;
    real32_t cell;
    real32_t left;
    real32_t top;
    uint32_t row;

    draw_fill_color(p->ctx, color_rgb(255, 255, 255));
    draw_rect(p->ctx, ekFILL, 0, 0, p->width, p->height);
    if (pairing == NULL || pairing->state != ekCAL_LOGIN_CODE || pairing->code == NULL
        || pairing->side == 0)
        return;
    cell = (real32_t)(uint32_t)((p->width < p->height ? p->width : p->height)
                                / (real32_t)pairing->side);
    if (cell < 1)
        cell = 1;
    left = (real32_t)(uint32_t)((p->width - cell * (real32_t)pairing->side) / 2);
    top = (real32_t)(uint32_t)((p->height - cell * (real32_t)pairing->side) / 2);
    draw_antialias(p->ctx, FALSE);
    draw_fill_color(p->ctx, color_rgb(0, 0, 0));
    for (row = 0; row < pairing->side; row += 1)
    {
        const char_t *bits = pairing->code + row * pairing->side;
        uint32_t col = 0;

        while (col < pairing->side)
        {
            uint32_t end = col;

            while (end < pairing->side && bits[end] == '1')
                end += 1;
            if (end > col)
                draw_rect(p->ctx, ekFILL, left + (real32_t)col * cell, top + (real32_t)row * cell,
                          (real32_t)(end - col) * cell, cell);
            col = end + 1;
        }
    }
    draw_antialias(p->ctx, TRUE);
}

static void i_link_show(WhatsappLink *form)
{
    const cal_login_state_t state = form->pairing->state;

    form->shown = state;
    form->version = form->pairing->version;
    bstd_sprintf(form->note, sizeof(form->note), "%s", form->pairing->note);
    if (state == ekCAL_LOGIN_CODE)
        label_text(form->info, "1. Open WhatsApp on your phone.\n"
                               "2. Open Settings, then Linked devices.\n"
                               "3. Tap \"Link a device\" and point the phone at this code.");
    else
        label_text(form->info, form->note);
    cell_enabled(form->again, state == ekCAL_LOGIN_FAILED ? TRUE : FALSE);
    view_update(form->view);
}

static void i_link_poll(WhatsappLink *form)
{
    cal_backend_pairing_poll(form->pairing);
    if (form->pairing->state == form->shown && form->pairing->version == form->version
        && strcmp(form->pairing->note, form->note) == 0)
        return;
    if (form->pairing->state != form->shown && form->pairing->note[0] != '\0')
        i_log(form->app, form->pairing->note);
    i_link_show(form);
    if (form->pairing->state == ekCAL_LOGIN_READY)
        window_stop_modal(form->window, 1);
}

static void i_OnLinkAgain(WhatsappLink *form, Event *e)
{
    cal_backend_pairing_close(&form->pairing, FALSE);
    form->pairing = cal_backend_pairing_start();
    i_link_show(form);
    unref(e);
}

static void i_OnLinkCancel(WhatsappLink *form, Event *e)
{
    window_stop_modal(form->window, 0);
    unref(e);
}

static bool_t i_save_whatsapp_account(App *app, const CalPairing *pairing)
{
    const uint32_t count = cal_backend_account_count(app->backend);
    CalAccount account;
    uint32_t index;
    uint32_t n;

    for (index = 0; index < count; index += 1)
    {
        const CalAccount *saved = cal_backend_account(app->backend, index);

        if (i_protocol_index(saved->protocol) == 2 && strcmp(saved->jid, pairing->jid) == 0)
        {
            account = *saved;
            bstd_sprintf(account.server, sizeof(account.server), "%s", pairing->folder);
            if (cal_backend_account_update(app->backend, index, &account) == FALSE)
                return FALSE;
            i_connect_account(app, index);
            return TRUE;
        }
    }

    memset(&account, 0, sizeof(account));
    account.name[0] = '+';
    for (n = 0; pairing->jid[n] >= '0' && pairing->jid[n] <= '9' && n + 2 < sizeof(account.name); n += 1)
        account.name[n + 1] = pairing->jid[n];
    bstd_sprintf(account.protocol, sizeof(account.protocol), "%s", "WhatsApp");
    bstd_sprintf(account.jid, sizeof(account.jid), "%s", pairing->jid);
    bstd_sprintf(account.server, sizeof(account.server), "%s", pairing->folder);
    account.auto_connect = TRUE;
    index = cal_backend_account_add(app->backend, &account);
    if (index == PHIRAP_MAX_ACCOUNTS)
        return FALSE;
    i_connect_account(app, index);
    return TRUE;
}

static bool_t i_whatsapp_link(App *app, Window *parent)
{
    Window *window;
    Layout *layout;
    Layout *buttons;
    Button *again;
    Button *cancel;
    Panel *panel;
    CalPairing *pairing;
    WhatsappLink form;
    bool_t linked;

    if (cal_backend_whatsapp_available() == FALSE)
    {
        i_set_status(app, "WhatsApp support is not available in this build. It needs Go when building.");
        return FALSE;
    }

    window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    layout = layout_create(1, 3);
    buttons = layout_create(2, 1);
    again = i_new_button();
    cancel = i_new_button();
    panel = panel_create();
    memset(&form, 0, sizeof(form));
    form.app = app;
    form.window = window;
    form.view = view_create();
    form.info = i_new_label();

    window_title(window, "Link WhatsApp");
    label_multiline(form.info, TRUE);
    label_width(form.info, 380 * i_scale);
    view_size(form.view, s2df(CAL_CODE_SIZE * i_scale, CAL_CODE_SIZE * i_scale));
    view_OnDraw(form.view, listener(&form, i_OnCodeDraw, WhatsappLink));
    button_text(again, "Try Again");
    button_text(cancel, "Cancel");
    button_width(again, 110 * i_scale);
    button_width(cancel, 90 * i_scale);
    button_OnClick(again, listener(&form, i_OnLinkAgain, WhatsappLink));
    button_OnClick(cancel, listener(&form, i_OnLinkCancel, WhatsappLink));

    layout_label(layout, form.info, 0, 0);
    layout_view(layout, form.view, 0, 1);
    layout_button(buttons, again, 0, 0);
    layout_button(buttons, cancel, 1, 0);
    form.again = layout_cell(buttons, 0, 0);
    layout_hmargin(buttons, 0, 6);
    layout_layout(layout, buttons, 0, 2);
    layout_halign(layout, 0, 0, ekJUSTIFY);
    layout_halign(layout, 0, 1, ekCENTER);
    layout_halign(layout, 0, 2, ekRIGHT);
    layout_vsize(layout, 0, 72 * i_scale);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 12);
    layout_margin(layout, 14);

    panel_layout(panel, i_layout_with_log(app, window, layout, 400));
    window_panel(window, panel);
    form.pairing = cal_backend_pairing_start();
    i_link_show(&form);
    i_log(app, "WhatsApp link window opened.");

    app->link_form = &form;
    window_modal(window, parent != NULL ? parent : app->window);
    app->link_form = NULL;
    pairing = form.pairing;
    form.pairing = NULL;
    i_release_log(app, window);
    window_destroy(&window);

    linked = pairing->state == ekCAL_LOGIN_READY ? TRUE : FALSE;
    if (linked == TRUE)
    {
        CalPairing copy = *pairing;

        cal_backend_pairing_close(&pairing, TRUE);
        linked = i_save_whatsapp_account(app, &copy);
        if (linked == FALSE)
            i_set_status(app, "The phone was linked, but the account could not be saved. "
                              "Remove Phirap under Linked devices on the phone.");
    }
    else
    {
        cal_backend_pairing_close(&pairing, FALSE);
        i_log(app, "WhatsApp was not linked.");
    }
    return linked;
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

static bool_t i_edit_linked_account(App *app, Window *parent, const uint32_t index)
{
    const CalAccount *account = cal_backend_account(app->backend, index);
    const bool_t whatsapp = i_protocol_index(account->protocol) == 2 ? TRUE : FALSE;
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

    window_title(window, whatsapp == TRUE ? "Edit WhatsApp account" : "Edit Telegram account");
    label_text(name_label, "Name:");
    edit_text(form.name, account->name);
    edit_width(form.name, 340 * i_scale);
    button_text(form.auto_connect, "Connect automatically on startup");
    button_state(form.auto_connect, account->auto_connect == TRUE ? ekGUI_ON : ekGUI_OFF);
    label_text(form.result, "");
    button_text(login, whatsapp == TRUE ? "Link Again..." : "Log In Again...");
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
        return whatsapp == TRUE ? i_whatsapp_link(app, parent) : i_telegram_login(app, parent, index);
    return form.accepted;
}

static void i_OnProtocolChoice(ProtocolForm *form, Event *e)
{
    const Button *sender = event_sender(e, Button);

    if (sender == form->telegram)
        form->protocol = "Telegram";
    else if (sender == form->whatsapp)
        form->protocol = "WhatsApp";
    else if (sender == form->xmpp)
        form->protocol = "XMPP";
    window_stop_modal(form->window, 1);
    unref(e);
}

static bool_t i_add_account(App *app, Window *parent)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(2, 5);
    Label *question = i_new_label();
    Label *telegram_text = i_new_label();
    Label *whatsapp_text = i_new_label();
    Label *xmpp_text = i_new_label();
    Button *telegram = i_new_button();
    Button *whatsapp = i_new_button();
    Button *xmpp = i_new_button();
    Button *cancel = i_new_button();
    Panel *panel = panel_create();
    ProtocolForm form;
    bool_t added = FALSE;

    form.window = window;
    form.telegram = telegram;
    form.whatsapp = whatsapp;
    form.xmpp = xmpp;
    form.protocol = NULL;

    window_title(window, "Add account");
    label_text(question, "Add:");
    label_text(telegram_text, "Log in with your phone number");
    label_text(whatsapp_text, "Scan a code with your phone");
    label_text(xmpp_text, "Log in with your chat address, like name@server.com");
    button_text(telegram, "Telegram");
    button_text(whatsapp, "WhatsApp");
    button_text(xmpp, "XMPP");
    button_text(cancel, "Cancel");
    button_width(telegram, 110 * i_scale);
    button_width(whatsapp, 110 * i_scale);
    button_width(xmpp, 110 * i_scale);
    button_OnClick(telegram, listener(&form, i_OnProtocolChoice, ProtocolForm));
    button_OnClick(whatsapp, listener(&form, i_OnProtocolChoice, ProtocolForm));
    button_OnClick(xmpp, listener(&form, i_OnProtocolChoice, ProtocolForm));
    button_OnClick(cancel, listener(&form, i_OnProtocolChoice, ProtocolForm));

    layout_label(layout, question, 0, 0);
    layout_button(layout, telegram, 0, 1);
    layout_label(layout, telegram_text, 1, 1);
    layout_button(layout, whatsapp, 0, 2);
    layout_label(layout, whatsapp_text, 1, 2);
    layout_button(layout, xmpp, 0, 3);
    layout_label(layout, xmpp_text, 1, 3);
    layout_button(layout, cancel, 1, 4);
    layout_halign(layout, 1, 4, ekRIGHT);
    layout_hmargin(layout, 0, 10);
    layout_vmargin(layout, 0, 8);
    layout_vmargin(layout, 1, 8);
    layout_vmargin(layout, 2, 8);
    layout_vmargin(layout, 3, 14);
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
        else if (i_protocol_index(form.protocol) == 2)
            added = i_whatsapp_link(app, parent);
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
        if (i_protocol_index(account->protocol) != 0)
            accepted = i_edit_linked_account(form->app, form->window, row);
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

static void i_load_bird(Image **bird, const uint32_t side)
{
    const uint32_t size = (uint32_t)((real32_t)side * i_scale);
    Image *image = image_from_data(i_TRAY_PNG, (uint32_t)sizeof(i_TRAY_PNG));

    if (*bird != NULL)
        image_destroy(bird);
    *bird = image_scale(image, size, size);
    image_destroy(&image);
}

static void i_list_fonts(App *app)
{
    uint32_t i;

    i_load_bird(&app->bird_list, CAL_BIRD_LIST);
    i_load_bird(&app->bird_tab, CAL_BIRD_TAB);

    if (app->list_font != NULL)
        font_destroy(&app->list_font);
    if (app->list_small != NULL)
        font_destroy(&app->list_small);
    app->list_font = i_large_font();
    app->list_small = font_system((font_regular_size() - 1) * i_scale, 0);
    for (i = 0; i < 4; i += 1)
    {
        if (app->rich_fonts[i] != NULL)
            font_destroy(&app->rich_fonts[i]);
        app->rich_fonts[i] = font_system(i_large_size(), ((i & 1) != 0 ? ekFBOLD : 0)
                                                             | ((i & 2) != 0 ? ekFITALIC : 0));
    }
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
            i_write_chats(form->app);
            label_text(form->result, "Saved. Restart to see the size everywhere.");
            cell_enabled(form->restart, TRUE);
            i_log(form->app, "Text size changed.");
        }
        else
        {
            label_text(form->result, "Could not save the settings.");
        }
    }
    unref(e);
}

static void i_OnTheme(SettingsForm *form, Event *e)
{
    uint32_t theme = popup_get_selected(form->theme);

    if (theme < 3 && theme != cal_settings_theme())
    {
        if (cal_settings_set_theme(theme) == TRUE)
        {
            label_text(form->result, "Saved. Restart to see the new theme.");
            cell_enabled(form->restart, TRUE);
        }
        else
        {
            label_text(form->result, "Could not save the settings.");
        }
    }
    unref(e);
}

static void i_OnRestart(SettingsForm *form, Event *e)
{
    form->restart_now = TRUE;
    window_stop_modal(form->window, 1);
    unref(e);
}

static void i_OnMessageStyle(SettingsForm *form, Event *e)
{
    bool_t rich = popup_get_selected(form->style) == 1 ? FALSE : TRUE;

    if (rich != form->app->rich)
    {
        form->app->rich = rich;
        i_write_chats(form->app);
        label_text(form->result, cal_settings_set_rich(rich) == TRUE
                                     ? "Saved." : "Could not save the settings.");
    }
    unref(e);
}

static void i_OnConversations(SettingsForm *form, Event *e)
{
    const bool_t tabs = popup_get_selected(form->chats) == 1 ? FALSE : TRUE;

    if (tabs != cal_settings_tabs())
        label_text(form->result, cal_settings_set_tabs(tabs) == TRUE
                                     ? "Saved. Chats that are already open stay as they are."
                                     : "Could not save the settings.");
    unref(e);
}

static void i_OnColumn(SettingsForm *form, Event *e)
{
    const uint32_t column = popup_get_selected(form->column);

    if (column <= ekCAL_COLUMN_ACCOUNT && column != form->app->column)
    {
        form->app->column = column;
        view_update(form->app->list);
        label_text(form->result, cal_settings_set_column(column) == TRUE
                                     ? "Saved." : "Could not save the settings.");
    }
    unref(e);
}

static uint32_t i_waiting_index(App *app, const Waiting *waiting)
{
    const uint32_t count = cal_backend_buddy_count(app->backend);
    uint32_t i;

    for (i = 0; i < count; i += 1)
    {
        const CalBuddy *buddy = cal_backend_buddy(app->backend, i);

        if (buddy != NULL && buddy->account == waiting->account
            && strcmp(buddy->handle, waiting->handle) == 0)
            return i;
    }
    return PHIRAP_MAX_BUDDIES;
}

static void i_remove_waiting(App *app, const uint32_t index)
{
    app->nwaiting -= 1;
    memmove(&app->waiting[index], &app->waiting[index + 1],
            (app->nwaiting - index) * sizeof(Waiting));
    view_update(app->list);
    if (app->tab_window != NULL)
        view_update(app->tab_bar);
}

static void i_add_waiting(App *app, const CalBuddy *buddy)
{
    Waiting *waiting;
    uint32_t i;

    for (i = 0; i < app->nwaiting; i += 1)
    {
        if (app->waiting[i].account == buddy->account
            && strcmp(app->waiting[i].handle, buddy->handle) == 0)
        {
            app->waiting[i].count += 1;
            return;
        }
    }
    if (app->nwaiting == CAL_WAITING)
        i_remove_waiting(app, 0);
    waiting = &app->waiting[app->nwaiting];
    waiting->account = buddy->account;
    waiting->count = 1;
    bstd_sprintf(waiting->handle, sizeof(waiting->handle), "%s", buddy->handle);
    app->nwaiting += 1;
}

static bool_t i_is_seen(const App *app, const Chat *chat)
{
    if (chat->tabbed == TRUE && app->tab_chat != chat)
        return FALSE;
    if (cal_tray_available() == 0)
        return TRUE;
    return cal_tray_is_active(view_native(chat->rich)) != 0 ? TRUE : FALSE;
}

static uint32_t i_text_mark(const char_t *text)
{
    uint32_t mark = 0;

    for (; text != NULL && *text != '\0'; text += 1)
        mark = mark * 31u + (unsigned char)*text;
    return mark;
}

static void i_update_writing(App *app)
{
    const uint64_t now = (uint64_t)time(NULL);
    const Chat *front = NULL;
    uint32_t front_index = PHIRAP_MAX_BUDDIES;
    uint32_t i;

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Chat *chat = app->chats[i];
        uint32_t index;
        uint32_t mark;
        bool_t seen;
        bool_t writing;
        char_t text[160];

        if (chat == NULL)
            continue;
        index = i_chat_index(app, chat);
        if (index >= PHIRAP_MAX_BUDDIES)
            continue;
        seen = i_is_seen(app, chat);
        mark = i_text_mark(edit_get_text(chat->input));
        if (mark != chat->typed)
        {
            chat->typed = mark;
            chat->typed_at = now;
            app->active_at = now;
        }
        if (seen == TRUE)
        {
            front = chat;
            front_index = index;
        }

        writing = app->writing == TRUE && seen == TRUE && mark != 0
                          && now - chat->typed_at < CAL_WRITING_PAUSE
                      ? TRUE : FALSE;
        if (writing == TRUE && now - chat->writing_at >= CAL_WRITING_REPEAT)
        {
            cal_backend_writing(app->backend, index, TRUE);
            chat->writing_at = now;
        }
        else if (writing == FALSE && chat->writing_at != 0)
        {
            cal_backend_writing(app->backend, index, FALSE);
            chat->writing_at = 0;
        }

        cal_backend_writer(app->backend, index, text, sizeof(text));
        if (strcmp(text, chat->writer_text) != 0)
        {
            bstd_sprintf(chat->writer_text, sizeof(chat->writer_text), "%s", text);
            label_text(chat->writer, text);
        }
    }

    if (front != app->seen_chat)
    {
        app->seen_chat = front;
        if (front != NULL)
            app->active_at = now;
    }
    if (front != NULL && now - app->active_at < CAL_ATTEND_IDLE
        && cal_backend_status(app->backend) == ekCAL_AVAILABLE)
    {
        app->attend_at = now;
        cal_backend_attend(app->backend, front_index);
    }
    else if (now - app->attend_at >= CAL_ATTEND_HOLD)
    {
        cal_backend_attend(app->backend, PHIRAP_MAX_BUDDIES);
    }
}

static void i_update_tray(App *app)
{
    uint32_t i;
    uint32_t j;

    for (i = 0; i < CAL_MAX_CHATS && app->nwaiting > 0; i += 1)
    {
        const Chat *chat = app->chats[i];

        if (chat == NULL || i_is_seen(app, chat) == FALSE)
            continue;
        for (j = 0; j < app->nwaiting; j += 1)
        {
            if (app->waiting[j].account == chat->account
                && strcmp(app->waiting[j].handle, chat->handle) == 0)
            {
                i_remove_waiting(app, j);
                break;
            }
        }
    }
    cal_tray_state(i_links(app) != 0 ? 1 : 0, app->nwaiting);
}

static void i_hide_main(App *app)
{
    uint32_t width = 0;
    uint32_t height = 0;

    app->place = window_get_origin(app->window);
    if (i_changed_size(app->window, app->opened, app->scale, &width, &height) == TRUE)
        cal_settings_set_window_size(ekCAL_WINDOW_MAIN, width, height);
}

static void i_toggle_main(App *app)
{
    if (window_get_visible(app->window) == FALSE)
    {
        window_show(app->window);
        if (app->place.x != 0 || app->place.y != 0)
            window_origin(app->window, app->place);
        cal_tray_raise(view_native(app->list));
    }
    else if (cal_tray_was_active() != 0)
    {
        i_hide_main(app);
        window_hide(app->window);
    }
    else
    {
        cal_tray_raise(view_native(app->list));
    }
}

static void i_OnTray(void *data, int action)
{
    App *app = (App *)data;

    if (action == CAL_TRAY_QUIT)
    {
        osapp_finish();
        return;
    }
    while (action == CAL_TRAY_CLICK && app->nwaiting > 0)
    {
        const uint32_t index = i_waiting_index(app, &app->waiting[0]);

        i_remove_waiting(app, 0);
        if (index < PHIRAP_MAX_BUDDIES)
        {
            i_open_chat(app, index);
            i_update_tray(app);
            return;
        }
    }
    i_toggle_main(app);
}

static void i_OnMainClose(App *app, Event *e)
{
    if (cal_tray_visible() != 0)
        i_hide_main(app);
    else
        osapp_finish();
    unref(e);
}

static void i_OnShowTray(SettingsForm *form, Event *e)
{
    const bool_t tray = button_get_state(form->tray) == ekGUI_ON ? TRUE : FALSE;

    if (tray == TRUE)
        cal_tray_create(view_native(form->app->list), i_OnTray, form->app);
    else
        cal_tray_destroy();
    i_update_tray(form->app);
    if (cal_settings_set_tray(tray) == FALSE)
        label_text(form->result, "Could not save the settings.");
    else
        label_text(form->result, tray == TRUE
                                     ? "Closing the contact list now keeps Phirap running."
                                     : "Closing the contact list now quits Phirap.");
    unref(e);
}

static void i_OnShowApps(SettingsForm *form, Event *e)
{
    form->app->apps = button_get_state(form->apps) == ekGUI_ON ? TRUE : FALSE;
    view_update(form->app->list);
    label_text(form->result, cal_settings_set_apps(form->app->apps) == TRUE
                                 ? "Saved." : "Could not save the settings.");
    unref(e);
}

static void i_OnShowWriting(SettingsForm *form, Event *e)
{
    form->app->writing = button_get_state(form->writing) == ekGUI_ON ? TRUE : FALSE;
    if (cal_settings_set_writing(form->app->writing) == FALSE)
        label_text(form->result, "Could not save the settings.");
    else
        label_text(form->result, form->app->writing == TRUE
                                     ? "Others can now see when you are writing."
                                     : "Others no longer see when you are writing.");
    unref(e);
}

static void i_OnSpelling(SettingsForm *form, Event *e)
{
    uint32_t languages = 0;
    char_t text[160] = "";
    uint32_t i;

    for (i = 0; i < CAL_SPELL_LANGUAGES; i += 1)
    {
        if (button_get_state(form->spelling[i]) != ekGUI_ON)
            continue;
        if (cal_spell_installed(i) != 0)
        {
            languages |= 1u << i;
        }
        else
        {
            button_state(form->spelling[i], ekGUI_OFF);
            bstd_sprintf(text, sizeof(text), "The %s dictionary is missing. Install the package %s.",
                         cal_spell_name(i), cal_spell_package(i));
        }
    }
    cal_spell_choose(languages);
    if (cal_settings_set_spelling(languages) == FALSE)
        label_text(form->result, "The setting could not be saved.");
    else if (text[0] != '\0')
        label_text(form->result, text);
    else
        label_text(form->result, languages != 0 ? "Spell checking changed."
                                                : "Spell checking is off.");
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

static Layout *i_otr_keys(App *app)
{
    const uint32_t count = cal_backend_account_count(app->backend);
    char_t key[CAL_OTR_KEY_SIZE];
    Layout *layout;
    uint32_t rows = 0;
    uint32_t i;

    for (i = 0; i < count; i += 1)
    {
        if (cal_backend_otr_key(app->backend, i, key) == TRUE)
            rows += 2;
    }
    if (rows == 0)
        return NULL;
    layout = layout_create(1, rows);
    rows = 0;
    for (i = 0; i < count; i += 1)
    {
        Label *label;
        Edit *edit;
        char_t name[96];
        char_t text[160];

        if (cal_backend_otr_key(app->backend, i, key) == FALSE)
            continue;
        label = i_new_label();
        edit = i_new_edit();
        i_account_label(app, i, FALSE, name, sizeof(name));
        bstd_sprintf(text, sizeof(text), "Encryption key (OTR fingerprint) of %s:", name);
        label_text(label, text);
        edit_text(edit, key[0] != '\0' ? key : "Will be made when this account connects");
        edit_editable(edit, FALSE);
        layout_label(layout, label, 0, rows);
        layout_edit(layout, edit, 0, rows + 1);
        layout_vmargin(layout, rows, 4);
        if (rows > 0)
            layout_vmargin(layout, rows - 1, 8);
        rows += 2;
    }
    layout_hexpand(layout, 0);
    return layout;
}

static void i_OnSettings(App *app, Event *e)
{
    Window *window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE | ekWINDOW_ESC);
    Layout *layout = layout_create(1, 4);
    const bool_t themes = cal_theme_available();
    const bool_t spelling = cal_spell_available() != 0 ? TRUE : FALSE;
    const uint32_t spelling_row = themes == TRUE ? 5 : 4;
    Layout *size_row = layout_create(2, spelling_row + (spelling == TRUE ? 1 : 0));
    Layout *buttons = layout_create(2, 1);
    Button *restart = i_new_button();
    Label *size_label = i_new_label();
    Label *style_label = i_new_label();
    Label *chats_label = i_new_label();
    PopUp *style = popup_create();
    PopUp *chats = popup_create();
    Label *column_label = i_new_label();
    Layout *checks;
    Layout *keys = i_otr_keys(app);
    const uint32_t check_rows = cal_tray_available() != 0 ? 4 : 3;
    PopUp *column = popup_create();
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
    form.style = style;
    form.chats = chats;
    form.column = column;
    form.theme = NULL;
    form.restart = NULL;
    form.restart_now = FALSE;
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
    label_text(style_label, "Message style:");
    popup_add_elem(style, "Rich", NULL);
    popup_add_elem(style, "Plain text", NULL);
    popup_selected(style, app->rich == TRUE ? 0 : 1);
    popup_OnSelect(style, listener(&form, i_OnMessageStyle, SettingsForm));
    label_text(chats_label, "New conversations:");
    popup_add_elem(chats, "In tabs", NULL);
    popup_add_elem(chats, "In separate windows", NULL);
    popup_selected(chats, cal_settings_tabs() == TRUE ? 0 : 1);
    popup_OnSelect(chats, listener(&form, i_OnConversations, SettingsForm));
    label_text(column_label, "Contact list column:");
    popup_add_elem(column, "None", NULL);
    popup_add_elem(column, "Last chat", NULL);
    popup_add_elem(column, "Last seen", NULL);
    popup_add_elem(column, "Last message", NULL);
    popup_add_elem(column, "Account", NULL);
    popup_selected(column, app->column);
    popup_OnSelect(column, listener(&form, i_OnColumn, SettingsForm));
    label_text(result, "");
    button_text(close, "Close");
    button_OnClick(close, listener(&form, i_OnSettingsClose, SettingsForm));

    layout_label(size_row, size_label, 0, 0);
    layout_popup(size_row, text_size, 1, 0);
    layout_label(size_row, style_label, 0, 1);
    layout_popup(size_row, style, 1, 1);
    layout_label(size_row, chats_label, 0, 2);
    layout_popup(size_row, chats, 1, 2);
    layout_label(size_row, column_label, 0, 3);
    layout_popup(size_row, column, 1, 3);
    layout_vmargin(size_row, 2, 8);
    layout_vmargin(size_row, 0, 8);
    layout_vmargin(size_row, 1, 8);
    if (themes == TRUE)
    {
        Label *theme_label = i_new_label();

        form.theme = popup_create();
        label_text(theme_label, "Theme:");
        popup_add_elem(form.theme, "Automatic (like the computer)", NULL);
        popup_add_elem(form.theme, "Light", NULL);
        popup_add_elem(form.theme, "Dark", NULL);
        popup_selected(form.theme, cal_settings_theme());
        popup_OnSelect(form.theme, listener(&form, i_OnTheme, SettingsForm));
        layout_label(size_row, theme_label, 0, 4);
        layout_popup(size_row, form.theme, 1, 4);
        layout_vmargin(size_row, 3, 8);
    }
    if (spelling == TRUE)
    {
        Label *spelling_label = i_new_label();
        Layout *languages = layout_create(CAL_SPELL_LANGUAGES, 1);
        const uint32_t chosen = cal_settings_spelling();
        uint32_t i;

        label_text(spelling_label, "Check spelling:");
        for (i = 0; i < CAL_SPELL_LANGUAGES; i += 1)
        {
            form.spelling[i] = i_new_check();
            button_text(form.spelling[i], cal_spell_name(i));
            button_state(form.spelling[i], (chosen & (1u << i)) != 0 && cal_spell_installed(i) != 0
                                               ? ekGUI_ON : ekGUI_OFF);
            button_OnClick(form.spelling[i], listener(&form, i_OnSpelling, SettingsForm));
            layout_button(languages, form.spelling[i], i, 0);
            if (i > 0)
                layout_hmargin(languages, i - 1, 12);
        }
        layout_label(size_row, spelling_label, 0, spelling_row);
        layout_layout(size_row, languages, 1, spelling_row);
        layout_halign(size_row, 1, spelling_row, ekLEFT);
        layout_vmargin(size_row, spelling_row - 1, 8);
    }
    button_text(restart, "Restart Now");
    button_OnClick(restart, listener(&form, i_OnRestart, SettingsForm));
    layout_hmargin(size_row, 0, 8);
    layout_hexpand(size_row, 1);
    layout_layout(layout, size_row, 0, 0);
    checks = layout_create(1, check_rows + (keys != NULL ? 1 : 0));
    form.apps = i_new_check();
    button_text(form.apps, "Show the app of each contact (WhatsApp, Telegram, XMPP)");
    button_state(form.apps, app->apps == TRUE ? ekGUI_ON : ekGUI_OFF);
    button_OnClick(form.apps, listener(&form, i_OnShowApps, SettingsForm));
    form.writing = i_new_check();
    button_text(form.writing, "Show others when I am writing");
    button_state(form.writing, app->writing == TRUE ? ekGUI_ON : ekGUI_OFF);
    button_OnClick(form.writing, listener(&form, i_OnShowWriting, SettingsForm));
    layout_button(checks, form.apps, 0, 0);
    layout_button(checks, form.writing, 0, 1);
    layout_button(checks, show_log, 0, 2);
    layout_vmargin(checks, 0, 8);
    layout_vmargin(checks, 1, 8);
    if (cal_tray_available() != 0)
    {
        form.tray = i_new_check();
        button_text(form.tray, "Show an icon near the clock and keep running when closed");
        button_state(form.tray, cal_settings_tray() == TRUE ? ekGUI_ON : ekGUI_OFF);
        button_OnClick(form.tray, listener(&form, i_OnShowTray, SettingsForm));
        layout_button(checks, form.tray, 0, 3);
        layout_vmargin(checks, 2, 8);
    }
    if (keys != NULL)
    {
        layout_layout(checks, keys, 0, check_rows);
        layout_vmargin(checks, check_rows - 1, 12);
    }
    layout_layout(layout, checks, 0, 1);
    layout_label(layout, result, 0, 2);
    layout_button(buttons, restart, 0, 0);
    form.restart = layout_cell(buttons, 0, 0);
    cell_enabled(form.restart, FALSE);
    cell_visible(form.restart, themes);
    layout_button(buttons, close, 1, 0);
    layout_hmargin(buttons, 0, 8);
    layout_layout(layout, buttons, 0, 3);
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
    if (form.restart_now == TRUE)
    {
        app->restart = TRUE;
        osapp_finish();
    }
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

static bool_t i_chat_open(const App *app, const Chat *chat)
{
    uint32_t i;

    for (i = 0; chat != NULL && i < CAL_MAX_CHATS; i += 1)
    {
        if (app->chats[i] == chat)
            return TRUE;
    }
    return FALSE;
}

static void i_file_title(char_t *name)
{
    for (; *name != '\0'; name += 1)
    {
        if ((unsigned char)*name < ' ' || strchr("/\\:*?\"<>|", *name) != NULL)
            *name = '-';
    }
}

static void i_OnBarSave(Chat *chat, Event *e)
{
    static const char_t *types[] = {"txt"};
    App *app = chat->app;
    const uint32_t index = i_chat_index(app, chat);
    const uint32_t count = cal_backend_message_count(app->backend, index);
    const CalMessage *last = count > 0 ? cal_backend_message(app->backend, index, count - 1) : NULL;
    const CalBuddy *buddy = cal_backend_buddy(app->backend, index);
    const time_t now = time(NULL);
    const struct tm *local = localtime(&now);
    const char_t *path;
    char_t name[160];
    char_t title[256];
    char_t day[32];
    char_t *text;
    char_t *all = NULL;
    Place from;
    Place to;

    unref(e);
    if (last == NULL || buddy == NULL)
    {
        i_set_status(app, "This conversation is empty.");
        return;
    }
    memset(&from, 0, sizeof(from));
    memset(&to, 0, sizeof(to));
    to.message = count - 1;
    to.offset = (uint32_t)strlen(last->text);
    text = i_text_between(chat, &from, &to, TRUE, TRUE);
    i_chat_title(app, chat, title, sizeof(title));
    day[0] = '\0';
    if (local != NULL)
        strftime(day, sizeof(day), "%Y-%m-%d %H:%M", local);
    if (text != NULL)
        all = cal_text_format("%s\nSaved with Phirap, %s\n\n%s\n", title, day, text);
    cal_text_free(&text);
    bstd_sprintf(name, sizeof(name), "%s.txt", buddy->name[0] != '\0' ? buddy->name : buddy->handle);
    i_file_title(name);
    path = all != NULL ? comwin_save_file(chat->window, "Save conversation", types, 1, NULL, name) : NULL;
    if (path != NULL)
        i_set_status(app, hfile_from_data(path, (const byte_t *)all, (uint32_t)strlen(all), NULL) == TRUE
                              ? "Conversation saved." : "The conversation could not be saved.");
    cal_text_free(&all);
}

static void i_OnBarClear(Chat *chat, Event *e)
{
    App *app = chat->app;
    uint32_t count = cal_backend_message_count(app->backend, chat->index);

    unref(e);
    if (count == 0)
    {
        i_set_status(app, "This conversation is empty.");
        return;
    }
    if (i_ask_delete(chat, "Delete the whole conversation from Phirap?\n\n"
                           "This cannot be undone. The other person and your phone keep their copy. "
                           "The contact stays in the list.") == FALSE
        || i_chat_open(app, chat) == FALSE)
        return;
    count = cal_backend_message_count(app->backend, i_chat_index(app, chat));
    chat->marked = FALSE;
    i_set_status(app, cal_backend_delete_messages(app->backend, i_chat_index(app, chat), 0, count) == TRUE
                          ? "Conversation deleted." : "The change could not be saved.");
    i_refresh_chat(chat);
    view_update(app->list);
}

static void i_OnBarClose(Chat *chat, Event *e)
{
    i_close_tab_later(chat->app, chat);
    unref(e);
}

static void i_OnBarCopy(Chat *chat, Event *e)
{
    Place from;
    Place to;

    if (chat->app->rich == FALSE)
        textview_copy(chat->text);
    else if (i_marked(chat, &from, &to) == TRUE)
        i_copy_marked(chat);
    else
        i_set_status(chat->app, "Mark some text with the mouse first.");
    unref(e);
}

static void i_OnBarPaste(Chat *chat, Event *e)
{
    edit_paste(chat->input);
    unref(e);
}

static void i_OnBarMarkAll(Chat *chat, Event *e)
{
    if (chat->app->rich == TRUE)
        i_mark_all(chat);
    else
        textview_select(chat->text, 0, -1);
    unref(e);
}

static void i_OnBarBubbles(App *app, Event *e)
{
    app->rich = app->rich == TRUE ? FALSE : TRUE;
    i_write_chats(app);
    if (cal_settings_set_rich(app->rich) == FALSE)
        i_set_status(app, "Could not save the settings.");
    unref(e);
}

static void i_OnBarSettings(App *app, Event *e)
{
    gui_OnIdle(listener(app, i_OnSettings, App));
    unref(e);
}

static void i_restart_otr(Chat *chat, const bool_t encrypted)
{
    if (cal_backend_otr_restart(chat->app->backend, i_chat_index(chat->app, chat), encrypted) == FALSE)
        i_set_status(chat->app, "This account is not connected.");
    else if (encrypted == TRUE)
        i_set_status(chat->app, "Asking the contact to encrypt...");
}

static void i_OnBarEncrypt(Chat *chat, Event *e)
{
    i_restart_otr(chat, TRUE);
    unref(e);
}

static void i_OnBarUnencrypted(Chat *chat, Event *e)
{
    i_restart_otr(chat, FALSE);
    unref(e);
}

static MenuItem *i_bar_item(Menu *menu, const char_t *text, Listener *function)
{
    MenuItem *item = menuitem_create();

    menuitem_text(item, text);
    menuitem_OnClick(item, function);
    menu_add_item(menu, item);
    return item;
}

static void i_bar_fill(Chat *chat, const uint32_t menu)
{
    App *app = chat->app;
    MenuItem *item;
    Place from;
    Place to;

    if (menu == 0)
    {
        if (cal_backend_otr_state(app->backend, i_chat_index(app, chat)) == ekCAL_OTR_ENDED)
        {
            i_bar_item(chat->menu, "Encrypt Again", listener(chat, i_OnBarEncrypt, Chat));
            i_bar_item(chat->menu, "Continue Without Encryption",
                       listener(chat, i_OnBarUnencrypted, Chat));
            menu_add_item(chat->menu, menuitem_separator());
        }
        if (cal_backend_can_send_photo(app->backend, i_chat_index(app, chat)) == TRUE)
            i_bar_item(chat->menu, "Send File...", listener(chat, i_OnChatPhoto, Chat));
        i_bar_item(chat->menu, "Insert Emotion...", listener(chat, i_OnChatEmotion, Chat));
        menu_add_item(chat->menu, menuitem_separator());
        i_bar_item(chat->menu, "Save Conversation As...", listener(chat, i_OnBarSave, Chat));
        i_bar_item(chat->menu, "Delete Conversation...", listener(chat, i_OnBarClear, Chat));
        menu_add_item(chat->menu, menuitem_separator());
        i_bar_item(chat->menu, "Close", listener(chat, i_OnBarClose, Chat));
    }
    else if (menu == 1)
    {
        i_bar_item(chat->menu, "Copy", listener(chat, i_OnBarCopy, Chat));
        i_bar_item(chat->menu, "Paste", listener(chat, i_OnBarPaste, Chat));
        menu_add_item(chat->menu, menuitem_separator());
        i_bar_item(chat->menu, "Mark Whole Chat", listener(chat, i_OnBarMarkAll, Chat));
        if (app->rich == TRUE)
        {
            item = i_bar_item(chat->menu, "Delete Marked Messages...",
                              listener(chat, i_OnDeleteMarked, Chat));
            menuitem_enabled(item, i_marked_messages(chat, &from, &to));
        }
    }
    else
    {
        item = i_bar_item(chat->menu, "Show Messages in Bubbles", listener(app, i_OnBarBubbles, App));
        menuitem_state(item, app->rich == TRUE ? ekGUI_ON : ekGUI_OFF);
        item = i_bar_item(chat->menu, "Show Log", listener(app, i_OnShowLogItem, App));
        menuitem_state(item, app->show_log == TRUE ? ekGUI_ON : ekGUI_OFF);
        menu_add_item(chat->menu, menuitem_separator());
        i_bar_item(chat->menu, "Settings...", listener(app, i_OnBarSettings, App));
    }
}

static real32_t i_bar_place(const App *app, const uint32_t menu, real32_t *width)
{
    static const real32_t padding = 10;
    real32_t x = 2;
    uint32_t i;

    for (i = 0;; i += 1)
    {
        const char_t *name = i_BAR_MENUS[i];

        *width = i_measure(app->list_font, name, (uint32_t)strlen(name)) + 2 * padding * i_scale;
        if (i == menu)
            return x;
        x += *width;
    }
}

static uint32_t i_bar_at(const App *app, const real32_t x)
{
    uint32_t i;

    for (i = 0; i < CAL_BAR_MENUS; i += 1)
    {
        real32_t width;
        const real32_t left = i_bar_place(app, i, &width);

        if (x >= left && x < left + width)
            return i;
    }
    return CAL_NO_ROW;
}

static void i_OnBarDraw(ChatBar *bar, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    uint32_t i;

    draw_font(p->ctx, bar->app->list_font);
    draw_text_align(p->ctx, ekCENTER, ekCENTER);
    draw_text_color(p->ctx, gui_label_color());
    for (i = 0; i < CAL_BAR_MENUS; i += 1)
    {
        real32_t width;
        const real32_t x = i_bar_place(bar->app, i, &width);

        if (i == bar->hover)
        {
            draw_fill_color(p->ctx, color_rgba(70, 130, 220, 90));
            draw_rndrect(p->ctx, ekFILL, x, 2, width, p->height - 4, 4 * i_scale);
        }
        draw_text(p->ctx, i_BAR_MENUS[i], x + width / 2, p->height / 2);
    }
}

static void i_bar_hover(ChatBar *bar, const uint32_t menu)
{
    if (bar->hover == menu)
        return;
    bar->hover = menu;
    view_update(bar->view);
}

static void i_OnBarMove(ChatBar *bar, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);

    i_bar_hover(bar, i_bar_at(bar->app, p->x));
}

static void i_OnBarExit(ChatBar *bar, Event *e)
{
    i_bar_hover(bar, CAL_NO_ROW);
    unref(e);
}

static void i_OnBarClick(ChatBar *bar, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    const uint32_t menu = i_bar_at(bar->app, p->x);
    Chat *chat = bar->chat != NULL ? bar->chat : bar->app->tab_chat;
    real32_t width;
    R2Df frame;

    if (menu == CAL_NO_ROW || chat == NULL || i_chat_index(bar->app, chat) >= PHIRAP_MAX_BUDDIES)
        return;
    window_focus(chat->window, guicontrol(chat->input));
    if (chat->menu != NULL)
        menu_destroy(&chat->menu);
    chat->menu = menu_create();
    i_bar_fill(chat, menu);
    frame = window_control_frame(chat->window, guicontrol(bar->view));
    menu_launch(chat->menu, chat->window, v2df(frame.pos.x + i_bar_place(bar->app, menu, &width),
                                               frame.pos.y + frame.size.height));
}

static Layout *i_layout_with_bar(ChatBar *bar, App *app, Chat *chat, Layout *content)
{
    Layout *layout = layout_create(1, 2);

    bar->app = app;
    bar->chat = chat;
    bar->hover = CAL_NO_ROW;
    bar->view = view_create();
    view_size(bar->view, s2df(CAL_CHAT_WIDTH * i_scale, CAL_BAR_HEIGHT * i_scale));
    view_OnDraw(bar->view, listener(bar, i_OnBarDraw, ChatBar));
    view_OnMove(bar->view, listener(bar, i_OnBarMove, ChatBar));
    view_OnExit(bar->view, listener(bar, i_OnBarExit, ChatBar));
    view_OnClick(bar->view, listener(bar, i_OnBarClick, ChatBar));
    layout_view(layout, bar->view, 0, 0);
    layout_layout(layout, content, 0, 1);
    layout_tabstop(layout, 0, 0, FALSE);
    layout_hexpand(layout, 0);
    layout_vexpand(layout, 1);
    return layout;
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
    uint32_t width = 0;
    uint32_t height = 0;

    i_set_text_size(cal_settings_text_size());
    add = i_new_button();
    app->backend = cal_backend_create();
    app->show_offline = TRUE;
    app->show_log = cal_settings_show_log();
    app->rich = cal_settings_rich();
    app->column = cal_settings_column();
    app->apps = cal_settings_apps();
    app->writing = cal_settings_writing();
    cal_spell_choose(cal_settings_spelling());
    i_log(app, "Phirap started.");
    i_log(app, cal_backend_xmpp_available() == TRUE
              ? "XMPP support: available." : "XMPP support: not in this build.");
    i_log(app, cal_backend_telegram_available() == TRUE
              ? "Telegram support: available." : "Telegram support: not in this build.");
    i_log(app, cal_backend_whatsapp_available() == TRUE
              ? "WhatsApp support: available." : "WhatsApp support: not in this build.");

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
    window_OnClose(app->window, listener(app, i_OnMainClose, App));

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
    app->scale = i_scale;
    if (cal_settings_window_size(ekCAL_WINDOW_MAIN, &width, &height) == TRUE)
        i_saved_size(app->window, width, height);
    else
        i_window_size(app->window, 340, 560 + i_log_height(app));
    app->opened = window_get_client_size(app->window);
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
    if (cal_settings_tray() == TRUE)
        cal_tray_create(view_native(app->list), i_OnTray, app);

    return app;
}

void phirap_destroy(App **app)
{
    bool_t restart;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t i;

    cassert_no_null(app);
    cassert_no_null(*app);

    i_close_tabs(*app);
    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        if ((*app)->chats[i] != NULL)
            i_free_chat(*app, &(*app)->chats[i]);
    }

    if ((*app)->rows != NULL)
        free((*app)->rows);

    cal_tray_destroy();
    if (window_get_visible((*app)->window) == TRUE
        && i_changed_size((*app)->window, (*app)->opened, (*app)->scale, &width, &height) == TRUE)
        cal_settings_set_window_size(ekCAL_WINDOW_MAIN, width, height);
    window_destroy(&(*app)->window);
    for (i = 0; i < PHIRAP_MAX_BUDDIES; i += 1)
    {
        if ((*app)->photos[i].image != NULL)
            image_destroy(&(*app)->photos[i].image);
    }
    for (i = 0; i < CAL_PICTURES; i += 1)
        i_free_picture(&(*app)->pictures[i]);
    if (i_ui_font != NULL)
        font_destroy(&i_ui_font);
    font_destroy(&(*app)->list_font);
    font_destroy(&(*app)->list_small);
    image_destroy(&(*app)->bird_list);
    image_destroy(&(*app)->bird_tab);
    for (i = 0; i < 4; i += 1)
        font_destroy(&(*app)->rich_fonts[i]);
    cal_backend_store((*app)->backend);
    cal_backend_destroy(&(*app)->backend);
    restart = (*app)->restart;
    heap_delete(app, App);
    if (restart == TRUE)
        cal_theme_restart();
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
    if (app->link_form != NULL)
        i_link_poll(app->link_form);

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
            if (buddy != NULL && event.type == ekCAL_EVENT_MESSAGE
                && strcmp(event.text, PHIRAP_MESSAGE_EVENT) == 0)
                i_add_waiting(app, buddy);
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
        if (app->tab_window != NULL)
            view_update(app->tab_bar);
        cal_backend_store(app->backend);
    }

    for (i = 0; i < CAL_MAX_CHATS; i += 1)
    {
        Chat *chat = app->chats[i];

        if (chat != NULL && chat->resize == TRUE && app->rich == TRUE
            && i_chat_index(app, chat) < PHIRAP_MAX_BUDDIES)
            i_layout_rich(chat, chat->shown_width);
    }

    i_update_tray(app);
    i_update_writing(app);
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
