#include "spell.h"

#include <stddef.h>

static const char *i_NAMES[CAL_SPELL_LANGUAGES] = {"English", "German", "Spanish"};
static const char *i_PACKAGES[CAL_SPELL_LANGUAGES] = {"hunspell-en-us", "hunspell-de-de",
                                                      "hunspell-es"};

const char *cal_spell_name(unsigned int language)
{
    return language < CAL_SPELL_LANGUAGES ? i_NAMES[language] : "";
}

const char *cal_spell_package(unsigned int language)
{
    return language < CAL_SPELL_LANGUAGES ? i_PACKAGES[language] : "";
}

#if defined(PHIRAP_HAVE_SPELL)

#include <enchant.h>
#include <gtk/gtk.h>
#include <string.h>

#define CAL_SPELL_VARIANTS 2
#define CAL_SPELL_SUGGESTIONS 6
#define CAL_SPELL_FAST 300
#define CAL_SPELL_PAUSE 1500
#define CAL_SPELL_KEY "phirap-spell"

typedef struct _speller_t
{
    GtkTextView *view;
    GtkTextBuffer *buffer;
    GtkTextTag *tag;
    guint timer;
} Speller;

typedef struct _choice_t
{
    Speller *speller;
    gchar *word;
    gchar *text;
    gint start;
    gint end;
} Choice;

static const char *i_TAGS[CAL_SPELL_LANGUAGES][CAL_SPELL_VARIANTS] = {{"en_US", "en_GB"},
                                                                    {"de_DE", NULL},
                                                                    {"es_ES", NULL}};
static EnchantBroker *i_BROKER = NULL;
static EnchantDict *i_DICTS[CAL_SPELL_LANGUAGES][CAL_SPELL_VARIANTS];
static unsigned int i_CHOSEN = 0;
static GSList *i_SPELLERS = NULL;

static EnchantBroker *i_broker(void)
{
    if (i_BROKER == NULL)
        i_BROKER = enchant_broker_init();
    return i_BROKER;
}

static EnchantDict *i_dict(const unsigned int language, const unsigned int variant)
{
    const char *tag = i_TAGS[language][variant];

    if ((i_CHOSEN & (1u << language)) == 0 || tag == NULL || i_broker() == NULL)
        return NULL;
    if (i_DICTS[language][variant] == NULL && enchant_broker_dict_exists(i_BROKER, tag) == 1)
        i_DICTS[language][variant] = enchant_broker_request_dict(i_BROKER, tag);
    return i_DICTS[language][variant];
}

static gchar *i_plain_word(const gchar *word)
{
    gchar **parts = g_strsplit(word, "\342\200\231", -1);
    gchar *plain = g_strjoinv("'", parts);

    g_strfreev(parts);
    return plain;
}

static gboolean i_is_wrong(const gchar *word)
{
    gchar *plain = i_plain_word(word);
    gboolean checked = FALSE;
    gboolean known = FALSE;
    unsigned int i;
    unsigned int j;

    for (i = 0; i < CAL_SPELL_LANGUAGES && known == FALSE; i += 1)
    {
        for (j = 0; j < CAL_SPELL_VARIANTS && known == FALSE; j += 1)
        {
            EnchantDict *dict = i_dict(i, j);
            int result;

            if (dict == NULL)
                continue;
            result = enchant_dict_check(dict, plain, (ssize_t)strlen(plain));
            if (result == 0)
                known = TRUE;
            else if (result > 0)
                checked = TRUE;
        }
    }
    g_free(plain);
    return checked == TRUE && known == FALSE ? TRUE : FALSE;
}

static gboolean i_is_apostrophe(const gunichar c)
{
    return c == '\'' || c == 0x2019 ? TRUE : FALSE;
}

static gboolean i_is_letter(const gunichar c)
{
    return g_unichar_isalpha(c) || g_unichar_ismark(c) ? TRUE : FALSE;
}

static gboolean i_is_plain_text(const gunichar *text, const glong start, const glong end)
{
    glong i;

    for (i = start; i < end; i += 1)
    {
        const gunichar c = text[i];

        if (c == '@' || c == '/' || c == '\\' || c == '_' || c == '#' || g_unichar_isdigit(c))
            return FALSE;
        if (c == '.' && i > start && i + 1 < end && i_is_letter(text[i - 1])
            && i_is_letter(text[i + 1]))
            return FALSE;
    }
    return TRUE;
}

static gboolean i_should_check(const gunichar *text, const glong start, const glong end)
{
    gboolean lower = FALSE;
    glong i;

    if (end - start < 2)
        return FALSE;
    for (i = start; i < end; i += 1)
    {
        const GUnicodeScript script = g_unichar_get_script(text[i]);

        if (i_is_apostrophe(text[i]) == FALSE && script != G_UNICODE_SCRIPT_LATIN
            && script != G_UNICODE_SCRIPT_INHERITED)
            return FALSE;
        if (g_unichar_islower(text[i]))
            lower = TRUE;
    }
    return lower;
}

