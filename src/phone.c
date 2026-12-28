#include "phone.h"

#include <sewer/bstd.h>

#include <string.h>

typedef struct _country_t
{
    const char_t *name;
    const char_t *code;
    const char_t *prefix;
    uint32_t shortest;
    uint32_t longest;
} Country;

static const Country i_COUNTRIES[] = {
    {"Argentina", "54", "0", 10, 11},
    {"Australia", "61", "0", 9, 9},
    {"Austria", "43", "0", 9, 13},
    {"Bangladesh", "880", "0", 10, 10},
    {"Belgium", "32", "0", 8, 9},
    {"Brazil", "55", "0", 10, 11},
    {"Cambodia", "855", "0", 8, 9},
    {"Canada", "1", "1", 10, 10},
    {"Chile", "56", "", 9, 9},
    {"China", "86", "0", 11, 11},
    {"Colombia", "57", "", 10, 10},
    {"Czech Republic", "420", "", 9, 9},
    {"Denmark", "45", "", 8, 8},
    {"Egypt", "20", "0", 10, 10},
    {"Finland", "358", "0", 6, 10},
    {"France", "33", "0", 9, 9},
    {"Germany", "49", "0", 10, 11},
    {"Greece", "30", "", 10, 10},
    {"Hong Kong", "852", "", 8, 8},
    {"Hungary", "36", "06", 8, 9},
    {"India", "91", "0", 10, 10},
    {"Indonesia", "62", "0", 9, 12},
    {"Iran", "98", "0", 10, 10},
    {"Ireland", "353", "0", 9, 9},
    {"Israel", "972", "0", 9, 9},
    {"Italy", "39", "", 9, 10},
    {"Japan", "81", "0", 10, 10},
    {"Kazakhstan", "7", "8", 10, 10},
    {"Kenya", "254", "0", 9, 9},
    {"Laos", "856", "0", 9, 10},
    {"Malaysia", "60", "0", 9, 10},
    {"Mexico", "52", "", 10, 10},
    {"Morocco", "212", "0", 9, 9},
    {"Myanmar", "95", "0", 7, 10},
    {"Nepal", "977", "0", 10, 10},
    {"Netherlands", "31", "0", 9, 9},
    {"New Zealand", "64", "0", 8, 10},
    {"Nigeria", "234", "0", 10, 10},
    {"Norway", "47", "", 8, 8},
    {"Pakistan", "92", "0", 10, 10},
    {"Philippines", "63", "0", 10, 10},
    {"Poland", "48", "", 9, 9},
    {"Portugal", "351", "", 9, 9},
    {"Romania", "40", "0", 9, 9},
    {"Russia", "7", "8", 10, 10},
    {"Saudi Arabia", "966", "0", 9, 9},
    {"Singapore", "65", "", 8, 8},
    {"South Africa", "27", "0", 9, 9},
    {"South Korea", "82", "0", 9, 10},
    {"Spain", "34", "", 9, 9},
    {"Sri Lanka", "94", "0", 9, 9},
    {"Sweden", "46", "0", 7, 9},
    {"Switzerland", "41", "0", 9, 9},
    {"Taiwan", "886", "0", 9, 9},
    {"Thailand", "66", "0", 8, 9},
    {"Turkey", "90", "0", 10, 10},
    {"Ukraine", "380", "0", 9, 9},
    {"United Arab Emirates", "971", "0", 9, 9},
    {"United Kingdom", "44", "0", 10, 10},
    {"United States", "1", "1", 10, 10},
    {"Vietnam", "84", "0", 9, 9}};

uint32_t cal_phone_countries(void)
{
    return (uint32_t)(sizeof(i_COUNTRIES) / sizeof(i_COUNTRIES[0]));
}

const char_t *cal_phone_country(const uint32_t country)
{
    return country < cal_phone_countries() ? i_COUNTRIES[country].name : "";
}

static bool_t i_starts(const char_t *text, const char_t *start)
{
    return start[0] != '\0' && strncmp(text, start, strlen(start)) == 0 ? TRUE : FALSE;
}

static bool_t i_digits(const char_t *text, char_t *digits, const uint32_t size, bool_t *plus)
{
    uint32_t n = 0;

    *plus = FALSE;
    while (*text != '\0')
    {
        const unsigned char *p = (const unsigned char *)text;

        if (p[0] == 0xE2 && p[1] == 0x80 && p[2] != 0)
        {
            text += 3;
            continue;
        }
        if (p[0] == 0xC2 && p[1] == 0xA0)
        {
            text += 2;
            continue;
        }
        if (*text >= '0' && *text <= '9')
        {
            if (n + 1 >= size)
                return FALSE;
            digits[n++] = *text;
        }
        else if (*text == '+' && n == 0 && *plus == FALSE)
            *plus = TRUE;
        else if (strchr(" -().\t/", *text) == NULL)
            return FALSE;
        text += 1;
    }
    digits[n] = '\0';
    return TRUE;
}

static uint32_t i_find_country(const char_t *digits, const uint32_t chosen)
{
    uint32_t found = CAL_NO_COUNTRY;
    uint32_t i;

    if (chosen < cal_phone_countries() && i_starts(digits, i_COUNTRIES[chosen].code) == TRUE)
        return chosen;
    for (i = 0; i < cal_phone_countries(); i += 1)
    {
        if (i_starts(digits, i_COUNTRIES[i].code) == FALSE)
            continue;
        if (found == CAL_NO_COUNTRY || strcmp(i_COUNTRIES[i].name, "United States") == 0
            || strcmp(i_COUNTRIES[i].name, "Russia") == 0)
            found = i;
    }
    return found;
}

static const char_t *i_without_prefix(const Country *country, const char_t *digits)
{
    if (i_starts(digits, country->prefix) == FALSE)
        return digits;
    if (country->prefix[0] != '0' && strlen(digits) <= country->longest)
        return digits;
    return digits + strlen(country->prefix);
}

cal_phone_t cal_phone_read(const char_t *text, uint32_t *country, char_t *number, const uint32_t size,
                           char_t *hint, const uint32_t hint_size)
{
    const Country *found;
    const char_t *rest;
    char_t digits[32];
    uint32_t length;
    bool_t plus;
    bool_t full;

    number[0] = '\0';
    hint[0] = '\0';
    if (i_digits(text, digits, sizeof(digits), &plus) == FALSE)
    {
        bstd_sprintf(hint, hint_size, "%s",
                     "This is not a phone number. Use only digits, like 081 234 5678.");
        return ekCAL_PHONE_WRONG;
    }
    if (digits[0] == '\0')
    {
        bstd_sprintf(hint, hint_size, "%s", "Choose your country and enter your phone number.");
        return ekCAL_PHONE_EMPTY;
    }

    rest = digits;
    full = plus;
    if (digits[0] == '0' && digits[1] == '0')
    {
        rest += 2;
        full = TRUE;
    }
    if (rest[0] == '0')
        full = FALSE;

    if (full == FALSE)
    {
        if (*country >= cal_phone_countries())
        {
            bstd_sprintf(hint, hint_size, "%s",
                         "Please choose your country above. Phirap then adds the country code for you.");
            return ekCAL_PHONE_WRONG;
        }
        found = &i_COUNTRIES[*country];
        if (i_starts(rest, found->code) == TRUE && strlen(rest) > found->longest)
            rest += strlen(found->code);
    }
    else
    {
        *country = i_find_country(rest, *country);
        if (*country == CAL_NO_COUNTRY)
        {
            length = (uint32_t)strlen(rest);
            if (length < 7 || length > 15)
            {
                bstd_sprintf(hint, hint_size, "%s",
                             "Enter the whole number after the +, with the country code first.");
                return ekCAL_PHONE_WRONG;
            }
            bstd_sprintf(number, size, "+%s", rest);
            bstd_sprintf(hint, hint_size, "Your number: %s\nIf this is right, click Next.", number);
            return ekCAL_PHONE_GOOD;
        }
        found = &i_COUNTRIES[*country];
        rest += strlen(found->code);
    }

    rest = i_without_prefix(found, rest);
    length = (uint32_t)strlen(rest);
    if (length + strlen(found->code) > 15)
    {
        bstd_sprintf(hint, hint_size, "%s", "This number is too long. Please check it.");
        return ekCAL_PHONE_WRONG;
    }
    bstd_sprintf(number, size, "+%s%s", found->code, rest);
    bstd_sprintf(hint, hint_size, "Your number: +%s %s (%s)\nIf this is right, click Next.", found->code,
                 rest, found->name);
    return length < found->shortest || length > found->longest ? ekCAL_PHONE_UNUSUAL : ekCAL_PHONE_GOOD;
}