static void i_mark(Speller *speller, const glong start, const glong end)
{
    GtkTextIter from;
    GtkTextIter to;

    gtk_text_buffer_get_iter_at_offset(speller->buffer, &from, (gint)start);
    gtk_text_buffer_get_iter_at_offset(speller->buffer, &to, (gint)end);
    gtk_text_buffer_apply_tag(speller->buffer, speller->tag, &from, &to);
}

static void i_check_words(Speller *speller, const gunichar *text, const glong start,
                          const glong end, const gint cursor)
{
    glong i = start;

    while (i < end)
    {
        glong first;

        while (i < end && i_is_letter(text[i]) == FALSE)
            i += 1;
        first = i;
        while (i < end
               && (i_is_letter(text[i])
                   || (i_is_apostrophe(text[i]) && i + 1 < end && i_is_letter(text[i + 1]))))
            i += 1;
        if (i > first && (cursor < first || cursor > i) && i_should_check(text, first, i))
        {
            gchar *word = g_ucs4_to_utf8(text + first, i - first, NULL, NULL, NULL);

            if (word != NULL && i_is_wrong(word))
                i_mark(speller, first, i);
            g_free(word);
        }
    }
}

static void i_check(Speller *speller, const gboolean skip_current)
{
    GtkTextIter start;
    GtkTextIter end;
    GtkTextIter position;
    gint cursor = -1;
    gchar *content;
    gunichar *text;
    glong count = 0;
    glong i = 0;

    gtk_text_buffer_get_bounds(speller->buffer, &start, &end);
    gtk_text_buffer_remove_tag(speller->buffer, speller->tag, &start, &end);
    if (i_CHOSEN == 0)
        return;
    if (skip_current)
    {
        gtk_text_buffer_get_iter_at_mark(speller->buffer, &position,
                                         gtk_text_buffer_get_insert(speller->buffer));
        cursor = gtk_text_iter_get_offset(&position);
    }
    content = gtk_text_buffer_get_slice(speller->buffer, &start, &end, TRUE);
    text = g_utf8_to_ucs4_fast(content, -1, &count);
    while (i < count)
    {
        glong first;

        while (i < count && g_unichar_isspace(text[i]))
            i += 1;
        first = i;
        while (i < count && !g_unichar_isspace(text[i]))
            i += 1;
        if (i > first && i_is_plain_text(text, first, i))
            i_check_words(speller, text, first, i, cursor);
    }
    g_free(text);
    g_free(content);
}

static gboolean i_OnPause(gpointer data)
{
    Speller *speller = (Speller *)data;

    speller->timer = 0;
    i_check(speller, FALSE);
    return G_SOURCE_REMOVE;
}

static gboolean i_OnTyped(gpointer data)
{
    Speller *speller = (Speller *)data;

    i_check(speller, TRUE);
    speller->timer = g_timeout_add(CAL_SPELL_PAUSE, i_OnPause, speller);
    return G_SOURCE_REMOVE;
}

static void i_OnChanged(GtkTextBuffer *buffer, gpointer data)
{
    Speller *speller = (Speller *)data;

    (void)buffer;
    if (speller->timer != 0)
        g_source_remove(speller->timer);
    speller->timer = g_timeout_add(CAL_SPELL_FAST, i_OnTyped, speller);
}

static void i_free_choice(gpointer data, GClosure *closure)
{
    Choice *choice = (Choice *)data;

    (void)closure;
    g_object_unref(choice->speller->view);
    g_free(choice->word);
    g_free(choice->text);
    g_free(choice);
}

static void i_OnReplace(GtkMenuItem *item, gpointer data)
{
    Choice *choice = (Choice *)data;
    GtkTextBuffer *buffer = choice->speller->buffer;
    GtkTextIter start;
    GtkTextIter end;
    gchar *current;

    (void)item;
    gtk_text_buffer_get_iter_at_offset(buffer, &start, choice->start);
    gtk_text_buffer_get_iter_at_offset(buffer, &end, choice->end);
    current = gtk_text_buffer_get_text(buffer, &start, &end, TRUE);
    if (strcmp(current, choice->word) == 0)
    {
        gtk_text_buffer_begin_user_action(buffer);
        gtk_text_buffer_delete(buffer, &start, &end);
        gtk_text_buffer_insert(buffer, &start, choice->text, -1);
        gtk_text_buffer_place_cursor(buffer, &start);
        gtk_text_buffer_end_user_action(buffer);
    }
    g_free(current);
}

static void i_OnLearn(GtkMenuItem *item, gpointer data)
{
    Choice *choice = (Choice *)data;
    gchar *plain = i_plain_word(choice->word);
    gboolean added = FALSE;
    unsigned int i;
    unsigned int j;

    (void)item;
    for (i = 0; i < CAL_SPELL_LANGUAGES && added == FALSE; i += 1)
    {
        for (j = 0; j < CAL_SPELL_VARIANTS && added == FALSE; j += 1)
        {
            EnchantDict *dict = i_dict(i, j);

            if (dict != NULL)
            {
                enchant_dict_add(dict, plain, (ssize_t)strlen(plain));
                added = TRUE;
            }
        }
    }
    g_free(plain);
    i_check(choice->speller, FALSE);
}

static void i_add_item(GtkMenuShell *menu, const gint position, const gchar *label,
                       Speller *speller, const gchar *word, const gchar *text, const gint start,
                       const gint end)
{
    GtkWidget *item = gtk_menu_item_new_with_label(label);
    Choice *choice = g_new0(Choice, 1);

    choice->speller = speller;
    choice->word = g_strdup(word);
    choice->text = g_strdup(text);
    choice->start = start;
    choice->end = end;
    g_object_ref(speller->view);
    g_signal_connect_data(item, "activate",
                          text != NULL ? G_CALLBACK(i_OnReplace) : G_CALLBACK(i_OnLearn), choice,
                          i_free_choice, (GConnectFlags)0);
    gtk_menu_shell_insert(menu, item, position);
    gtk_widget_show(item);
}

static gboolean i_has_text(const GPtrArray *words, const gchar *text)
{
    guint i;

    for (i = 0; i < words->len; i += 1)
    {
        if (strcmp((const gchar *)g_ptr_array_index(words, i), text) == 0)
            return TRUE;
    }
    return FALSE;
}

static GPtrArray *i_suggestions(const gchar *word)
{
    GPtrArray *words = g_ptr_array_new_with_free_func(g_free);
    gchar *plain = i_plain_word(word);
    char **lists[CAL_SPELL_LANGUAGES * CAL_SPELL_VARIANTS];
    size_t counts[CAL_SPELL_LANGUAGES * CAL_SPELL_VARIANTS];
    size_t longest = 0;
    size_t k;
    unsigned int i;

    for (i = 0; i < CAL_SPELL_LANGUAGES * CAL_SPELL_VARIANTS; i += 1)
    {
        EnchantDict *dict = i_dict(i / CAL_SPELL_VARIANTS, i % CAL_SPELL_VARIANTS);

        counts[i] = 0;
        lists[i] = dict != NULL
                       ? enchant_dict_suggest(dict, plain, (ssize_t)strlen(plain), &counts[i])
                       : NULL;
        if (lists[i] == NULL)
            counts[i] = 0;
        if (counts[i] > longest)
            longest = counts[i];
    }
    for (k = 0; k < longest && words->len < CAL_SPELL_SUGGESTIONS; k += 1)
    {
        for (i = 0; i < CAL_SPELL_LANGUAGES * CAL_SPELL_VARIANTS; i += 1)
        {
            if (k < counts[i] && words->len < CAL_SPELL_SUGGESTIONS
                && i_has_text(words, lists[i][k]) == FALSE)
                g_ptr_array_add(words, g_strdup(lists[i][k]));
        }
    }
    for (i = 0; i < CAL_SPELL_LANGUAGES * CAL_SPELL_VARIANTS; i += 1)
    {
        if (lists[i] != NULL)
            enchant_dict_free_string_list(i_dict(i / CAL_SPELL_VARIANTS, i % CAL_SPELL_VARIANTS),
                                          lists[i]);
    }
    g_free(plain);
    return words;
}

static void i_menu_position(GtkTextView *view, GtkTextBuffer *buffer, GtkTextIter *iter)
{
    GdkEvent *event = gtk_get_current_event();

    gtk_text_buffer_get_iter_at_mark(buffer, iter, gtk_text_buffer_get_insert(buffer));
    if (event == NULL)
        return;
    if (event->type == GDK_BUTTON_PRESS
        && event->button.window == gtk_text_view_get_window(view, GTK_TEXT_WINDOW_TEXT))
    {
        gint x = 0;
        gint y = 0;

        gtk_text_view_window_to_buffer_coords(view, GTK_TEXT_WINDOW_TEXT, (gint)event->button.x,
                                              (gint)event->button.y, &x, &y);
        gtk_text_view_get_iter_at_location(view, iter, x, y);
    }
    gdk_event_free(event);
}

static void i_OnMenu(GtkTextView *view, GtkWidget *popup, gpointer data)
{
    Speller *speller = (Speller *)data;
    GtkMenuShell *menu;
    GtkWidget *line;
    GPtrArray *words;
    GtkTextIter start;
    GtkTextIter end;
    gchar *word;
    gint from;
    gint to;
    guint i;

    if (!GTK_IS_MENU(popup))
        return;
    i_menu_position(view, speller->buffer, &start);
    if (!gtk_text_iter_has_tag(&start, speller->tag))
        return;
    end = start;
    if (!gtk_text_iter_starts_tag(&start, speller->tag))
        gtk_text_iter_backward_to_tag_toggle(&start, speller->tag);
    gtk_text_iter_forward_to_tag_toggle(&end, speller->tag);
    from = gtk_text_iter_get_offset(&start);
    to = gtk_text_iter_get_offset(&end);
    word = gtk_text_buffer_get_text(speller->buffer, &start, &end, TRUE);
    words = i_suggestions(word);
    menu = GTK_MENU_SHELL(popup);
    if (words->len == 0)
    {
        GtkWidget *none = gtk_menu_item_new_with_label("No suggestions");

        gtk_widget_set_sensitive(none, FALSE);
        gtk_menu_shell_insert(menu, none, 0);
        gtk_widget_show(none);
    }
    for (i = 0; i < words->len; i += 1)
    {
        const gchar *text = (const gchar *)g_ptr_array_index(words, i);

        i_add_item(menu, (gint)i, text, speller, word, text, from, to);
    }
    i = words->len == 0 ? 1 : words->len;
    i_add_item(menu, (gint)i, "Add to dictionary", speller, word, NULL, from, to);
    line = gtk_separator_menu_item_new();
    gtk_menu_shell_insert(menu, line, (gint)i + 1);
    gtk_widget_show(line);
    g_ptr_array_free(words, TRUE);
    g_free(word);
}

static void i_free_speller(gpointer data)
{
    Speller *speller = (Speller *)data;

    i_SPELLERS = g_slist_remove(i_SPELLERS, speller);
    if (speller->timer != 0)
        g_source_remove(speller->timer);
    g_signal_handlers_disconnect_by_data(speller->buffer, speller);
    g_object_unref(speller->buffer);
    g_free(speller);
}

static void i_attach(GtkTextView *view)
{
    static const GdkRGBA red = {0.93, 0.16, 0.16, 1.0};
    Speller *speller;

    if (!gtk_text_view_get_editable(view) || g_object_get_data(G_OBJECT(view), CAL_SPELL_KEY) != NULL)
        return;
    speller = g_new0(Speller, 1);
    speller->view = view;
    speller->buffer = GTK_TEXT_BUFFER(g_object_ref(gtk_text_view_get_buffer(view)));
    speller->tag = gtk_text_buffer_create_tag(speller->buffer, NULL, "underline",
                                              PANGO_UNDERLINE_ERROR, "underline-rgba", &red, NULL);
    i_SPELLERS = g_slist_prepend(i_SPELLERS, speller);
    g_object_set_data_full(G_OBJECT(view), CAL_SPELL_KEY, speller, i_free_speller);
    g_signal_connect(speller->buffer, "changed", G_CALLBACK(i_OnChanged), speller);
    g_signal_connect(view, "populate-popup", G_CALLBACK(i_OnMenu), speller);
}

static void i_find_views(GtkWidget *widget, gpointer data)
{
    if (GTK_IS_TEXT_VIEW(widget))
        i_attach(GTK_TEXT_VIEW(widget));
    else if (GTK_IS_CONTAINER(widget))
        gtk_container_forall(GTK_CONTAINER(widget), i_find_views, data);
}

int cal_spell_available(void)
{
    return 1;
}

int cal_spell_installed(unsigned int language)
{
    unsigned int j;

    if (language >= CAL_SPELL_LANGUAGES || i_broker() == NULL)
        return 0;
    for (j = 0; j < CAL_SPELL_VARIANTS; j += 1)
    {
        if (i_TAGS[language][j] != NULL
            && enchant_broker_dict_exists(i_BROKER, i_TAGS[language][j]) == 1)
            return 1;
    }
    return 0;
}

void cal_spell_choose(unsigned int languages)
{
    GSList *item;

    i_CHOSEN = languages;
    for (item = i_SPELLERS; item != NULL; item = item->next)
        i_check((Speller *)item->data, FALSE);
}

void cal_spell_enable(void *native_view)
{
    GtkWidget *window = gtk_widget_get_toplevel(GTK_WIDGET(native_view));

    if (window != NULL && GTK_IS_WINDOW(window))
        i_find_views(window, NULL);
}

#else

int cal_spell_available(void)
{
    return 0;
}

int cal_spell_installed(unsigned int language)
{
    (void)language;
    return 0;
}

void cal_spell_choose(unsigned int languages)
{
    (void)languages;
}

void cal_spell_enable(void *native_view)
{
    (void)native_view;
}

#endif
